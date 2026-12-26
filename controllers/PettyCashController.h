#pragma once
//
// REST surface for petty cash batches: register, entry form and posting.
//
// Posting a draft creates its General Ledger journal through JournalService, so
// the batch appears under Ledger -> Journals in posted state. Every route runs
// behind TenantJwtAuthFilter. See docs/petty-cash.md.
//
#ifndef BUSINESSDESKAPI_PETTYCASHCONTROLLER_H
#define BUSINESSDESKAPI_PETTYCASHCONTROLLER_H

#include <drogon/HttpController.h>

class PettyCashController : public drogon::HttpController<PettyCashController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(PettyCashController::options,
                "/api/v1/ledger/petty-cash/options", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::nextNumber,
                "/api/v1/ledger/petty-cash/next-number", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::list, "/api/v1/ledger/petty-cash",
                drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::create, "/api/v1/ledger/petty-cash",
                drogon::Post, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::get, "/api/v1/ledger/petty-cash/{1}",
                drogon::Get, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::update, "/api/v1/ledger/petty-cash/{1}",
                drogon::Put, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::remove, "/api/v1/ledger/petty-cash/{1}",
                drogon::Delete, "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashController::post,
                "/api/v1/ledger/petty-cash/{1}/post", drogon::Post,
                "TenantJwtAuthFilter");
  METHOD_LIST_END

  drogon::Task<drogon::HttpResponsePtr> options(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> nextNumber(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req,
                                            std::string id);
  drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req,
                                               std::string id);
  drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req,
                                               std::string id);
  drogon::Task<drogon::HttpResponsePtr> post(drogon::HttpRequestPtr req,
                                             std::string id);
};

#endif // BUSINESSDESKAPI_PETTYCASHCONTROLLER_H
