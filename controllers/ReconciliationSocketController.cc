#include "ReconciliationSocketController.h"

#include "domain_services/reconciliation/ReconciliationJobService.h"
#include "filters/JwtRequestAuth.h"
#include "utils/AuditUtil.h"

namespace {

struct SocketContext {
    std::string jobId;
};

void closeWithError(const drogon::WebSocketConnectionPtr &socket, const std::string &message) {
    Json::Value payload;
    payload["type"] = "error";
    payload["error"]["message"] = message;
    if (socket->connected()) socket->sendJson(payload);
    socket->forceClose();
}

} // namespace

void ReconciliationSocketController::handleNewMessage(const drogon::WebSocketConnectionPtr &socket,
    std::string &&message, const drogon::WebSocketMessageType &type) {
    if (type == drogon::WebSocketMessageType::Text && message == "ping") {
        Json::Value pong;
        pong["type"] = "pong";
        if (socket->connected()) socket->sendJson(pong);
    }
}

void ReconciliationSocketController::handleNewConnection(const drogon::HttpRequestPtr &req,
    const drogon::WebSocketConnectionPtr &socket) {
    const auto token = req->getParameter("access_token");
    if (token.empty()) {
        closeWithError(socket, "A signed-in session is required.");
        return;
    }
    // The browser talks to the same-origin Nuxt socket proxy. The proxy keeps
    // the bearer token server-side and forwards it only to this Drogon route.
    req->addHeader("Authorization", "Bearer " + token);
    business_desk::auth::filter(req,
        [socket](const drogon::HttpResponsePtr &) {
            closeWithError(socket, "Your session is invalid or has expired.");
        },
        [req, socket]() {
            const auto identity = business_desk::utils::extractAuditIdentity(req);
            const auto jobId = req->getParameter("jobId");
            auto context = std::make_shared<SocketContext>();
            context->jobId = jobId;
            socket->setContext(context);
            if (!business_desk::domain_services::reconciliation::ReconciliationJobService::attach(
                    jobId, identity.tenantId, socket)) {
                socket->setContext(std::shared_ptr<void>{});
                closeWithError(socket, "Reconciliation job not found.");
            }
        },
        false);
}

void ReconciliationSocketController::handleConnectionClosed(const drogon::WebSocketConnectionPtr &socket) {
    const auto context = socket->getContext<SocketContext>();
    if (context) business_desk::domain_services::reconciliation::ReconciliationJobService::detach(socket);
}
