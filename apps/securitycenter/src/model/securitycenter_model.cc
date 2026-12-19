#include "model/securitycenter_model.h"

#include <sqlite3.h>

namespace securitycenter_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) {
    return {};
  }
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

}  // namespace

SecuritycenterModel::SecuritycenterModel(action_common::StateStore& store) : store_(store) {}

bool SecuritycenterModel::EnsureSeeded() {
  if (!store_.IsOpen()) {
    return false;
  }
  if (!store_.Exec(kSchemaSql)) {
    return false;
  }
  if (store_.GetValue("securitycenter.seeded") == "1") {
    return true;
  }
  return store_.RunInTransaction([](action_common::StateStore& s) {
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('securitycenter.seeded', '1'),"
        "('securitycenter.last_action', 'ready'),"
        "('securitycenter.last_detail', 'SecurityCenter One UI initialized'),"
        "('securitycenter.action_count', '0');");
  });
}

bool SecuritycenterModel::RecordAction(const std::string& action_name,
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
    sqlite3_bind_text(stmt, 1, action_name.c_str(),
                      static_cast<int>(action_name.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, detail.c_str(),
                      static_cast<int>(detail.size()), SQLITE_TRANSIENT);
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
      sqlite3_bind_text(kv, 2, v.c_str(), static_cast<int>(v.size()),
                        SQLITE_TRANSIENT);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    };
    return upsert("securitycenter.last_action", action_name) &&
           upsert("securitycenter.last_detail", detail) &&
           upsert("securitycenter.action_count", std::to_string(next_count));
  });
}

std::string SecuritycenterModel::LastAction() const {
  return store_.GetValue("securitycenter.last_action").value_or("ready");
}

std::string SecuritycenterModel::LastDetail() const {
  return store_.GetValue("securitycenter.last_detail").value_or("SecurityCenter ready");
}

int SecuritycenterModel::ActionCount() const {
  const auto val = store_.GetValue("securitycenter.action_count");
  if (!val.has_value() || val->empty()) {
    return 0;
  }
  return std::atoi(val->c_str());
}

std::vector<ActionLogEntry> SecuritycenterModel::RecentActions(int limit) const {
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

}  // namespace securitycenter_domain
