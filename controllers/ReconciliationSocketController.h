#pragma once

#include <drogon/WebSocketController.h>

class ReconciliationSocketController : public drogon::WebSocketController<ReconciliationSocketController> {
public:
    void handleNewMessage(const drogon::WebSocketConnectionPtr &socket,
        std::string &&message, const drogon::WebSocketMessageType &type) override;
    void handleNewConnection(const drogon::HttpRequestPtr &req,
        const drogon::WebSocketConnectionPtr &socket) override;
    void handleConnectionClosed(const drogon::WebSocketConnectionPtr &socket) override;

    WS_PATH_LIST_BEGIN
    WS_PATH_ADD("/api/v1/ledger/reconciliation/socket", drogon::Get);
    WS_PATH_LIST_END
};
