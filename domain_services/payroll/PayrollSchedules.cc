//
// Payroll scheduling: one-off dates and recurrences.
//
// A schedule stores its own definition and the next time it should fire. The
// Quartz job is registered with the external scheduler when one is configured
// (`QuartzSchedulerApi` in the Drogon config); the schedule still works without
// it because `next_run_at` is authoritative and the scheduler callback or the
// "Run now" action both route through the same trigger path.
//

#include "PayrollScheduleInternal.h"
#include "PayrollProcessingInternal.h"
#include "PayrollProcessingService.h"
#include "PayrollFloatAccountService.h"

#include "domain_services/quartz/QuartzApi.h"
#include "domain_services/shared/AccountingUnitGuard.h"
#include "utils/TransactionUtil.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace business_desk::domain_services::payroll_schedules {
namespace {

using drogon::orm::DbClientPtr;
using drogon::orm::Result;
using drogon::orm::Row;

dto::BaseApiResponse fail(const std::string &code, const std::string &message) {
  dto::BaseApiResponse r;
  r.error["code"] = code;
  r.error["message"] = message;
  return r;
}

bool uuid(const std::string &s) {
  static const std::regex p(
      "^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$");
  return std::regex_match(s, p) &&
         s != "00000000-0000-0000-0000-000000000000";
}

std::string trim(const std::string &text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  const auto last = text.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? std::string{}
                                    : text.substr(first, last - first + 1);
}

std::string column(const Row &row, const std::string &name) {
  return row[name].isNull() ? std::string() : row[name].as<std::string>();
}

std::string jsonText(const Json::Value &value) {
  Json::StreamWriterBuilder builder;
  builder["indentation"] = "";
  return Json::writeString(builder, value);
}

template <typename Db, std::size_t... I>
drogon::Task<Result> execPack(Db db, const std::string &sql,
                              const std::vector<std::string> &p,
                              std::index_sequence<I...>) {
  co_return co_await db->execSqlCoro(sql, p[I]...);
}

template <typename Db>
drogon::Task<Result> exec(Db db, const std::string &sql,
                          const std::vector<std::string> &p) {
  switch (p.size()) {
  case 0: co_return co_await execPack(db, sql, p, std::make_index_sequence<0>{});
  case 1: co_return co_await execPack(db, sql, p, std::make_index_sequence<1>{});
  case 2: co_return co_await execPack(db, sql, p, std::make_index_sequence<2>{});
  case 3: co_return co_await execPack(db, sql, p, std::make_index_sequence<3>{});
  case 4: co_return co_await execPack(db, sql, p, std::make_index_sequence<4>{});
  case 5: co_return co_await execPack(db, sql, p, std::make_index_sequence<5>{});
  case 6: co_return co_await execPack(db, sql, p, std::make_index_sequence<6>{});
  case 7: co_return co_await execPack(db, sql, p, std::make_index_sequence<7>{});
  case 8: co_return co_await execPack(db, sql, p, std::make_index_sequence<8>{});
  case 9: co_return co_await execPack(db, sql, p, std::make_index_sequence<9>{});
  case 10: co_return co_await execPack(db, sql, p, std::make_index_sequence<10>{});
  case 11: co_return co_await execPack(db, sql, p, std::make_index_sequence<11>{});
  case 12: co_return co_await execPack(db, sql, p, std::make_index_sequence<12>{});
  case 13: co_return co_await execPack(db, sql, p, std::make_index_sequence<13>{});
  case 14: co_return co_await execPack(db, sql, p, std::make_index_sequence<14>{});
  case 15: co_return co_await execPack(db, sql, p, std::make_index_sequence<15>{});
  case 16: co_return co_await execPack(db, sql, p, std::make_index_sequence<16>{});
  case 17: co_return co_await execPack(db, sql, p, std::make_index_sequence<17>{});
  case 18: co_return co_await execPack(db, sql, p, std::make_index_sequence<18>{});
  case 19: co_return co_await execPack(db, sql, p, std::make_index_sequence<19>{});
  case 20: co_return co_await execPack(db, sql, p, std::make_index_sequence<20>{});
  case 21: co_return co_await execPack(db, sql, p, std::make_index_sequence<21>{});
  case 22: co_return co_await execPack(db, sql, p, std::make_index_sequence<22>{});
  case 23: co_return co_await execPack(db, sql, p, std::make_index_sequence<23>{});
  default:
    throw std::runtime_error("Too many SQL parameters in payroll schedule.");
  }
}

// ---------------------------------------------------------------------------
// Calendar arithmetic (UTC, no locale or timezone surprises)
// ---------------------------------------------------------------------------

struct DateParts {
  int y = 1970;
  int m = 1;
  int d = 1;
};

long long daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const long long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const int mp = static_cast<int>(m) + (m > 2 ? -3 : 9);
  const unsigned doy =
      static_cast<unsigned>((153 * mp + 2) / 5) + d - 1u;
  const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return era * 146097LL + static_cast<long long>(doe) - 719468LL;
}

DateParts civilFromDays(long long z) {
  z += 719468LL;
  const long long era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  const unsigned doe = static_cast<unsigned>(z - era * 146097LL);
  const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  const long long y = static_cast<long long>(yoe) + era * 400LL;
  const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  const unsigned mp = (5u * doy + 2u) / 153u;
  const unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
  const unsigned m = mp < 10u ? mp + 3u : mp - 9u;
  DateParts out;
  out.y = static_cast<int>(y + (m <= 2u ? 1 : 0));
  out.m = static_cast<int>(m);
  out.d = static_cast<int>(d);
  return out;
}

bool parseDate(const std::string &text, DateParts &out) {
  static const std::regex p("^([0-9]{4})-([0-9]{2})-([0-9]{2})");
  std::smatch m;
  if (!std::regex_search(text, m, p))
    return false;
  out.y = std::stoi(m[1].str());
  out.m = std::stoi(m[2].str());
  out.d = std::stoi(m[3].str());
  return out.y >= 1900 && out.y <= 2999 && out.m >= 1 && out.m <= 12 &&
         out.d >= 1 && out.d <= 31;
}

std::string isoDate(const DateParts &date) {
  std::ostringstream out;
  out << std::setfill('0') << std::setw(4) << date.y << "-" << std::setw(2)
      << date.m << "-" << std::setw(2) << date.d;
  return out.str();
}

// 0 = Sunday, matching the schedule's weekday field.
int weekdayIndex(const DateParts &date) {
  const long long z = daysFromCivil(date.y, static_cast<unsigned>(date.m),
                                    static_cast<unsigned>(date.d));
  int index = static_cast<int>((z + 4) % 7);
  if (index < 0)
    index += 7;
  return index;
}

DateParts addMonths(const DateParts &start, int months, int day) {
  long long total = static_cast<long long>(start.y) * 12 + (start.m - 1) + months;
  long long year = total / 12;
  long long month = total % 12;
  if (month < 0) {
    month += 12;
    --year;
  }
  DateParts out;
  out.y = static_cast<int>(year);
  out.m = static_cast<int>(month) + 1;
  out.d = std::min(day, 28);
  return out;
}

bool parseTime(const std::string &text, int &hour, int &minute) {
  static const std::regex p("^([0-9]{2}):([0-9]{2})");
  std::smatch m;
  if (!std::regex_search(text, m, p))
    return false;
  hour = std::stoi(m[1].str());
  minute = std::stoi(m[2].str());
  return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

long long timestampOf(const DateParts &date, int hour, int minute) {
  return daysFromCivil(date.y, static_cast<unsigned>(date.m),
                       static_cast<unsigned>(date.d)) *
             86400LL +
         hour * 3600LL + minute * 60LL;
}

std::string isoFromEpoch(long long seconds) {
  long long days = seconds / 86400;
  long long rest = seconds % 86400;
  if (rest < 0) {
    rest += 86400;
    --days;
  }
  const auto date = civilFromDays(days);
  std::ostringstream out;
  out << isoDate(date) << "T" << std::setfill('0') << std::setw(2)
      << (rest / 3600) << ":" << std::setw(2) << ((rest % 3600) / 60) << ":"
      << std::setw(2) << (rest % 60) << "Z";
  return out.str();
}

long long nowEpoch() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// ---------------------------------------------------------------------------
// Schedule definition
// ---------------------------------------------------------------------------

struct ScheduleInput {
  std::string name;
  std::string mode = "onetime";
  std::vector<DateParts> runDates;
  std::string frequency = "monthly";
  int intervalCount = 1;
  int dayOfMonth = 0;
  int weekday = -1;
  std::string runTime = "08:00";
  DateParts startsOn;
  bool hasEndsOn = false;
  DateParts endsOn;
  int periodOffset = 0;
  bool requireChecklist = true;
  bool autoPayout = false;
  std::string notifyEmail;
  std::string status = "active";
};

std::string periodForDate(const DateParts &date, int offset, int &month,
                          int &year) {
  long long total = static_cast<long long>(date.y) * 12 + (date.m - 1) + offset;
  long long y = total / 12;
  long long m = total % 12;
  if (m < 0) {
    m += 12;
    --y;
  }
  month = static_cast<int>(m) + 1;
  year = static_cast<int>(y);
  std::ostringstream label;
  static const char *names[] = {"January",   "February", "March",    "April",
                                "May",       "June",     "July",     "August",
                                "September", "October",  "November", "December"};
  label << names[month - 1] << " " << year;
  return label.str();
}

// First occurrence strictly after `after`. Returns 0 when the schedule has no
// future occurrence.
long long nextOccurrence(const ScheduleInput &input, long long after) {
  int hour = 8;
  int minute = 0;
  if (!parseTime(input.runTime, hour, minute)) {
    hour = 8;
    minute = 0;
  }
  long long best = 0;
  const auto consider = [&](const DateParts &date) {
    const long long ts = timestampOf(date, hour, minute);
    if (ts <= after)
      return;
    if (input.hasEndsOn &&
        daysFromCivil(date.y, static_cast<unsigned>(date.m),
                      static_cast<unsigned>(date.d)) >
            daysFromCivil(input.endsOn.y, static_cast<unsigned>(input.endsOn.m),
                          static_cast<unsigned>(input.endsOn.d)))
      return;
    if (best == 0 || ts < best)
      best = ts;
  };
  if (input.mode == "onetime") {
    for (const auto &date : input.runDates)
      consider(date);
    return best;
  }
  if (input.mode != "recurring")
    return 0;

  const int interval = std::max(1, input.intervalCount);
  for (int k = 0; k < 600; ++k) {
    DateParts date;
    if (input.frequency == "weekly") {
      int weekday = input.weekday >= 0 ? input.weekday : weekdayIndex(input.startsOn);
      const int offset = (weekday - weekdayIndex(input.startsOn) + 7) % 7;
      const long long base = daysFromCivil(
                                 input.startsOn.y,
                                 static_cast<unsigned>(input.startsOn.m),
                                 static_cast<unsigned>(input.startsOn.d)) +
                             offset + 7LL * interval * k;
      date = civilFromDays(base);
    } else {
      int monthsPerStep = interval;
      if (input.frequency == "quarterly")
        monthsPerStep = 3 * interval;
      else if (input.frequency == "annually")
        monthsPerStep = 12 * interval;
      const int day = input.dayOfMonth > 0 ? input.dayOfMonth : input.startsOn.d;
      date = addMonths(input.startsOn, monthsPerStep * k, day);
      if (daysFromCivil(date.y, static_cast<unsigned>(date.m),
                        static_cast<unsigned>(date.d)) <
          daysFromCivil(input.startsOn.y,
                        static_cast<unsigned>(input.startsOn.m),
                        static_cast<unsigned>(input.startsOn.d)))
        continue;
    }
    const long long ts = timestampOf(date, hour, minute);
    if (ts <= after)
      continue;
    if (input.hasEndsOn &&
        daysFromCivil(date.y, static_cast<unsigned>(date.m),
                      static_cast<unsigned>(date.d)) >
            daysFromCivil(input.endsOn.y, static_cast<unsigned>(input.endsOn.m),
                          static_cast<unsigned>(input.endsOn.d)))
      return 0;
    return ts;
  }
  return 0;
}

std::string quartzCron(const ScheduleInput &input) {
  int hour = 8;
  int minute = 0;
  parseTime(input.runTime, hour, minute);
  std::ostringstream cron;
  if (input.frequency == "weekly") {
    const int weekday = (input.weekday >= 0 ? input.weekday : 1) + 1;
    cron << "0 " << minute << " " << hour << " ? * " << weekday;
    return cron.str();
  }
  const int day = std::max(1, input.dayOfMonth);
  if (input.frequency == "quarterly") {
    cron << "0 " << minute << " " << hour << " " << day << " 1/3 ?";
  } else if (input.frequency == "annually") {
    cron << "0 " << minute << " " << hour << " " << day << " 1 ? *";
  } else {
    cron << "0 " << minute << " " << hour << " " << day << " 1/"
         << std::max(1, input.intervalCount) << " ?";
  }
  return cron.str();
}

struct Validation {
  ScheduleInput input;
  std::string error;
};

Validation parseInput(const Json::Value &body, const Json::Value &current) {
  Validation out;
  ScheduleInput &s = out.input;
  const bool updating = current.isObject();
  const auto text = [&](const char *key, const std::string &fallback) {
    if (body.isMember(key) && body[key].isString())
      return trim(body[key].asString());
    return fallback;
  };

  s.name = text("name", updating ? current["name"].asString() : "");
  if (s.name.empty())
    out.error = "Give the schedule a name.";
  else if (s.name.size() > 160)
    out.error = "Schedule names are limited to 160 characters.";

  s.mode = text("mode", updating ? current["mode"].asString() : "onetime");
  if (s.mode != "onetime" && s.mode != "recurring")
    out.error = "Choose a one-off or recurring schedule.";

  s.frequency = text("frequency",
                     updating ? current["frequency"].asString() : "monthly");
  if (s.frequency != "weekly" && s.frequency != "monthly" &&
      s.frequency != "quarterly" && s.frequency != "annually")
    out.error = "Choose a valid recurrence frequency.";

  s.intervalCount = body.isMember("intervalCount") && body["intervalCount"].isInt()
                        ? body["intervalCount"].asInt()
                        : (updating ? current["interval_count"].asInt() : 1);
  if (s.intervalCount < 1 || s.intervalCount > 24)
    out.error = "The repeat interval must be between 1 and 24.";

  s.dayOfMonth = body.isMember("dayOfMonth") && body["dayOfMonth"].isInt()
                     ? body["dayOfMonth"].asInt()
                     : (updating ? current["day_of_month"].asInt() : 0);
  s.weekday = body.isMember("weekday") && body["weekday"].isInt()
                  ? body["weekday"].asInt()
                  : (updating && !current["weekday"].isNull()
                         ? current["weekday"].asInt()
                         : -1);

  s.runTime = text("runTime", updating ? current["run_time"].asString() : "08:00");
  int hour = 0;
  int minute = 0;
  if (!parseTime(s.runTime, hour, minute))
    out.error = "Enter the run time as HH:MM.";
  else {
    std::ostringstream normalized;
    normalized << std::setfill('0') << std::setw(2) << hour << ":" << std::setw(2)
               << minute;
    s.runTime = normalized.str();
  }

  if (!parseDate(text("startsOn",
                      updating ? current["starts_on"].asString()
                               : isoDate(civilFromDays(nowEpoch() / 86400))),
                 s.startsOn) &&
      out.error.empty())
    out.error = "Enter a valid start date.";

  const auto endsText =
      text("endsOn", updating ? current["ends_on"].asString() : "");
  if (!endsText.empty()) {
    if (!parseDate(endsText, s.endsOn))
      out.error = "Enter a valid end date.";
    else {
      s.hasEndsOn = true;
      if (daysFromCivil(s.endsOn.y, static_cast<unsigned>(s.endsOn.m),
                        static_cast<unsigned>(s.endsOn.d)) <
              daysFromCivil(s.startsOn.y, static_cast<unsigned>(s.startsOn.m),
                            static_cast<unsigned>(s.startsOn.d)) &&
          out.error.empty())
        out.error = "The end date must follow the start date.";
    }
  }

  s.periodOffset = body.isMember("periodOffset") && body["periodOffset"].isInt()
                       ? body["periodOffset"].asInt()
                       : (updating ? current["period_offset"].asInt() : 0);
  if (s.periodOffset < -2 || s.periodOffset > 1)
    out.error = "The pay period offset must be between -2 and 1.";

  s.requireChecklist =
      body.isMember("requireChecklist") && body["requireChecklist"].isBool()
          ? body["requireChecklist"].asBool()
          : (updating ? current["require_checklist"].asBool() : true);
  s.autoPayout = body.isMember("autoPayout") && body["autoPayout"].isBool()
                     ? body["autoPayout"].asBool()
                     : (updating ? current["auto_payout"].asBool() : false);
  s.notifyEmail = text("notifyEmail",
                       updating ? current["notify_email"].asString() : "");
  if (s.notifyEmail.size() > 254)
    out.error = "The notification email is too long.";

  s.status = text("status", updating ? current["status"].asString() : "active");
  if (s.status != "active" && s.status != "paused" &&
      s.status != "cancelled")
    out.error = "Choose a valid schedule status.";

  const bool hasDates = body.isMember("runDates") && body["runDates"].isArray();
  if (s.mode == "onetime") {
    const Json::Value dates = hasDates ? body["runDates"] : current["run_dates"];
    if (!dates.isArray() || dates.empty())
      out.error = "Add at least one date to run payroll.";
    else if (dates.size() > 24)
      out.error = "A one-off schedule holds at most 24 dates.";
    else {
      for (const auto &entry : dates) {
        DateParts date;
        if (!entry.isString() || !parseDate(entry.asString(), date)) {
          out.error = "Every run date must be a valid date.";
          break;
        }
        s.runDates.push_back(date);
      }
      std::sort(s.runDates.begin(), s.runDates.end(), [](const DateParts &a,
                                                         const DateParts &b) {
        return daysFromCivil(a.y, static_cast<unsigned>(a.m),
                             static_cast<unsigned>(a.d)) <
               daysFromCivil(b.y, static_cast<unsigned>(b.m),
                             static_cast<unsigned>(b.d));
      });
      s.runDates.erase(std::unique(s.runDates.begin(), s.runDates.end(),
                                   [](const DateParts &a, const DateParts &b) {
                                     return a.y == b.y && a.m == b.m && a.d == b.d;
                                   }),
                       s.runDates.end());
    }
  } else if (s.frequency == "weekly") {
    if (s.weekday < 0 || s.weekday > 6)
      out.error = "Choose the weekday the run repeats on.";
  } else if (s.dayOfMonth < 1 || s.dayOfMonth > 28) {
    out.error = "Choose a day of the month between 1 and 28.";
  }
  return out;
}

Json::Value scheduleRecord(const Row &row) {
  Json::Value out;
  out["id"] = column(row, "id");
  out["name"] = column(row, "name");
  out["mode"] = column(row, "mode");
  out["runDates"] = Json::arrayValue;
  Json::Value dates;
  Json::Reader reader;
  if (reader.parse(column(row, "run_dates"), dates) && dates.isArray())
    for (const auto &date : dates)
      out["runDates"].append(date);
  out["frequency"] = column(row, "frequency");
  out["intervalCount"] = row["interval_count"].as<int>();
  out["dayOfMonth"] = row["day_of_month"].isNull()
                          ? Json::Value()
                          : Json::Value(row["day_of_month"].as<int>());
  out["weekday"] = row["weekday"].isNull() ? Json::Value()
                                           : Json::Value(row["weekday"].as<int>());
  out["runTime"] = column(row, "run_time");
  out["startsOn"] = column(row, "starts_on");
  out["endsOn"] = column(row, "ends_on");
  out["periodOffset"] = row["period_offset"].as<int>();
  out["requireChecklist"] = row["require_checklist"].as<bool>();
  out["autoPayout"] = row["auto_payout"].as<bool>();
  out["notifyEmail"] = column(row, "notify_email");
  out["status"] = column(row, "status");
  out["nextRunAt"] = column(row, "next_run_at");
  out["lastRunAt"] = column(row, "last_run_at");
  out["lastRunStatus"] = column(row, "last_run_status");
  out["lastRunId"] = column(row, "last_run_id");
  out["lastRunMessage"] = column(row, "last_run_message");
  out["quartzSchedule"] = column(row, "quartz_schedule");
  out["schedulerJobId"] = column(row, "external_job_id");
  out["createdAt"] = column(row, "created_at");
  out["lastModifiedAt"] = column(row, "last_modified_at");
  out["version"] = row["version"].as<int>();
  return out;
}

const char *scheduleProjection() {
  return "id::text AS id,name,mode,run_dates::text AS run_dates,frequency,"
         "interval_count,day_of_month,weekday,to_char(run_time,'HH24:MI') AS run_time,"
         "starts_on::text AS starts_on,COALESCE(ends_on::text,'') AS ends_on,"
         "period_offset,require_checklist,auto_payout,notify_email,status,"
         "COALESCE(next_run_at::text,'') AS next_run_at,"
         "COALESCE(last_run_at::text,'') AS last_run_at,last_run_status,"
         "COALESCE(last_run_id::text,'') AS last_run_id,last_run_message,"
         "quartz_schedule,external_job_id,created_at::text AS created_at,"
         "COALESCE(last_modified_at::text,'') AS last_modified_at,version";
}

// Registers (or refreshes) the Quartz job. Returns the scheduler job name on
// success and an empty string when the scheduler is not configured/reachable;
// the schedule still fires through next_run_at.
drogon::Task<std::string> registerJob(const std::string &scheduleId,
                                      const std::string &name,
                                      const ScheduleInput &input) {
  try {
    const auto &config = drogon::app().getCustomConfig();
    if (!config.isMember("QuartzSchedulerApi"))
      co_return std::string();
    const auto &quartz = config["QuartzSchedulerApi"];
    if (!quartz.isMember("BaseUrl") || quartz["BaseUrl"].asString().empty())
      co_return std::string();
    dto::QuartzJobDto job;
    job.name = "payroll-schedule-" + scheduleId;
    job.description = "Payroll run: " + name;
    job.schedule = quartzCron(input);
    job.startDate = isoDate(input.startsOn) + " 00:00:00";
    job.endDate = input.hasEndsOn ? isoDate(input.endsOn) + " 23:59:59" : "";
    job.customData.callbackUrl =
        quartz.isMember("CallBackUrl") ? quartz["CallBackUrl"].asString() : "";
    job.customData.uniqueId = "payroll-schedule:" + scheduleId;
    services::QuartzApi api;
    const bool ok = co_await api.scheduleJob(job);
    co_return ok ? job.name : std::string();
  } catch (const std::exception &e) {
    LOG_WARN << "Payroll schedule " << scheduleId
             << " could not be registered with the scheduler: " << e.what();
    co_return std::string();
  }
}

} // namespace

// Poller job: fires /api/v1/run-scheduled-activity with
// customData.uniqueId = "payroll-schedules-tick" so every due schedule runs
// (one-off dates and recurrences alike) even when the external scheduler drops
// an individual job. Registration is idempotent by job name.
static drogon::Task<bool> registerTick() {
  try {
    const auto &config = drogon::app().getCustomConfig();
    if (!config.isMember("QuartzSchedulerApi"))
      co_return false;
    const auto &quartz = config["QuartzSchedulerApi"];
    if (!quartz.isMember("BaseUrl") || quartz["BaseUrl"].asString().empty())
      co_return false;
    dto::QuartzJobDto job;
    job.name = "payroll-schedules-tick";
    job.description = "Payroll schedules: run every due schedule";
    job.schedule = "0 0/15 * * * ?";
    job.startDate = isoDate(civilFromDays(nowEpoch() / 86400)) + " 00:00:00";
    job.endDate = "";
    job.customData.callbackUrl =
        quartz.isMember("CallBackUrl") ? quartz["CallBackUrl"].asString() : "";
    job.customData.uniqueId = "payroll-schedules-tick";
    services::QuartzApi api;
    co_return co_await api.scheduleJob(job);
  } catch (const std::exception &e) {
    LOG_WARN << "Payroll schedule poller could not be registered: " << e.what();
    co_return false;
  }
}

// ---------------------------------------------------------------------------
// Triggering
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse>
trigger(const std::string &scheduleId, const utils::AuditIdentity &identity,
        const std::string &source) {
  if (!uuid(scheduleId))
    co_return fail("validation_error", "Invalid schedule ID.");
  auto db = drogon::app().getDbClient();

  const std::vector<std::string> params{scheduleId};
  const auto rows = co_await exec(
      db,
      std::string("SELECT tenant_id::text AS tenant_id, "
                  "accounting_unit_id::text AS unit_id, name, mode, "
                  "run_dates::text AS run_dates, frequency, interval_count, "
                  "day_of_month, weekday, to_char(run_time,'HH24:MI') AS run_time, "
                  "starts_on::text AS starts_on, COALESCE(ends_on::text,'') AS "
                  "ends_on, period_offset, require_checklist, auto_payout, "
                  "status, COALESCE(next_run_at::text,'') AS next_run_at, "
                  "COALESCE(created_by_user_id::text,'') AS created_by FROM "
                  "pay_process_schedules WHERE id=$1::uuid AND "
                  "is_deleted=false"),
      params);
  if (rows.empty())
    co_return fail("not_found", "Payroll schedule not found.");
  const auto &row = rows[0];
  const std::string tenant = column(row, "tenant_id");
  const std::string unit = column(row, "unit_id");
  if (identity.hasTenant() && identity.tenantId != tenant)
    co_return fail("forbidden", "This schedule belongs to another tenant.");
  const std::string status = column(row, "status");
  if (status != "active")
    co_return fail("conflict",
                   "This schedule is not active; resume it before running.");
  const std::string actor =
      identity.userId.empty() ? column(row, "created_by") : identity.userId;

  // The occurrence that fires now defines the pay period.
  const std::string nextRunAt = column(row, "next_run_at");
  long long fired = nowEpoch();
  DateParts firedDate = civilFromDays(fired / 86400);
  if (!nextRunAt.empty()) {
    DateParts scheduled;
    if (parseDate(nextRunAt, scheduled))
      firedDate = scheduled;
  }
  if (fired < 0)
    fired = nowEpoch();
  int month = 0;
  int year = 0;
  const std::string period = periodForDate(
      firedDate, row["period_offset"].as<int>(), month, year);

  // require_checklist=false lets a schedule run through blocking checks; the
  // run keeps them on its checklist and in its notes.
  auto processed = co_await payroll_internal::processRun(
      tenant, unit, actor, month, year,
      source == "manual" ? "manual" : "scheduled", scheduleId, std::string(),
      row["require_checklist"].as<bool>());

  std::string message;
  int httpStatus = 200;
  std::string runId;
  if (processed.success) {
    runId = processed.result["run"]["id"].asString();
    message = "Processed " + period + " payroll.";
    if (row["auto_payout"].as<bool>() && !runId.empty()) {
      // Salaries can only leave the float once the payroll journal created the
      // net-pay liability, so an unattended payout posts the journal first.
      utils::AuditIdentity who;
      who.tenantId = tenant;
      who.userId = actor;
      const auto posted = co_await PayrollProcessingService::execute(
          "runs", "post", runId, Json::Value(Json::objectValue), who, unit);
      if (!posted.success) {
        message += " Journal not posted, so salaries stay unpaid: " +
                   posted.error["message"].asString();
      } else {
        const auto payout = co_await PayrollFloatAccountService::payoutRun(
            tenant, unit, runId, actor, true);
        if (payout.success)
          message += " Journal posted and salaries paid from the float.";
        else
          message += " Journal posted, but the float payout did not complete: " +
                     payout.error["message"].asString();
      }
    }
  } else {
    httpStatus = 409;
    message = processed.error["message"].asString();
  }

  // Advance the schedule to its next occurrence.
  ScheduleInput input;
  input.name = column(row, "name");
  input.mode = column(row, "mode");
  input.frequency = column(row, "frequency");
  input.intervalCount = row["interval_count"].as<int>();
  input.dayOfMonth = row["day_of_month"].isNull() ? 0 : row["day_of_month"].as<int>();
  input.weekday = row["weekday"].isNull() ? -1 : row["weekday"].as<int>();
  input.runTime = column(row, "run_time");
  parseDate(column(row, "starts_on"), input.startsOn);
  if (!column(row, "ends_on").empty() && parseDate(column(row, "ends_on"), input.endsOn))
    input.hasEndsOn = true;
  Json::Value dates;
  Json::Reader reader;
  if (reader.parse(column(row, "run_dates"), dates) && dates.isArray())
    for (const auto &date : dates) {
      DateParts parsed;
      if (date.isString() && parseDate(date.asString(), parsed))
        input.runDates.push_back(parsed);
    }
  const long long after = std::max(
      fired, !nextRunAt.empty() ? timestampOf(firedDate, 0, 0) + 86399 : fired);
  const long long next = nextOccurrence(input, after);

  std::vector<std::string> updateParams{
      scheduleId,
      processed.success ? "processed" : "failed",
      message,
      runId,
      next > 0 ? isoFromEpoch(next) : std::string(),
      next > 0 ? std::string("active") : std::string("completed")};
  co_await exec(
      db,
      "UPDATE pay_process_schedules SET last_run_at=now(), "
      "last_run_status=$2, last_run_message=$3, "
      "last_run_id=NULLIF($4,'')::uuid, next_run_at=NULLIF($5,'')::timestamptz, "
      "status=$6, last_modified_at=now(), version=version+1 WHERE id=$1::uuid",
      updateParams);

  dto::BaseApiResponse r;
  r.success = processed.success;
  if (!processed.success)
    r.error = processed.error;
  r.result["scheduleId"] = scheduleId;
  r.result["period"] = period;
  r.result["month"] = month;
  r.result["year"] = year;
  r.result["message"] = message;
  r.result["run"] = processed.result["run"];
  r.result["nextRunAt"] = next > 0 ? Json::Value(isoFromEpoch(next))
                                   : Json::Value(Json::nullValue);
  r.result["httpStatus"] = httpStatus;
  co_return r;
}

drogon::Task<dto::BaseApiResponse> runDue() {
  auto db = drogon::app().getDbClient();
  const auto rows = co_await db->execSqlCoro(
      "SELECT id::text AS id FROM pay_process_schedules WHERE "
      "is_deleted=false AND status='active' AND next_run_at IS NOT NULL AND "
      "next_run_at <= now() ORDER BY next_run_at LIMIT 20");
  dto::BaseApiResponse r;
  r.success = true;
  r.result["data"] = Json::arrayValue;
  int processed = 0;
  int failed = 0;
  for (const auto &row : rows) {
    const auto result = co_await trigger(
        column(row, "id"), utils::AuditIdentity{}, "scheduler");
    Json::Value item;
    item["scheduleId"] = column(row, "id");
    item["success"] = result.success;
    item["message"] = result.success ? result.result["message"]
                                     : result.error["message"];
    r.result["data"].append(item);
    if (result.success)
      ++processed;
    else
      ++failed;
  }
  r.result["processed"] = processed;
  r.result["failed"] = failed;
  r.result["due"] = static_cast<int>(rows.size());
  co_return r;
}

// ---------------------------------------------------------------------------
// CRUD
// ---------------------------------------------------------------------------

drogon::Task<dto::BaseApiResponse>
execute(std::string /*resource*/, std::string action, std::string id,
        Json::Value body, utils::AuditIdentity identity, std::string unitId) {
  if (!uuid(identity.tenantId) || !uuid(identity.userId))
    co_return fail("unauthorized", "Tenant authentication required.");
  if (!uuid(unitId))
    co_return fail("validation_error",
                   "Select a business before scheduling payroll.");
  if (!body.isObject())
    body = Json::Value(Json::objectValue);

  try {
    auto db = drogon::app().getDbClient();
    if (!(co_await unit_guard::activeUnitOwned(db, identity.tenantId, unitId,
                                               identity.userId)))
      co_return fail("forbidden", "This business is not available to you.");

    if (action == "list") {
      const std::vector<std::string> args_824{identity.tenantId, unitId};
      const auto rows = co_await exec(
          db,
          std::string("SELECT ") + scheduleProjection() +
              " FROM pay_process_schedules WHERE tenant_id=$1 AND "
              "accounting_unit_id=$2 AND is_deleted=false ORDER BY "
              "CASE status WHEN 'active' THEN 0 WHEN 'paused' THEN 1 ELSE 2 "
              "END, COALESCE(next_run_at, 'infinity'::timestamptz), "
              "created_at DESC",
          args_824);
      dto::BaseApiResponse r;
      r.success = true;
      r.result["data"] = Json::arrayValue;
      for (const auto &row : rows)
        r.result["data"].append(scheduleRecord(row));
      r.result["totalCount"] = Json::UInt64(rows.size());
      co_return r;
    }

    if (action == "create") {
      const auto parsed = parseInput(body, Json::Value());
      if (!parsed.error.empty())
        co_return fail("validation_error", parsed.error);
      const long long next = nextOccurrence(parsed.input, nowEpoch());
      if (next == 0)
        co_return fail("validation_error",
                       "The schedule has no future run date. Choose a date or "
                       "recurrence that starts in the future.");
      Json::Value dates(Json::arrayValue);
      for (const auto &date : parsed.input.runDates)
        dates.append(isoDate(date));
      const std::vector<std::string> params{
          identity.tenantId,
          unitId,
          parsed.input.name,
          parsed.input.mode,
          jsonText(dates),
          parsed.input.frequency,
          std::to_string(parsed.input.intervalCount),
          parsed.input.dayOfMonth > 0 ? std::to_string(parsed.input.dayOfMonth)
                                      : std::string(),
          parsed.input.weekday >= 0 ? std::to_string(parsed.input.weekday)
                                    : std::string(),
          parsed.input.runTime,
          isoDate(parsed.input.startsOn),
          parsed.input.hasEndsOn ? isoDate(parsed.input.endsOn) : std::string(),
          std::to_string(parsed.input.periodOffset),
          parsed.input.requireChecklist ? "true" : "false",
          parsed.input.autoPayout ? "true" : "false",
          parsed.input.notifyEmail,
          isoFromEpoch(next),
          quartzCron(parsed.input),
          identity.userId};
      const auto inserted = co_await exec(
          db,
          std::string("INSERT INTO pay_process_schedules(tenant_id,") +
              "accounting_unit_id,name,mode,run_dates,frequency,"
              "interval_count,day_of_month,weekday,"
                  "to_char(run_time,'HH24:MI') AS run_time,starts_on,ends_on,"
              "period_offset,require_checklist,auto_payout,notify_email,"
              "next_run_at,quartz_schedule,created_by_user_id) VALUES("
              "$1,$2,$3,$4,$5::jsonb,$6,$7::int,NULLIF($8,'')::int,"
              "NULLIF($9,'')::int,$10::time,"
              "$11::date,NULLIF($12,'')::date,$13::int,$14::boolean,"
              "$15::boolean,$16,$17::timestamptz,$18,$19::uuid) RETURNING " +
              scheduleProjection(),
          params);
      if (inserted.empty())
        co_return fail("database_error", "Unable to save the schedule.");

      const std::string scheduleId = column(inserted[0], "id");
      co_await registerTick();
      const auto jobName =
          co_await registerJob(scheduleId, parsed.input.name, parsed.input);
      if (!jobName.empty()) {
        const std::vector<std::string> args_898{scheduleId, jobName};
        co_await exec(
            db,
            "UPDATE pay_process_schedules SET external_job_id=$2, "
            "last_modified_at=now() WHERE id=$1::uuid",
            args_898);
      }

      dto::BaseApiResponse r;
      r.success = true;
      r.result = scheduleRecord(inserted[0]);
      r.result["schedulerRegistered"] = !jobName.empty();
      r.result["message"] =
          "Payroll scheduled. Next run " + isoFromEpoch(next) + " UTC.";
      co_return r;
    }

    if (action == "update" || action == "delete" ||
        action == "run-now") {
      if (!uuid(id))
        co_return fail("validation_error", "Invalid schedule ID.");
      const std::vector<std::string> args_917{identity.tenantId, unitId, id};
      const auto currentRows = co_await exec(
          db,
          std::string("SELECT tenant_id::text AS tenant_id, ") +
              scheduleProjection() + " FROM pay_process_schedules WHERE "
              "tenant_id=$1 AND accounting_unit_id=$2 AND id=$3::uuid AND "
              "is_deleted=false",
          args_917);
      if (currentRows.empty())
        co_return fail("not_found", "Payroll schedule not found.");

      if (action == "delete") {
        const std::vector<std::string> args_928{identity.tenantId, unitId, id, identity.userId};
        co_await exec(
            db,
            "UPDATE pay_process_schedules SET is_deleted=true, "
            "deleted_at=now(), deleted_by_user_id=$3::uuid, "
            "last_modified_at=now(), version=version+1 WHERE tenant_id=$1 AND "
            "accounting_unit_id=$2 AND id=$4::uuid",
            args_928);
        dto::BaseApiResponse r;
        r.success = true;
        r.result["id"] = id;
        r.result["message"] = "Schedule removed.";
        co_return r;
      }

      if (action == "run-now") {
        co_return co_await trigger(id, identity, "manual");
      }

      // update: merge the stored definition with the submitted fields.
      Json::Value current = scheduleRecord(currentRows[0]);
      Json::Value storedDates(Json::arrayValue);
      {
        Json::Value parsedDates;
        Json::Reader dateReader;
        if (dateReader.parse(column(currentRows[0], "run_dates"), parsedDates) &&
            parsedDates.isArray())
          storedDates = parsedDates;
      }
      current["run_dates"] = storedDates;
      current["starts_on"] = column(currentRows[0], "starts_on");
      current["ends_on"] = column(currentRows[0], "ends_on");
      current["run_time"] = column(currentRows[0], "run_time");
      current["notify_email"] = column(currentRows[0], "notify_email");
      current["interval_count"] = currentRows[0]["interval_count"].as<int>();
      current["day_of_month"] =
          currentRows[0]["day_of_month"].isNull()
              ? Json::Value()
              : Json::Value(currentRows[0]["day_of_month"].as<int>());
      current["weekday"] = currentRows[0]["weekday"].isNull()
                               ? Json::Value()
                               : Json::Value(currentRows[0]["weekday"].as<int>());
      current["period_offset"] = currentRows[0]["period_offset"].as<int>();
      current["require_checklist"] =
          currentRows[0]["require_checklist"].as<bool>();
      current["auto_payout"] = currentRows[0]["auto_payout"].as<bool>();
      current["status"] = column(currentRows[0], "status");
      current["mode"] = column(currentRows[0], "mode");
      current["frequency"] = column(currentRows[0], "frequency");
      current["name"] = column(currentRows[0], "name");
      if (body.isMember("runDates"))
        current["run_dates"] = jsonText(body["runDates"]);

      const auto parsed = parseInput(body, current);
      if (!parsed.error.empty())
        co_return fail("validation_error", parsed.error);
      const long long next = parsed.input.status == "active"
                                 ? nextOccurrence(parsed.input, nowEpoch())
                                 : 0;
      if (parsed.input.status == "active" && next == 0)
        co_return fail("validation_error",
                       "The schedule has no future run date. Choose a future "
                       "date before resuming.");
      Json::Value dates(Json::arrayValue);
      for (const auto &date : parsed.input.runDates)
        dates.append(isoDate(date));
      const std::vector<std::string> params{
          identity.tenantId,
          unitId,
          id,
          parsed.input.name,
          parsed.input.mode,
          jsonText(dates),
          parsed.input.frequency,
          std::to_string(parsed.input.intervalCount),
          parsed.input.dayOfMonth > 0 ? std::to_string(parsed.input.dayOfMonth)
                                      : std::string(),
          parsed.input.weekday >= 0 ? std::to_string(parsed.input.weekday)
                                    : std::string(),
          parsed.input.runTime,
          isoDate(parsed.input.startsOn),
          parsed.input.hasEndsOn ? isoDate(parsed.input.endsOn) : std::string(),
          std::to_string(parsed.input.periodOffset),
          parsed.input.requireChecklist ? "true" : "false",
          parsed.input.autoPayout ? "true" : "false",
          parsed.input.notifyEmail,
          parsed.input.status,
          next > 0 ? isoFromEpoch(next) : std::string(),
          quartzCron(parsed.input),
          identity.userId};
      const auto updated = co_await exec(
          db,
          std::string("UPDATE pay_process_schedules SET name=$4,mode=$5,") +
              "run_dates=$6::jsonb,frequency=$7,interval_count=$8::int,"
              "day_of_month=NULLIF($9,'')::int,"
              "weekday=NULLIF($10,'')::int,run_time=$11::time,"
              "starts_on=$12::date,ends_on=NULLIF($13,'')::date,"
              "period_offset=$14::int,require_checklist=$15::boolean,"
              "auto_payout=$16::boolean,notify_email=$17,status=$18,"
              "next_run_at=NULLIF($19,'')::timestamptz,quartz_schedule=$20,"
              "last_modified_at=now(),last_modified_by_user_id=$21::uuid,"
              "version=version+1 WHERE tenant_id=$1 AND "
              "accounting_unit_id=$2 AND id=$3::uuid AND is_deleted=false "
              "RETURNING " +
              scheduleProjection(),
          params);
      if (updated.empty())
        co_return fail("not_found", "Payroll schedule not found.");
      co_await registerTick();
      const auto jobName =
          co_await registerJob(id, parsed.input.name, parsed.input);
      dto::BaseApiResponse r;
      r.success = true;
      r.result = scheduleRecord(updated[0]);
      r.result["schedulerRegistered"] = !jobName.empty();
      co_return r;
    }

    co_return fail("validation_error", "Unknown schedule operation.");
  } catch (const drogon::orm::UniqueViolation &) {
    co_return fail("conflict", "A schedule with this name already exists.");
  } catch (const std::exception &e) {
    LOG_ERROR << "Payroll schedule request failed: " << e.what();
    co_return fail("database_error",
                   "Payroll scheduling unavailable. Apply migration 067 and "
                   "retry.");
  }
}

} // namespace business_desk::domain_services::payroll_schedules
