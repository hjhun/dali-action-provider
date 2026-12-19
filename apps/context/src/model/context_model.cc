#include "model/context_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace context_domain {
namespace {

std::string ColText(sqlite3_stmt* stmt, int col) {
  const auto* s = sqlite3_column_text(stmt, col);
  return s ? reinterpret_cast<const char*>(s) : "";
}

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

ContextCatalogEntry RowToCatalog(sqlite3_stmt* stmt) {
  ContextCatalogEntry e;
  e.plugin = ColText(stmt, 0);
  e.data_key = ColText(stmt, 1);
  e.type = ColText(stmt, 2);
  e.scope = ColText(stmt, 3);
  e.share_mode = ColText(stmt, 4);
  e.description = ColText(stmt, 5);
  e.sensitive = sqlite3_column_int(stmt, 6) != 0;
  e.pii_level = sqlite3_column_int(stmt, 7);
  return e;
}

ContextRecord RowToRecord(sqlite3_stmt* stmt) {
  ContextRecord r;
  r.plugin = ColText(stmt, 0);
  r.data_key = ColText(stmt, 1);
  r.timestamp = ColText(stmt, 2);
  r.data_value = ColText(stmt, 3);
  r.puid = ColText(stmt, 4);
  r.pii_level = sqlite3_column_int(stmt, 5);
  return r;
}

bool MatchesKey(const std::string& row_key, const std::string& req_key) {
  if (Lower(row_key) == Lower(req_key)) return true;
  // Support matching either "Setting/guid" or just "guid".
  const auto slash = row_key.find('/');
  if (slash != std::string::npos &&
      Lower(row_key.substr(slash + 1)) == Lower(req_key)) {
    return true;
  }
  return false;
}

}  // namespace

ContextModel::ContextModel(action_common::StateStore& store) : store_(store) {}

bool ContextModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS context_catalog ("
      "  data_key TEXT PRIMARY KEY,"
      "  plugin TEXT NOT NULL,"
      "  type TEXT NOT NULL,"
      "  scope TEXT NOT NULL,"
      "  share_mode TEXT NOT NULL,"
      "  description TEXT NOT NULL,"
      "  sensitive INTEGER NOT NULL DEFAULT 0,"
      "  pii_level INTEGER NOT NULL DEFAULT 0"
      ");"
      "CREATE TABLE IF NOT EXISTS context_records ("
      "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "  plugin TEXT NOT NULL,"
      "  data_key TEXT NOT NULL,"
      "  timestamp TEXT NOT NULL,"
      "  data_value TEXT NOT NULL,"
      "  puid TEXT NOT NULL,"
      "  pii_level INTEGER NOT NULL DEFAULT 0"
      ");");
}

bool ContextModel::InsertCatalog(const ContextCatalogEntry& e) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT OR REPLACE INTO context_catalog "
      "(data_key, plugin, type, scope, share_mode, description, sensitive, "
      "pii_level) "
      "VALUES (?, ?, ?, ?, ?, ?, ?, ?);";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, e.data_key.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, e.plugin.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, e.type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, e.scope.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, e.share_mode.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, e.description.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 7, e.sensitive ? 1 : 0);
  sqlite3_bind_int(stmt, 8, e.pii_level);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool ContextModel::InsertRecord(const ContextRecord& r) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT INTO context_records (plugin, data_key, timestamp, data_value, "
      "puid, pii_level) "
      "VALUES (?, ?, ?, ?, ?, ?);";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, r.plugin.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, r.data_key.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, r.timestamp.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, r.data_value.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, r.puid.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 6, r.pii_level);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool ContextModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("context.seeded").has_value()) return true;

    const std::vector<ContextCatalogEntry> catalog = {
        {"Setting", "Setting/guid", "string", "device", "local",
         "Samsung Account GUID on device", true, 3},
        {"Setting", "Setting/locale", "string", "device", "shared",
         "Active device display locale", false, 0},
        {"Multiprofile", "Multiprofile/ActiveProfile", "string", "profile",
         "shared", "Currently active viewer profile ID", true, 2},
        {"Media", "Media/WatchingHistory", "history", "profile", "local",
         "Recent TV & VOD watching history", false, 1},
        {"Environment", "Environment/RoomTemp", "number", "device", "shared",
         "Living room ambient temperature (C)", false, 0},
        {"Weather", "Weather/Current", "object", "location", "shared",
         "Current local weather condition snapshot", false, 0},
    };
    for (const auto& c : catalog) {
      if (!InsertCatalog(c)) return false;
    }

    const std::vector<ContextRecord> records = {
        {"Setting", "Setting/guid", "2026-12-19 08:00:00", "sa-guid-9940-dali",
         "default", 3},
        {"Setting", "Setting/locale", "2026-12-19 08:00:00", "ko-KR", "default",
         0},
        {"Multiprofile", "Multiprofile/ActiveProfile", "2026-12-19 19:30:00",
         "puid-minho", "puid-minho", 2},
        {"Media", "Media/WatchingHistory", "2026-12-18 21:00:00",
         "{\"title\":\"Seoul Odyssey\",\"durationMin\":48}", "puid-minho", 1},
        {"Media", "Media/WatchingHistory", "2026-12-19 12:15:00",
         "{\"title\":\"Morning News Live\",\"durationMin\":30}", "puid-minho",
         1},
        {"Media", "Media/WatchingHistory", "2026-12-19 20:45:00",
         "{\"title\":\"Vision AI Keynote\",\"durationMin\":62}", "puid-minho",
         1},
        {"Environment", "Environment/RoomTemp", "2026-12-19 22:00:00", "22.5",
         "default", 0},
        {"Weather", "Weather/Current", "2026-12-19 22:00:00",
         "{\"tempC\":3,\"condition\":\"Clear\",\"humidity\":42}", "default", 0},
    };
    for (const auto& r : records) {
      if (!InsertRecord(r)) return false;
    }

    if (!store_.SetValue("context.seeded", "1")) return false;
    if (!store_.SetValue("context.last_action", "Ready")) return false;
    if (!store_.SetValue("context.action_count", "0")) return false;
    return true;
  });
}

std::vector<ContextCatalogEntry> ContextModel::GetCatalog(
    const std::vector<std::string>& plugins_filter) const {
  std::vector<ContextCatalogEntry> all;
  sqlite3* db = store_.Handle();
  if (!db) return all;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT plugin, data_key, type, scope, share_mode, description, "
      "sensitive, pii_level "
      "FROM context_catalog ORDER BY plugin, data_key;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return all;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    auto entry = RowToCatalog(stmt);
    if (!plugins_filter.empty()) {
      bool match = false;
      for (const auto& pf : plugins_filter) {
        if (Lower(pf) == Lower(entry.plugin)) {
          match = true;
          break;
        }
      }
      if (!match) continue;
    }
    all.push_back(std::move(entry));
  }
  sqlite3_finalize(stmt);
  return all;
}

std::vector<ContextRecord> ContextModel::GetData(
    const std::vector<std::string>& keys, const std::vector<std::string>& puids,
    std::optional<int> count, const std::string& start_time,
    const std::string& end_time, bool sensitive_only) const {
  std::vector<ContextRecord> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT plugin, data_key, timestamp, data_value, puid, pii_level "
      "FROM context_records ORDER BY timestamp DESC, id DESC;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    auto r = RowToRecord(stmt);
    if (sensitive_only && r.pii_level < 2) continue;
    if (!sensitive_only && r.pii_level >= 2 && keys.empty()) continue;
    if (!keys.empty()) {
      bool km = false;
      for (const auto& k : keys) {
        if (MatchesKey(r.data_key, k)) {
          km = true;
          break;
        }
      }
      if (!km) continue;
    }
    if (!puids.empty()) {
      bool pm = false;
      for (const auto& p : puids) {
        if (p == r.puid) {
          pm = true;
          break;
        }
      }
      if (!pm) continue;
    }
    if (!start_time.empty() && r.timestamp < start_time) continue;
    if (!end_time.empty() && end_time != "now" && r.timestamp > end_time)
      continue;
    out.push_back(std::move(r));
    if (count.has_value() && *count > 0 &&
        static_cast<int>(out.size()) >= *count) {
      break;
    }
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ContextRecord> ContextModel::GetPluginContext(
    const std::string& plugin, const std::string& key, const std::string& puid,
    std::optional<int> count, const std::string& start_time,
    const std::string& end_time) const {
  std::vector<ContextRecord> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT plugin, data_key, timestamp, data_value, puid, pii_level "
      "FROM context_records ORDER BY timestamp DESC, id DESC;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    auto r = RowToRecord(stmt);
    if (!plugin.empty() && Lower(r.plugin) != Lower(plugin)) continue;
    if (!key.empty() && !MatchesKey(r.data_key, key)) continue;
    if (!puid.empty() && r.puid != puid) continue;
    if (!start_time.empty() && r.timestamp < start_time) continue;
    if (!end_time.empty() && end_time != "now" && r.timestamp > end_time)
      continue;
    out.push_back(std::move(r));
    if (count.has_value() && *count > 0 &&
        static_cast<int>(out.size()) >= *count) {
      break;
    }
  }
  sqlite3_finalize(stmt);
  return out;
}

WeatherForecast ContextModel::GetWeatherForecast(
    const std::string& latitude, const std::string& longitude) const {
  const std::string lat = latitude.empty() ? "37.5665" : latitude;
  const std::string lon = longitude.empty() ? "126.9780" : longitude;
  std::ostringstream oss;
  oss << "{\"location\":\"Seoul\",\"lat\":" << lat << ",\"lon\":" << lon
      << ",\"current\":{\"tempC\":3,\"condition\":\"Clear\",\"humidity\":42}"
      << ",\"daily\":["
      << "{\"day\":\"Today\",\"highC\":6,\"lowC\":-2,\"condition\":\"Clear\"},"
      << "{\"day\":\"Tomorrow\",\"highC\":8,\"lowC\":0,\"condition\":\"Partly "
         "Cloudy\"},"
      << "{\"day\":\"Day3\",\"highC\":5,\"lowC\":-1,\"condition\":\"Sunny\"}"
      << "]}";
  return {oss.str(), "Samsung Weather Service",
          "https://cdn.samsung.local/icons/weather.png",
          "https://weather.samsung.local/seoul"};
}

bool ContextModel::RecordAction(const std::string& action,
                                const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("context.last_action", entry)) return false;
        return store_.SetValue("context.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string ContextModel::LastAction() const {
  return store_.GetValue("context.last_action").value_or("Ready");
}

int ContextModel::ActionCount() const {
  const auto val = store_.GetValue("context.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace context_domain
