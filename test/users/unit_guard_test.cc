// Multi-business scope guard: a business context must always resolve to the
// signed-in tenant's own live accounting unit, never another tenant's books.
#include "domain_services/shared/AccountingUnitGuard.h"
#include "CoreAccountingUnits.h"

using namespace drogon_model::BusinessDesk;
using namespace drogon::orm;
using business_desk::domain_services::unit_guard::activeUnitOwned;
using business_desk::domain_services::unit_guard::unitPermittedFor;

extern void check(bool, const char *);

void checkUnitGuard() {
    CoroMapper<CoreAccountingUnits>::rows.clear();

    const std::string liveId = "a0000000-0000-4000-8000-000000000010";
    const std::string inactiveId = "a0000000-0000-4000-8000-000000000011";
    const std::string deletedId = "a0000000-0000-4000-8000-000000000012";
    const std::string unknownId = "a0000000-0000-4000-8000-000000000013";

    CoreAccountingUnits live;
    live.setId(liveId);
    live.setTenantId("tenant-a");
    live.setIsActive(true);
    live.setIsDeleted(false);
    CoroMapper<CoreAccountingUnits>(0).insert(live).get();

    CoreAccountingUnits inactive;
    inactive.setId(inactiveId);
    inactive.setTenantId("tenant-a");
    inactive.setIsActive(false);
    inactive.setIsDeleted(false);
    CoroMapper<CoreAccountingUnits>(0).insert(inactive).get();

    CoreAccountingUnits deleted;
    deleted.setId(deletedId);
    deleted.setTenantId("tenant-a");
    deleted.setIsActive(true);
    deleted.setIsDeleted(true);
    CoroMapper<CoreAccountingUnits>(0).insert(deleted).get();

    const auto db = drogon::app().getDbClient();
    check(activeUnitOwned(db, "tenant-a", liveId).get(), "own live active unit accepted");
    check(!activeUnitOwned(db, "tenant-b", liveId).get(), "foreign tenant cannot reference the unit");
    check(!activeUnitOwned(db, "tenant-a", unknownId).get(), "unknown unit rejected");
    check(!activeUnitOwned(db, "tenant-a", inactiveId).get(), "inactive unit rejected");
    check(!activeUnitOwned(db, "tenant-a", deletedId).get(), "soft-deleted unit rejected");
    check(!activeUnitOwned(db, "tenant-a", "").get(), "empty unit rejected");
    check(!activeUnitOwned(db, "", liveId).get(), "empty tenant rejected");
    check(!activeUnitOwned(nullptr, "tenant-a", liveId).get(), "missing database rejected");

    // Phase 4: unit-level user permissions. A business with grant rows is
    // restricted to listed users; businesses without rows stay unrestricted.
    const std::string restrictedId = "a0000000-0000-4000-8000-000000000014";
    CoreAccountingUnits restricted;
    restricted.setId(restrictedId);
    restricted.setTenantId("tenant-a");
    restricted.setIsActive(true);
    restricted.setIsDeleted(false);
    CoroMapper<CoreAccountingUnits>(0).insert(restricted).get();

    auto &dbRef = *drogon::app().getDbClient();
    const auto savedExecute = dbRef.execute;
    dbRef.execute = [restrictedId](const std::string &sql,
                                   const std::vector<Json::Value> &params) -> drogon::TestResult {
        if (sql.find("user_accounting_units") == std::string::npos) return {};
        Json::Value row(Json::objectValue);
        const bool isRestricted =
            params.size() >= 2 && params[1].asString() == restrictedId;
        row["restricted"] = isRestricted;
        row["granted"] =
            isRestricted && params.size() >= 3 && params[2].asString() == "user-allowed";
        return drogon::TestResult{{row}};
    };
    check(activeUnitOwned(db, "tenant-a", restrictedId, "user-allowed").get(),
          "granted user accepted on restricted unit");
    check(!activeUnitOwned(db, "tenant-a", restrictedId, "user-other").get(),
          "unlisted user denied on restricted unit");
    check(!activeUnitOwned(db, "tenant-a", restrictedId, "").get(),
          "empty user denied on restricted unit");
    check(activeUnitOwned(db, "tenant-a", liveId, "user-other").get(),
          "unrestricted unit accepts any user");
    check(unitPermittedFor(db, "tenant-a", restrictedId, "user-allowed").get(),
          "unitPermittedFor accepts listed user");
    check(!unitPermittedFor(db, "tenant-a", restrictedId, "user-other").get(),
          "unitPermittedFor rejects unlisted user");
    check(!unitPermittedFor(db, "tenant-a", "", "user-allowed").get(),
          "unitPermittedFor rejects empty unit");
    dbRef.execute = savedExecute;

    CoroMapper<CoreAccountingUnits>::rows.clear();
}
