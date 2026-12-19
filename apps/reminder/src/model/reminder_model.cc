#include "model/reminder_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace reminder_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS reminders (
  id                TEXT PRIMARY KEY,
  title             TEXT NOT NULL,
  due_date          TEXT NOT NULL DEFAULT '',
  note              TEXT NOT NULL DEFAULT '',
  state             TEXT NOT NULL DEFAULT 'To-do',
  is_all_day        INTEGER NOT NULL DEFAULT 0,
  category_id       TEXT NOT NULL DEFAULT 'personal',
  category_name     TEXT NOT NULL DEFAULT 'Personal',
  source_app_id     TEXT NOT NULL DEFAULT '',
  external_id       TEXT NOT NULL DEFAULT '',
  notification_body TEXT NOT NULL DEFAULT '',
  extra             TEXT NOT NULL DEFAULT '',
  priority          TEXT NOT NULL DEFAULT 'medium',
  recur_freq        TEXT NOT NULL DEFAULT '',
  recur_interval    INTEGER NOT NULL DEFAULT 1,
  recur_count       INTEGER NOT NULL DEFAULT 0,
  recur_end_date    TEXT NOT NULL DEFAULT '',
  updated_at        TEXT NOT NULL DEFAULT (datetime('now'))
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

int DaysInMonth(int y, int m) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12) return 0;
  if (m == 2 && IsLeapYear(y)) return 29;
  return kDays[m - 1];
}

bool ParseTwoDigits(const std::string& s, size_t pos, int& out) {
  if (pos + 2 > s.size() || !std::isdigit(static_cast<unsigned char>(s[pos])) ||
      !std::isdigit(static_cast<unsigned char>(s[pos + 1]))) {
    return false;
  }
  out = (s[pos] - '0') * 10 + (s[pos + 1] - '0');
  return true;
}

std::string FormatYmd(int y, int m, int d) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  return std::string(buf);
}

ReminderItem RowToItem(sqlite3_stmt* stmt) {
  ReminderItem it;
  it.id = ReadColText(stmt, 0);
  it.title = ReadColText(stmt, 1);
  it.due_date = ReadColText(stmt, 2);
  it.note = ReadColText(stmt, 3);
  it.state = ReadColText(stmt, 4);
  it.is_all_day = sqlite3_column_int(stmt, 5) != 0;
  it.category_id = ReadColText(stmt, 6);
  it.category_name = ReadColText(stmt, 7);
  it.source_app_id = ReadColText(stmt, 8);
  it.external_id = ReadColText(stmt, 9);
  it.notification_body = ReadColText(stmt, 10);
  it.extra = ReadColText(stmt, 11);
  it.priority = ReadColText(stmt, 12);
  const std::string freq = ReadColText(stmt, 13);
  if (!freq.empty()) {
    it.repeat =
        ReminderRepeat{freq, sqlite3_column_int(stmt, 14),
                       sqlite3_column_int(stmt, 15), ReadColText(stmt, 16)};
  }
  return it;
}

}  // namespace

ReminderModel::ReminderModel(action_common::StateStore& store) : store_(store) {}

bool ReminderModel::IsDoneState(const std::string& state) {
  const std::string s = ToLower(state);
  return s == "done" || s == "completed";
}

bool ReminderModel::IsValidIsoDate(const std::string& s) {
  if (s.size() < 10) return false;
  for (size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
    if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
  }
  if (s[4] != '-' || s[7] != '-') return false;
  const int y = std::atoi(s.substr(0, 4).c_str());
  const int m = std::atoi(s.substr(5, 2).c_str());
  const int d = std::atoi(s.substr(8, 2).c_str());
  if (y < 1970 || y > 2199 || m < 1 || m > 12 || d < 1 ||
      d > DaysInMonth(y, m)) {
    return false;
  }
  if (s.size() == 10) return true;
  if (s[10] != 'T' && s[10] != ' ') return false;
  int hh = 0, mm = 0;
  if (s.size() < 16 || !ParseTwoDigits(s, 11, hh) || s[13] != ':' ||
      !ParseTwoDigits(s, 14, mm)) {
    return false;
  }
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return false;
  size_t pos = 16;
  if (pos < s.size() && s[pos] == ':') {
    int ss = 0;
    if (!ParseTwoDigits(s, pos + 1, ss) || ss < 0 || ss > 59) return false;
    pos += 3;
  }
  if (pos == s.size()) return true;
  if (s[pos] == 'Z' && pos + 1 == s.size()) return true;
  if ((s[pos] == '+' || s[pos] == '-') && pos + 6 == s.size() &&
      s[pos + 3] == ':') {
    int oh = 0, om = 0;
    return ParseTwoDigits(s, pos + 1, oh) && ParseTwoDigits(s, pos + 4, om) &&
           oh <= 23 && om <= 59;
  }
  return false;
}

std::string ReminderModel::ExtractDatePart(const std::string& iso) {
  return iso.size() >= 10 ? iso.substr(0, 10) : iso;
}

std::string ReminderModel::TodayDateString() {
  std::time_t now = std::time(nullptr);
  struct tm tm_buf{};
  localtime_r(&now, &tm_buf);
  return FormatYmd(tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday);
}

std::string ReminderModel::AddDaysToDate(const std::string& date_ymd,
                                         int days) {
  if (date_ymd.size() < 10) return date_ymd;
  struct tm t{};
  t.tm_year = std::atoi(date_ymd.substr(0, 4).c_str()) - 1900;
  t.tm_mon = std::atoi(date_ymd.substr(5, 2).c_str()) - 1;
  t.tm_mday = std::atoi(date_ymd.substr(8, 2).c_str()) + days;
  t.tm_hour = 12;
  std::mktime(&t);
  return FormatYmd(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

std::string ReminderModel::NextId() {
  int seq = 0;
  if (const auto v = store_.GetValue("reminder.next_id"); v.has_value()) {
    seq = std::atoi(v->c_str());
  }
  ++seq;
  store_.SetValue("reminder.next_id", std::to_string(seq));
  return "rem-" + std::to_string(seq);
}

bool ReminderModel::EnsureSeeded() {
  if (!store_.IsOpen() || !store_.Exec(kSchemaSql)) {
    return false;
  }
  if (store_.GetValue("reminder.items_seeded") == "1") {
    return true;
  }
  const std::string today = TodayDateString();
  const std::string tomorrow = AddDaysToDate(today, 1);
  const std::string plus4 = AddDaysToDate(today, 4);

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    auto insert_seed = [&](const ReminderItem& it) -> bool {
      sqlite3_stmt* stmt = nullptr;
      const char* sql = R"(
        INSERT OR IGNORE INTO reminders
          (id, title, due_date, note, state, is_all_day, category_id,
           category_name, source_app_id, external_id, notification_body,
           extra, priority, recur_freq, recur_interval, recur_count,
           recur_end_date)
        VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17);
      )";
      if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) !=
          SQLITE_OK) {
        return false;
      }
      BindText(stmt, 1, it.id);
      BindText(stmt, 2, it.title);
      BindText(stmt, 3, it.due_date);
      BindText(stmt, 4, it.note);
      BindText(stmt, 5, it.state);
      sqlite3_bind_int(stmt, 6, it.is_all_day ? 1 : 0);
      BindText(stmt, 7, it.category_id);
      BindText(stmt, 8, it.category_name);
      BindText(stmt, 9, it.source_app_id);
      BindText(stmt, 10, it.external_id);
      BindText(stmt, 11, it.notification_body);
      BindText(stmt, 12, it.extra);
      BindText(stmt, 13, it.priority);
      BindText(stmt, 14, it.repeat ? it.repeat->time_repeat : "");
      sqlite3_bind_int(stmt, 15, it.repeat ? it.repeat->interval : 1);
      sqlite3_bind_int(stmt, 16, it.repeat ? it.repeat->count : 0);
      BindText(stmt, 17, it.repeat ? it.repeat->end_date : "");
      const int rc = sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      return rc == SQLITE_DONE;
    };

    ReminderItem r1;
    r1.id = "rem-1";
    r1.title = "Buy fresh coffee beans";
    r1.due_date = today + "T18:00:00Z";
    r1.note = "Medium roast whole beans";
    r1.state = "To-do";
    r1.category_id = "shopping";
    r1.category_name = "Shopping";
    r1.priority = "high";

    ReminderItem r2;
    r2.id = "rem-2";
    r2.title = "Submit Q4 sprint notes";
    r2.due_date = today + "T15:00:00Z";
    r2.note = "Attach Wave 2 verification table";
    r2.state = "To-do";
    r2.category_id = "work";
    r2.category_name = "Work";
    r2.priority = "high";

    ReminderItem r3;
    r3.id = "rem-3";
    r3.title = "Renew gym membership";
    r3.due_date = tomorrow + "T12:00:00Z";
    r3.state = "To-do";
    r3.category_id = "health";
    r3.category_name = "Health";
    r3.priority = "medium";

    ReminderItem r4;
    r4.id = "rem-4";
    r4.title = "Water living room plants";
    r4.due_date = plus4;
    r4.is_all_day = true;
    r4.state = "To-do";
    r4.category_id = "personal";
    r4.category_name = "Personal";
    r4.priority = "low";
    r4.repeat = ReminderRepeat{"EveryWeek", 1, 0, ""};

    ReminderItem r5;
    r5.id = "rem-5";
    r5.title = "Backup signing keystore";
    r5.due_date = today + "T09:00:00Z";
    r5.state = "Done";
    r5.category_id = "work";
    r5.category_name = "Work";
    r5.priority = "low";

    if (!insert_seed(r1) || !insert_seed(r2) || !insert_seed(r3) ||
        !insert_seed(r4) || !insert_seed(r5)) {
      return false;
    }
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('reminder.seeded', '1'),"
        "('reminder.items_seeded', '1'),"
        "('reminder.next_id', '5'),"
        "('reminder.last_action', 'ready'),"
        "('reminder.last_detail', 'Reminder One UI initialized'),"
        "('reminder.action_count', '0');");
  });
}

OpResult ReminderModel::Add(ReminderItem input, ReminderItem& created_out) {
  if (input.title.empty()) {
    return {false, "invalid: Title is required"};
  }
  if (input.state.empty()) {
    return {false, "invalid: State is required"};
  }
  if (!input.due_date.empty() && !IsValidIsoDate(input.due_date)) {
    return {false, "invalid: malformed DueDate: " + input.due_date};
  }

  ReminderItem it = std::move(input);
  it.id = NextId();
  if (it.category_id.empty()) it.category_id = "personal";
  if (it.category_name.empty()) it.category_name = "Personal";
  if (it.priority.empty()) it.priority = "medium";

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = R"(
      INSERT INTO reminders
        (id, title, due_date, note, state, is_all_day, category_id,
         category_name, source_app_id, external_id, notification_body,
         extra, priority, recur_freq, recur_interval, recur_count,
         recur_end_date)
      VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17);
    )";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, it.id);
    BindText(stmt, 2, it.title);
    BindText(stmt, 3, it.due_date);
    BindText(stmt, 4, it.note);
    BindText(stmt, 5, it.state);
    sqlite3_bind_int(stmt, 6, it.is_all_day ? 1 : 0);
    BindText(stmt, 7, it.category_id);
    BindText(stmt, 8, it.category_name);
    BindText(stmt, 9, it.source_app_id);
    BindText(stmt, 10, it.external_id);
    BindText(stmt, 11, it.notification_body);
    BindText(stmt, 12, it.extra);
    BindText(stmt, 13, it.priority);
    BindText(stmt, 14, it.repeat ? it.repeat->time_repeat : "");
    sqlite3_bind_int(stmt, 15, it.repeat ? it.repeat->interval : 1);
    sqlite3_bind_int(stmt, 16, it.repeat ? it.repeat->count : 0);
    BindText(stmt, 17, it.repeat ? it.repeat->end_date : "");
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) {
    return {false, "Failed to insert reminder"};
  }
  RecordAction("Add", it.title + " (" + it.id + ")");
  created_out = std::move(it);
  return {true, ""};
}

OpResult ReminderModel::Delete(const std::string& id) {
  if (id.empty()) {
    return {false, "invalid: Id is required"};
  }
  if (!FindById(id).has_value()) {
    return {false, "invalid: Reminder not found: " + id};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(), "DELETE FROM reminders WHERE id = ?1;",
                           -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, id);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) {
    return {false, "Failed to delete reminder"};
  }
  RecordAction("Delete", id);
  return {true, ""};
}

OpResult ReminderModel::Update(const ReminderPatch& patch,
                               ReminderItem& updated_out) {
  if (patch.id.empty()) {
    return {false, "invalid: Id is required"};
  }
  const auto existing = FindById(patch.id);
  if (!existing.has_value()) {
    return {false, "invalid: Reminder not found: " + patch.id};
  }
  ReminderItem it = *existing;
  if (patch.title.has_value()) {
    if (patch.title->empty()) {
      return {false, "invalid: Title cannot be empty"};
    }
    it.title = *patch.title;
  }
  if (patch.due_date.has_value()) {
    if (!patch.due_date->empty() && !IsValidIsoDate(*patch.due_date)) {
      return {false, "invalid: malformed DueDate: " + *patch.due_date};
    }
    it.due_date = *patch.due_date;
  }
  if (patch.note.has_value()) it.note = *patch.note;
  if (patch.state.has_value()) it.state = *patch.state;
  if (patch.is_all_day.has_value()) it.is_all_day = *patch.is_all_day;
  if (patch.category_id.has_value()) it.category_id = *patch.category_id;
  if (patch.category_name.has_value()) it.category_name = *patch.category_name;
  if (patch.source_app_id.has_value()) it.source_app_id = *patch.source_app_id;
  if (patch.external_id.has_value()) it.external_id = *patch.external_id;
  if (patch.notification_body.has_value()) {
    it.notification_body = *patch.notification_body;
  }
  if (patch.extra.has_value()) it.extra = *patch.extra;
  if (patch.priority.has_value()) it.priority = *patch.priority;
  if (patch.repeat.has_value()) it.repeat = *patch.repeat;

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = R"(
      UPDATE reminders SET
        title=?1, due_date=?2, note=?3, state=?4, is_all_day=?5,
        category_id=?6, category_name=?7, source_app_id=?8, external_id=?9,
        notification_body=?10, extra=?11, priority=?12, recur_freq=?13,
        recur_interval=?14, recur_count=?15, recur_end_date=?16,
        updated_at=datetime('now')
      WHERE id=?17;
    )";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, it.title);
    BindText(stmt, 2, it.due_date);
    BindText(stmt, 3, it.note);
    BindText(stmt, 4, it.state);
    sqlite3_bind_int(stmt, 5, it.is_all_day ? 1 : 0);
    BindText(stmt, 6, it.category_id);
    BindText(stmt, 7, it.category_name);
    BindText(stmt, 8, it.source_app_id);
    BindText(stmt, 9, it.external_id);
    BindText(stmt, 10, it.notification_body);
    BindText(stmt, 11, it.extra);
    BindText(stmt, 12, it.priority);
    BindText(stmt, 13, it.repeat ? it.repeat->time_repeat : "");
    sqlite3_bind_int(stmt, 14, it.repeat ? it.repeat->interval : 1);
    sqlite3_bind_int(stmt, 15, it.repeat ? it.repeat->count : 0);
    BindText(stmt, 16, it.repeat ? it.repeat->end_date : "");
    BindText(stmt, 17, it.id);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) {
    return {false, "Failed to update reminder"};
  }
  RecordAction("Update", it.title + " -> " + it.state);
  updated_out = std::move(it);
  return {true, ""};
}

std::optional<ReminderItem> ReminderModel::FindById(
    const std::string& id) const {
  if (id.empty() || !store_.Handle()) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, title, due_date, note, state, is_all_day, category_id,
           category_name, source_app_id, external_id, notification_body,
           extra, priority, recur_freq, recur_interval, recur_count,
           recur_end_date
    FROM reminders WHERE id = ?1;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return std::nullopt;
  }
  BindText(stmt, 1, id);
  std::optional<ReminderItem> res;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    res = RowToItem(stmt);
  }
  sqlite3_finalize(stmt);
  return res;
}

std::vector<ReminderItem> ReminderModel::Search(
    const ReminderQuery& query) const {
  std::vector<ReminderItem> out;
  if (!store_.Handle()) return out;

  const std::string kw = query.keyword ? ToLower(*query.keyword) : "";
  const bool filter_state = query.state.has_value() && !query.state->empty();
  const std::string target_state = filter_state ? ToLower(*query.state) : "";
  const int max_limit = query.limit > 0 ? query.limit : 50;

  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, title, due_date, note, state, is_all_day, category_id,
           category_name, source_app_id, external_id, notification_body,
           extra, priority, recur_freq, recur_interval, recur_count,
           recur_end_date
    FROM reminders ORDER BY due_date ASC, id ASC;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return out;
  }

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ReminderItem it = RowToItem(stmt);
    // Contract: omitting State returns only reminders that are not yet Done.
    if (filter_state) {
      if (ToLower(it.state) != target_state) continue;
    } else {
      if (IsDoneState(it.state)) continue;
    }
    if (query.category_id && !query.category_id->empty() &&
        it.category_id != *query.category_id) {
      continue;
    }
    if (query.source_app_id && !query.source_app_id->empty() &&
        it.source_app_id != *query.source_app_id) {
      continue;
    }
    if (query.external_id && !query.external_id->empty() &&
        it.external_id != *query.external_id) {
      continue;
    }
    if (query.start_date && !query.start_date->empty()) {
      if (it.due_date.empty() ||
          ExtractDatePart(it.due_date) < ExtractDatePart(*query.start_date)) {
        continue;
      }
    }
    if (query.end_date && !query.end_date->empty()) {
      if (it.due_date.empty() ||
          ExtractDatePart(it.due_date) > ExtractDatePart(*query.end_date)) {
        continue;
      }
    }
    if (!kw.empty()) {
      const std::string hay =
          ToLower(it.title + " " + it.note + " " + it.category_name);
      if (hay.find(kw) == std::string::npos) continue;
    }
    out.push_back(std::move(it));
    if (static_cast<int>(out.size()) >= max_limit) break;
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ReminderItem> ReminderModel::ListForFilter(
    const std::string& filter, const std::string& keyword) const {
  std::vector<ReminderItem> out;
  if (!store_.Handle()) return out;
  const std::string today = TodayDateString();
  const std::string kw = ToLower(keyword);

  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, title, due_date, note, state, is_all_day, category_id,
           category_name, source_app_id, external_id, notification_body,
           extra, priority, recur_freq, recur_interval, recur_count,
           recur_end_date
    FROM reminders ORDER BY due_date ASC, id ASC;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ReminderItem it = RowToItem(stmt);
    const bool done = IsDoneState(it.state);
    const std::string d = ExtractDatePart(it.due_date);
    bool match = true;
    if (filter == "today") {
      match = !done && d == today;
    } else if (filter == "scheduled") {
      match = !done && !d.empty();
    } else if (filter == "completed") {
      match = done;
    }
    if (!match) continue;
    if (!kw.empty()) {
      const std::string hay =
          ToLower(it.title + " " + it.note + " " + it.category_name);
      if (hay.find(kw) == std::string::npos) continue;
    }
    out.push_back(std::move(it));
  }
  sqlite3_finalize(stmt);
  return out;
}

ReminderCounts ReminderModel::Counts() const {
  ReminderCounts c;
  const std::string today = TodayDateString();
  for (const auto& it : ListForFilter("all")) {
    ++c.all;
    if (IsDoneState(it.state)) {
      ++c.completed;
    } else {
      if (!it.due_date.empty()) ++c.scheduled;
      if (ExtractDatePart(it.due_date) == today) ++c.today;
    }
  }
  return c;
}

bool ReminderModel::RecordAction(const std::string& action_name,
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
    if (rc != SQLITE_DONE) return false;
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
    return upsert("reminder.last_action", action_name) &&
           upsert("reminder.last_detail", detail) &&
           upsert("reminder.action_count", std::to_string(next_count));
  });
}

std::string ReminderModel::LastAction() const {
  return store_.GetValue("reminder.last_action").value_or("ready");
}

std::string ReminderModel::LastDetail() const {
  return store_.GetValue("reminder.last_detail").value_or("Reminder ready");
}

int ReminderModel::ActionCount() const {
  const auto val = store_.GetValue("reminder.action_count");
  return (val && !val->empty()) ? std::atoi(val->c_str()) : 0;
}

int ReminderModel::ItemCount() const { return Counts().all; }

std::vector<ActionLogEntry> ReminderModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          store_.Handle(),
          "SELECT action_name, detail, updated_at FROM action_log "
          "ORDER BY id DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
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

}  // namespace reminder_domain
