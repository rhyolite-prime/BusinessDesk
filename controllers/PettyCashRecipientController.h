#pragma once
//
// REST surface for the petty cash recipient directory.
//
// Every route runs behind TenantJwtAuthFilter: tenant and actor come from the
// verified token, never from the request body. See docs/petty-cash.md.
//
#ifndef BUSINESSDESKAPI_PETTYCASHRECIPIENTCONTROLLER_H
#define BUSINESSDESKAPI_PETTYCASHRECIPIENTCONTROLLER_H

#include <drogon/HttpController.h>

class PettyCashRecipientController
    : public drogon::HttpController<PettyCashRecipientController> {
public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(PettyCashRecipientController::list,
                "/api/v1/ledger/petty-cash-recipients", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashRecipientController::create,
                "/api/v1/ledger/petty-cash-recipients", drogon::Post,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashRecipientController::get,
                "/api/v1/ledger/petty-cash-recipients/{1}", drogon::Get,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashRecipientController::update,
                "/api/v1/ledger/petty-cash-recipients/{1}", drogon::Put,
                "TenantJwtAuthFilter");
  ADD_METHOD_TO(PettyCashRecipientController::remove,
                "/api/v1/ledger/petty-cash-recipients/{1}", drogon::Delete,
                "TenantJwtAuthFilter");
  METHOD_LIST_END

  drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
  drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req,
                                            std::string id);
  drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req,
                                               std::string id);
  drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req,
                                               std::string id);
};

#endif // BUSINESSDESKAPI_PETTYCASHRECIPIENTCONTROLLER_H
