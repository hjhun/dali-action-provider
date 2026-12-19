#include "model/calendar_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>

namespace calendar_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS calendar_events (
  id                  TEXT PRIMARY KEY,
  title               TEXT NOT NULL,
  start_date          TEXT NOT NULL,
  end_date            TEXT NOT NULL,
  note                TEXT NOT NULL DEFAULT '',
  location            TEXT NOT NULL DEFAULT '',
  is_all_day          INTEGER NOT NULL DEFAULT 0,
  timezone            TEXT NOT NULL DEFAULT 'UTC',
  color_id            TEXT NOT NULL DEFAULT 'blue',
  calendar_id         TEXT NOT NULL DEFAULT 'default',
  calendar_name       TEXT NOT NULL DEFAULT 'Personal',
  alarms_csv          TEXT NOT NULL DEFAULT '',
  recur_freq          TEXT NOT NULL DEFAULT '',
  recur_interval      INTEGER NOT NULL DEFAULT 1,
  recur_count         INTEGER NOT NULL DEFAULT 0,
  recur_until         TEXT NOT NULL DEFAULT '',
  excluded_dates_csv  TEXT NOT NULL DEFAULT '',
  updated_at          TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) {
    return {};
  }
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

void BindText(sqlite3_stmt* stmt, int idx, const std::string& val) {
  sqlite3_bind_text(stmt, idx, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
}

bool IsLeapYear(int y) {
  return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

bool ParseTwoDigits(const std::string& s, size_t pos, int& out) {
  if (pos + 2 > s.size() || !std::isdigit(static_cast<unsigned char>(s[pos])) ||
      !std::isdigit(static_cast<unsigned char>(s[pos + 1]))) {
    return false;
  }
  out = (s[pos] - '0') * 10 + (s[pos + 1] - '0');
  return true;
}

std::string AddOneHourFallback(const std::string& start, bool all_day) {
  if (all_day || start.size() <= 10) {
    return CalendarModel::ExtractDatePart(start);
  }
  int hh = 0;
  int mm = 0;
  if (start.size() >= 16 && start[10] == 'T' && ParseTwoDigits(start, 11, hh) &&
      start[13] == ':' && ParseTwoDigits(start, 14, mm)) {
    std::string tail = start.substr(16);
    if (hh < 23) {
      char buf[16];
      std::snprintf(buf, sizeof(buf), "T%02d:%02d", hh + 1, mm);
      return start.substr(0, 10) + buf + tail;
    }
    return CalendarModel::AddDaysToDate(start.substr(0, 10), 1) +
           "T00:" + (mm < 10 ? "0" : "") + std::to_string(mm) + tail;
  }
  return start;
}

std::string ReplaceDatePart(const std::string& iso, const std::string& ymd) {
  if (iso.size() <= 10) {
    return ymd;
  }
  return ymd + iso.substr(10);
}

std::string FormatMonthDay(int y, int m, int d) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  return std::string(buf);
}

}  // namespace

CalendarModel::CalendarModel(action_common::StateStore& store) : store_(store) {}

int CalendarModel::DaysInMonth(int year, int month) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) {
    return 0;
  }
  if (month == 2 && IsLeapYear(year)) {
    return 29;
  }
  return kDays[month - 1];
}

int CalendarModel::DayOfWeek(int year, int month, int day) {
  // Tomohiko Sakamoto's algorithm (0=Sun..6=Sat).
  static constexpr int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int y = year;
  if (month < 3) {
    y -= 1;
  }
  return (y + y / 4 - y / 100 + y / 400 + t[month - 1] + day) % 7;
}

std::string CalendarModel::FormatYmd(int y, int m, int d) {
  return FormatMonthDay(y, m, d);
}

bool CalendarModel::ParseYmd(const std::string& s, int& y, int& m, int& d) {
  if (s.size() < 10) {
    return false;
  }
  for (size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
    if (!std::isdigit(static_cast<unsigned char>(s[i]))) {
      return false;
    }
  }
  if (s[4] != '-' || s[7] != '-') {
    return false;
  }
  y = std::atoi(s.substr(0, 4).c_str());
  m = std::atoi(s.substr(5, 2).c_str());
  d = std::atoi(s.substr(8, 2).c_str());
  if (y < 1970 || y > 2199 || m < 1 || m > 12) {
    return false;
  }
  return d >= 1 && d <= DaysInMonth(y, m);
}

bool CalendarModel::IsValidIsoDate(const std::string& s) {
  int y = 0;
  int m = 0;
  int d = 0;
  if (!ParseYmd(s, y, m, d)) {
    return false;
  }
  if (s.size() == 10) {
    return true;
  }
  if (s[10] != 'T' && s[10] != ' ') {
    return false;
  }
  int hh = 0;
  int mm = 0;
  if (!ParseTwoDigits(s, 11, hh) || s.size() < 16 || s[13] != ':' ||
      !ParseTwoDigits(s, 14, mm)) {
    return false;
  }
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59) {
    return false;
  }
  size_t pos = 16;
  if (pos < s.size() && s[pos] == ':') {
    int ss = 0;
    if (!ParseTwoDigits(s, pos + 1, ss) || ss < 0 || ss > 59) {
      return false;
    }
    pos += 3;
  }
  if (pos == s.size()) {
    return true;
  }
  if (s[pos] == 'Z' && pos + 1 == s.size()) {
    return true;
  }
  if ((s[pos] == '+' || s[pos] == '-') && pos + 6 == s.size() &&
      s[pos + 3] == ':') {
    int oh = 0;
    int om = 0;
    return ParseTwoDigits(s, pos + 1, oh) && ParseTwoDigits(s, pos + 4, om) &&
           oh <= 23 && om <= 59;
  }
  return false;
}

std::string CalendarModel::ExtractDatePart(const std::string& iso) {
  return iso.size() >= 10 ? iso.substr(0, 10) : iso;
}

std::string CalendarModel::TodayDateString() {
  std::time_t now = std::time(nullptr);
  struct tm tm_buf{};
  localtime_r(&now, &tm_buf);
  return FormatYmd(tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday);
}

std::string CalendarModel::AddDaysToDate(const std::string& date_ymd,
                                         int days) {
  int y = 0;
  int m = 0;
  int d = 0;
  if (!ParseYmd(date_ymd, y, m, d)) {
    return date_ymd;
  }
  struct tm t{};
  t.tm_year = y - 1900;
  t.tm_mon = m - 1;
  t.tm_mday = d + days;
  t.tm_hour = 12;
  std::mktime(&t);
  return FormatYmd(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

std::string CalendarModel::SerializeAlarms(
    const std::vector<CalendarAlarm>& alarms) {
  std::ostringstream oss;
  for (size_t i = 0; i < alarms.size(); ++i) {
    if (i > 0) {
      oss << ';';
    }
    oss << alarms[i].minutes_before << ':' << alarms[i].method;
  }
  return oss.str();
}

std::vector<CalendarAlarm> CalendarModel::DeserializeAlarms(
    const std::string& s) {
  std::vector<CalendarAlarm> out;
  if (s.empty()) {
    return out;
  }
  std::istringstream iss(s);
  std::string tok;
  while (std::getline(iss, tok, ';')) {
    if (tok.empty()) {
      continue;
    }
    const auto colon = tok.find(':');
    CalendarAlarm a;
    if (colon == std::string::npos) {
      a.minutes_before = std::atoi(tok.c_str());
    } else {
      a.minutes_before = std::atoi(tok.substr(0, colon).c_str());
      a.method = tok.substr(colon + 1);
    }
    out.push_back(std::move(a));
  }
  return out;
}

std::string CalendarModel::SerializeExcluded(
    const std::vector<std::string>& dates) {
  std::ostringstream oss;
  for (size_t i = 0; i < dates.size(); ++i) {
    if (i > 0) {
      oss << ',';
    }
    oss << dates[i];
  }
  return oss.str();
}

std::vector<std::string> CalendarModel::DeserializeExcluded(
    const std::string& s) {
  std::vector<std::string> out;
  if (s.empty()) {
    return out;
  }
  std::istringstream iss(s);
  std::string tok;
  while (std::getline(iss, tok, ',')) {
    if (!tok.empty()) {
      out.push_back(tok);
    }
  }
  return out;
}

std::string CalendarModel::NextEventId() {
  int seq = 0;
  if (const auto v = store_.GetValue("calendar.next_id"); v.has_value()) {
    seq = std::atoi(v->c_str());
  }
  ++seq;
  store_.SetValue("calendar.next_id", std::to_string(seq));
  return "cal-" + std::to_string(seq);
}

bool CalendarModel::EnsureSeeded() {
  if (!store_.IsOpen()) {
    return false;
  }
  if (!store_.Exec(kSchemaSql)) {
    return false;
  }
  store_.Exec(
      "UPDATE calendar_events SET recur_freq = lower(recur_freq) "
      "WHERE recur_freq != lower(recur_freq);");
  if (store_.GetValue("calendar.events_seeded") == "1") {
    return true;
  }

  const std::string today = TodayDateString();
  const std::string tomorrow = AddDaysToDate(today, 1);
  const std::string plus3 = AddDaysToDate(today, 3);
  const std::string minus2 = AddDaysToDate(today, -2);

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    auto insert_seed = [&](const CalendarEvent& ev) -> bool {
      sqlite3_stmt* stmt = nullptr;
      const char* sql = R"(
        INSERT OR IGNORE INTO calendar_events
          (id, title, start_date, end_date, note, location, is_all_day, timezone,
           color_id, calendar_id, calendar_name, alarms_csv, recur_freq, recur_interval,
           recur_count, recur_until, excluded_dates_csv)
        VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17);
      )";
      if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) !=
          SQLITE_OK) {
        return false;
      }
      BindText(stmt, 1, ev.id);
      BindText(stmt, 2, ev.title);
      BindText(stmt, 3, ev.start_date);
      BindText(stmt, 4, ev.end_date);
      BindText(stmt, 5, ev.note);
      BindText(stmt, 6, ev.location);
      sqlite3_bind_int(stmt, 7, ev.is_all_day ? 1 : 0);
      BindText(stmt, 8, ev.timezone);
      BindText(stmt, 9, ev.color_id);
      BindText(stmt, 10, ev.calendar_id);
      BindText(stmt, 11, ev.calendar_name);
      BindText(stmt, 12,
               ev.alarms ? SerializeAlarms(*ev.alarms) : "10:notification");
      BindText(stmt, 13, ev.recurrence ? ev.recurrence->frequency : "");
      sqlite3_bind_int(
          stmt, 14, ev.recurrence ? std::max(1, ev.recurrence->interval) : 1);
      sqlite3_bind_int(stmt, 15, ev.recurrence ? ev.recurrence->count : 0);
      BindText(stmt, 16, ev.recurrence ? ev.recurrence->until : "");
      BindText(stmt, 17, "");
      const int rc = sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      return rc == SQLITE_DONE;
    };

    CalendarEvent e1;
    e1.id = "cal-1";
    e1.title = "Team Architecture Sync";
    e1.start_date = today + "T10:00:00Z";
    e1.end_date = today + "T11:00:00Z";
    e1.location = "Room 402";
    e1.note = "Review One UI Wave 2 milestones";
    e1.color_id = "blue";
    e1.calendar_id = "work";
    e1.calendar_name = "Work";
    e1.alarms = std::vector<CalendarAlarm>{{10, "notification"}};

    CalendarEvent e2;
    e2.id = "cal-2";
    e2.title = "Family Dinner";
    e2.start_date = today + "T19:00:00Z";
    e2.end_date = today + "T21:00:00Z";
    e2.location = "Gangnam Grill";
    e2.note = "Book window table";
    e2.color_id = "green";
    e2.calendar_id = "personal";
    e2.calendar_name = "Personal";
    e2.alarms = std::vector<CalendarAlarm>{{30, "notification"}};

    CalendarEvent e3;
    e3.id = "cal-3";
    e3.title = "Morning Standup";
    e3.start_date = minus2 + "T09:30:00Z";
    e3.end_date = minus2 + "T09:45:00Z";
    e3.location = "Online";
    e3.color_id = "orange";
    e3.calendar_id = "work";
    e3.calendar_name = "Work";
    e3.recurrence = CalendarRecurrence{"daily", 1, 10, ""};
    e3.alarms = std::vector<CalendarAlarm>{{5, "notification"}};

    CalendarEvent e4;
    e4.id = "cal-4";
    e4.title = "Dental Checkup";
    e4.start_date = tomorrow + "T14:00:00Z";
    e4.end_date = tomorrow + "T15:00:00Z";
    e4.location = "Seoul Dental Clinic";
    e4.color_id = "red";
    e4.calendar_id = "health";
    e4.calendar_name = "Health";
    e4.alarms = std::vector<CalendarAlarm>{{60, "notification"}};

    CalendarEvent e5;
    e5.id = "cal-5";
    e5.title = "Year-End Release Freeze";
    e5.start_date = plus3;
    e5.end_date = plus3;
    e5.is_all_day = true;
    e5.color_id = "red";
    e5.calendar_id = "work";
    e5.calendar_name = "Work";
    e5.alarms = std::vector<CalendarAlarm>{};

    if (!insert_seed(e1) || !insert_seed(e2) || !insert_seed(e3) ||
        !insert_seed(e4) || !insert_seed(e5)) {
      return false;
    }
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('calendar.seeded', '1'),"
        "('calendar.events_seeded', '1'),"
        "('calendar.next_id', '5'),"
        "('calendar.last_action', 'ready'),"
        "('calendar.last_detail', 'Calendar One UI initialized'),"
        "('calendar.action_count', '0');");
  });
}

OpResult CalendarModel::AddEvent(CalendarEvent input,
                                 CalendarEvent& created_out) {
  if (input.title.empty()) {
    return {false, "invalid: Title is required"};
  }
  if (input.start_date.empty()) {
    return {false, "invalid: StartDate is required"};
  }
  if (!IsValidIsoDate(input.start_date)) {
    return {false, "invalid: malformed StartDate: " + input.start_date};
  }
  if (!input.end_date.empty() && !IsValidIsoDate(input.end_date)) {
    return {false, "invalid: malformed EndDate: " + input.end_date};
  }

  CalendarEvent ev = std::move(input);
  ev.id = NextEventId();
  if (ev.end_date.empty()) {
    ev.end_date = AddOneHourFallback(ev.start_date, ev.is_all_day);
  }
  if (ev.timezone.empty()) {
    ev.timezone = "UTC";
  }
  if (ev.color_id.empty()) {
    ev.color_id = "blue";
  }
  if (ev.calendar_id.empty()) {
    ev.calendar_id = "default";
  }
  if (ev.calendar_name.empty()) {
    ev.calendar_name = "Personal";
  }
  // Contract: omitting Alarms defaults to 10-minute notification; empty []
  // explicitly saves no alarms.
  if (!ev.alarms.has_value()) {
    ev.alarms = std::vector<CalendarAlarm>{{10, "notification"}};
  }

  if (ev.recurrence.has_value()) {
    ev.recurrence->frequency = ToLower(ev.recurrence->frequency);
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = R"(
      INSERT INTO calendar_events
        (id, title, start_date, end_date, note, location, is_all_day, timezone,
         color_id, calendar_id, calendar_name, alarms_csv, recur_freq, recur_interval,
         recur_count, recur_until, excluded_dates_csv)
      VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17);
    )";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, ev.id);
    BindText(stmt, 2, ev.title);
    BindText(stmt, 3, ev.start_date);
    BindText(stmt, 4, ev.end_date);
    BindText(stmt, 5, ev.note);
    BindText(stmt, 6, ev.location);
    sqlite3_bind_int(stmt, 7, ev.is_all_day ? 1 : 0);
    BindText(stmt, 8, ev.timezone);
    BindText(stmt, 9, ev.color_id);
    BindText(stmt, 10, ev.calendar_id);
    BindText(stmt, 11, ev.calendar_name);
    BindText(stmt, 12, SerializeAlarms(*ev.alarms));
    BindText(stmt, 13, ev.recurrence ? ev.recurrence->frequency : "");
    sqlite3_bind_int(stmt, 14,
                     ev.recurrence ? std::max(1, ev.recurrence->interval) : 1);
    sqlite3_bind_int(stmt, 15, ev.recurrence ? ev.recurrence->count : 0);
    BindText(stmt, 16, ev.recurrence ? ev.recurrence->until : "");
    BindText(stmt, 17, SerializeExcluded(ev.excluded_dates));
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });

  if (!ok) {
    return {false, "Failed to insert calendar event"};
  }
  RecordAction("AddEvent", ev.title + " (" + ev.id + ")");
  created_out = std::move(ev);
  return {true, ""};
}

OpResult CalendarModel::DeleteEvent(const std::string& id,
                                    const std::string& occurrence_start) {
  if (id.empty()) {
    return {false, "invalid: Id is required"};
  }
  const auto existing = FindById(id);
  if (!existing.has_value()) {
    return {false, "invalid: Event not found: " + id};
  }
  if (!occurrence_start.empty() && existing->recurrence.has_value()) {
    std::vector<std::string> excl = existing->excluded_dates;
    const std::string occ_day = ExtractDatePart(occurrence_start);
    if (std::find(excl.begin(), excl.end(), occ_day) == excl.end()) {
      excl.push_back(occ_day);
    }
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      sqlite3_stmt* stmt = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "UPDATE calendar_events SET excluded_dates_csv = ?1, "
              "updated_at = datetime('now') WHERE id = ?2;",
              -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
      }
      BindText(stmt, 1, SerializeExcluded(excl));
      BindText(stmt, 2, id);
      const int rc = sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      return rc == SQLITE_DONE;
    });
    if (!ok) {
      return {false, "Failed to exclude recurring occurrence"};
    }
    RecordAction("DeleteEvent", id + " @ " + occ_day);
    return {true, ""};
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "DELETE FROM calendar_events WHERE id = ?1;", -1,
                           &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, id);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) {
    return {false, "Failed to delete calendar event"};
  }
  RecordAction("DeleteEvent", id);
  return {true, ""};
}

OpResult CalendarModel::UpdateEvent(const std::string& id,
                                    const CalendarEventPatch& patch,
                                    CalendarEvent& updated_out,
                                    const std::string& /*occurrence_start*/) {
  if (id.empty()) {
    return {false, "invalid: Id is required"};
  }
  const auto existing = FindById(id);
  if (!existing.has_value()) {
    return {false, "invalid: Event not found: " + id};
  }
  CalendarEvent ev = *existing;
  if (patch.title.has_value()) {
    if (patch.title->empty()) {
      return {false, "invalid: Title cannot be empty"};
    }
    ev.title = *patch.title;
  }
  if (patch.start_date.has_value()) {
    if (!IsValidIsoDate(*patch.start_date)) {
      return {false, "invalid: malformed StartDate: " + *patch.start_date};
    }
    ev.start_date = *patch.start_date;
  }
  if (patch.end_date.has_value()) {
    if (!IsValidIsoDate(*patch.end_date)) {
      return {false, "invalid: malformed EndDate: " + *patch.end_date};
    }
    ev.end_date = *patch.end_date;
  }
  if (patch.note.has_value()) {
    ev.note = *patch.note;
  }
  if (patch.location.has_value()) {
    ev.location = *patch.location;
  }
  if (patch.is_all_day.has_value()) {
    ev.is_all_day = *patch.is_all_day;
  }
  if (patch.timezone.has_value()) {
    ev.timezone = *patch.timezone;
  }
  if (patch.color_id.has_value()) {
    ev.color_id = *patch.color_id;
  }
  if (patch.calendar_id.has_value()) {
    ev.calendar_id = *patch.calendar_id;
  }
  if (patch.calendar_name.has_value()) {
    ev.calendar_name = *patch.calendar_name;
  }
  if (patch.alarms.has_value()) {
    ev.alarms = *patch.alarms;
  }
  if (patch.recurrence.has_value()) {
    ev.recurrence = *patch.recurrence;
  }

  if (ev.recurrence.has_value()) {
    ev.recurrence->frequency = ToLower(ev.recurrence->frequency);
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = R"(
      UPDATE calendar_events SET
        title = ?1, start_date = ?2, end_date = ?3, note = ?4, location = ?5,
        is_all_day = ?6, timezone = ?7, color_id = ?8, calendar_id = ?9,
        calendar_name = ?10, alarms_csv = ?11, recur_freq = ?12,
        recur_interval = ?13, recur_count = ?14, recur_until = ?15,
        updated_at = datetime('now')
      WHERE id = ?16;
    )";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, ev.title);
    BindText(stmt, 2, ev.start_date);
    BindText(stmt, 3, ev.end_date);
    BindText(stmt, 4, ev.note);
    BindText(stmt, 5, ev.location);
    sqlite3_bind_int(stmt, 6, ev.is_all_day ? 1 : 0);
    BindText(stmt, 7, ev.timezone);
    BindText(stmt, 8, ev.color_id);
    BindText(stmt, 9, ev.calendar_id);
    BindText(stmt, 10, ev.calendar_name);
    BindText(stmt, 11, ev.alarms ? SerializeAlarms(*ev.alarms) : std::string());
    BindText(stmt, 12, ev.recurrence ? ev.recurrence->frequency : "");
    sqlite3_bind_int(stmt, 13,
                     ev.recurrence ? std::max(1, ev.recurrence->interval) : 1);
    sqlite3_bind_int(stmt, 14, ev.recurrence ? ev.recurrence->count : 0);
    BindText(stmt, 15, ev.recurrence ? ev.recurrence->until : "");
    BindText(stmt, 16, ev.id);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) {
    return {false, "Failed to update calendar event"};
  }
  RecordAction("UpdateEvent", ev.title + " (" + ev.id + ")");
  updated_out = std::move(ev);
  return {true, ""};
}

std::optional<CalendarEvent> CalendarModel::FindById(
    const std::string& id) const {
  if (id.empty() || !store_.Handle()) {
    return std::nullopt;
  }
  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, title, start_date, end_date, note, location, is_all_day,
           timezone, color_id, calendar_id, calendar_name, alarms_csv,
           recur_freq, recur_interval, recur_count, recur_until,
           excluded_dates_csv
    FROM calendar_events WHERE id = ?1;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return std::nullopt;
  }
  BindText(stmt, 1, id);
  std::optional<CalendarEvent> res;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    CalendarEvent ev;
    ev.id = ReadColText(stmt, 0);
    ev.title = ReadColText(stmt, 1);
    ev.start_date = ReadColText(stmt, 2);
    ev.end_date = ReadColText(stmt, 3);
    ev.note = ReadColText(stmt, 4);
    ev.location = ReadColText(stmt, 5);
    ev.is_all_day = sqlite3_column_int(stmt, 6) != 0;
    ev.timezone = ReadColText(stmt, 7);
    ev.color_id = ReadColText(stmt, 8);
    ev.calendar_id = ReadColText(stmt, 9);
    ev.calendar_name = ReadColText(stmt, 10);
    ev.alarms = DeserializeAlarms(ReadColText(stmt, 11));
    const std::string rfreq = ReadColText(stmt, 12);
    if (!rfreq.empty()) {
      ev.recurrence = CalendarRecurrence{rfreq, sqlite3_column_int(stmt, 13),
                                         sqlite3_column_int(stmt, 14),
                                         ReadColText(stmt, 15)};
    }
    ev.excluded_dates = DeserializeExcluded(ReadColText(stmt, 16));
    res = std::move(ev);
  }
  sqlite3_finalize(stmt);
  return res;
}

std::vector<CalendarEvent> CalendarModel::SearchEvents(
    const CalendarQuery& query) const {
  std::vector<CalendarEvent> out;
  sqlite3* db = store_.Handle();
  if (!db) {
    return out;
  }

  const std::string win_start = query.start_date && !query.start_date->empty()
                                    ? ExtractDatePart(*query.start_date)
                                    : TodayDateString();
  const std::string win_end = query.end_date && !query.end_date->empty()
                                  ? ExtractDatePart(*query.end_date)
                                  : AddDaysToDate(win_start, 30);
  const std::string kw =
      query.keyword ? ToLower(*query.keyword) : std::string();
  const int max_limit = query.limit > 0 ? query.limit : 50;

  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, title, start_date, end_date, note, location, is_all_day,
           timezone, color_id, calendar_id, calendar_name, alarms_csv,
           recur_freq, recur_interval, recur_count, recur_until,
           excluded_dates_csv
    FROM calendar_events ORDER BY start_date ASC;
  )";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    CalendarEvent base;
    base.id = ReadColText(stmt, 0);
    base.title = ReadColText(stmt, 1);
    base.start_date = ReadColText(stmt, 2);
    base.end_date = ReadColText(stmt, 3);
    base.note = ReadColText(stmt, 4);
    base.location = ReadColText(stmt, 5);
    base.is_all_day = sqlite3_column_int(stmt, 6) != 0;
    base.timezone = ReadColText(stmt, 7);
    base.color_id = ReadColText(stmt, 8);
    base.calendar_id = ReadColText(stmt, 9);
    base.calendar_name = ReadColText(stmt, 10);
    base.alarms = DeserializeAlarms(ReadColText(stmt, 11));
    const std::string rfreq = ReadColText(stmt, 12);
    if (!rfreq.empty()) {
      base.recurrence = CalendarRecurrence{rfreq, sqlite3_column_int(stmt, 13),
                                           sqlite3_column_int(stmt, 14),
                                           ReadColText(stmt, 15)};
    }
    base.excluded_dates = DeserializeExcluded(ReadColText(stmt, 16));

    if (query.calendar_id && !query.calendar_id->empty() &&
        base.calendar_id != *query.calendar_id) {
      continue;
    }
    if (!kw.empty()) {
      const std::string hay =
          ToLower(base.title + " " + base.note + " " + base.location);
      if (hay.find(kw) == std::string::npos) {
        continue;
      }
    }

    if (!base.recurrence.has_value()) {
      const std::string d = ExtractDatePart(base.start_date);
      if (d >= win_start && d <= win_end) {
        out.push_back(std::move(base));
      }
    } else {
      const std::string freq = ToLower(base.recurrence->frequency);
      const int step_days =
          freq == "daily" ? std::max(1, base.recurrence->interval)
                          : (freq == "weekly"
                                 ? 7 * std::max(1, base.recurrence->interval)
                                 : 30 * std::max(1, base.recurrence->interval));
      const int max_occ =
          base.recurrence->count > 0 ? base.recurrence->count : 365;
      const std::string until_ymd =
          base.recurrence->until.empty()
              ? win_end
              : std::min(win_end, ExtractDatePart(base.recurrence->until));
      std::string cur_day = ExtractDatePart(base.start_date);
      for (int i = 0; i < max_occ && cur_day <= until_ymd; ++i) {
        if (cur_day >= win_start) {
          if (std::find(base.excluded_dates.begin(), base.excluded_dates.end(),
                        cur_day) == base.excluded_dates.end()) {
            CalendarEvent occ = base;
            occ.start_date = ReplaceDatePart(base.start_date, cur_day);
            occ.end_date = ReplaceDatePart(base.end_date, cur_day);
            out.push_back(std::move(occ));
          }
        }
        cur_day = AddDaysToDate(cur_day, step_days);
      }
    }
  }
  sqlite3_finalize(stmt);

  std::sort(out.begin(), out.end(),
            [](const CalendarEvent& a, const CalendarEvent& b) {
              return a.start_date < b.start_date;
            });
  if (static_cast<int>(out.size()) > max_limit) {
    out.resize(static_cast<size_t>(max_limit));
  }
  return out;
}

std::vector<CalendarEvent> CalendarModel::EventsForDate(
    const std::string& date_ymd) const {
  CalendarQuery q;
  q.start_date = date_ymd;
  q.end_date = date_ymd;
  q.limit = 100;
  return SearchEvents(q);
}

std::vector<CalendarEvent> CalendarModel::EventsForMonth(int year,
                                                         int month) const {
  CalendarQuery q;
  q.start_date = FormatYmd(year, month, 1);
  q.end_date = FormatYmd(year, month, DaysInMonth(year, month));
  q.limit = 500;
  return SearchEvents(q);
}

bool CalendarModel::RecordAction(const std::string& action_name,
                                 const std::string& detail) {
  const int next_count = ActionCount() + 1;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, action_name);
    BindText(stmt, 2, detail);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
      return false;
    }
    auto upsert = [&](const char* k, const std::string& v) -> bool {
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);",
              -1, &kv, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(kv, 1, k, -1, SQLITE_TRANSIENT);
      BindText(kv, 2, v);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    };
    return upsert("calendar.last_action", action_name) &&
           upsert("calendar.last_detail", detail) &&
           upsert("calendar.action_count", std::to_string(next_count));
  });
}

std::string CalendarModel::LastAction() const {
  return store_.GetValue("calendar.last_action").value_or("ready");
}

std::string CalendarModel::LastDetail() const {
  return store_.GetValue("calendar.last_detail").value_or("Calendar ready");
}

int CalendarModel::ActionCount() const {
  const auto val = store_.GetValue("calendar.action_count");
  if (!val.has_value() || val->empty()) {
    return 0;
  }
  return std::atoi(val->c_str());
}

int CalendarModel::EventCount() const {
  sqlite3* db = store_.Handle();
  if (!db) {
    return 0;
  }
  sqlite3_stmt* stmt = nullptr;
  int count = 0;
  if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM calendar_events;", -1, &stmt,
                         nullptr) == SQLITE_OK) {
    if (sqlite3_step(stmt) == SQLITE_ROW) {
      count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
  }
  return count;
}

std::vector<ActionLogEntry> CalendarModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) {
    return out;
  }
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT action_name, detail, updated_at FROM action_log "
      "ORDER BY id DESC LIMIT ?1;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return out;
}

}  // namespace calendar_domain
