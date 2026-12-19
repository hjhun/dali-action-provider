#include "model/system_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <ctime>

namespace system_domain {
namespace {

std::string NowIso() {
  std::time_t now = std::time(nullptr);
  char buf[32] = {};
  std::tm tm_buf{};
  gmtime_r(&now, &tm_buf);
  std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
  return buf;
}

VolumeOutput RowToOutput(sqlite3_stmt* stmt) {
  VolumeOutput out;
  if (const auto* s = sqlite3_column_text(stmt, 0))
    out.id = reinterpret_cast<const char*>(s);
  if (const auto* s = sqlite3_column_text(stmt, 1))
    out.name = reinterpret_cast<const char*>(s);
  if (const auto* s = sqlite3_column_text(stmt, 2))
    out.kind = reinterpret_cast<const char*>(s);
  out.level = sqlite3_column_int(stmt, 3);
  out.muted = sqlite3_column_int(stmt, 4) != 0;
  out.active = sqlite3_column_int(stmt, 5) != 0;
  return out;
}

}  // namespace

SystemModel::SystemModel(action_common::StateStore& store) : store_(store) {}

bool SystemModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS volume_outputs ("
      "  id TEXT PRIMARY KEY,"
      "  name TEXT NOT NULL,"
      "  kind TEXT NOT NULL,"
      "  level INTEGER NOT NULL,"
      "  muted INTEGER NOT NULL DEFAULT 0,"
      "  active INTEGER NOT NULL DEFAULT 1,"
      "  updated_at TEXT NOT NULL"
      ");");
}

bool SystemModel::UpsertOutput(const VolumeOutput& out) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT INTO volume_outputs (id, name, kind, level, muted, active, "
      "updated_at) "
      "VALUES (?, ?, ?, ?, ?, ?, ?) "
      "ON CONFLICT(id) DO UPDATE SET "
      "  name = excluded.name, kind = excluded.kind, level = excluded.level, "
      "  muted = excluded.muted, active = excluded.active, updated_at = "
      "excluded.updated_at;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  const std::string ts = NowIso();
  sqlite3_bind_text(stmt, 1, out.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, out.name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, out.kind.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 4, out.level);
  sqlite3_bind_int(stmt, 5, out.muted ? 1 : 0);
  sqlite3_bind_int(stmt, 6, out.active ? 1 : 0);
  sqlite3_bind_text(stmt, 7, ts.c_str(), -1, SQLITE_TRANSIENT);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool SystemModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("system.seeded").has_value()) {
      return true;
    }
    const std::vector<VolumeOutput> defaults = {
        {"master", "Master TV", "master", 32, false, true},
        {"bt", "BT Speaker · Q990D", "bt", 45, false, true},
        {"wifi", "WiFi Speaker · Rear", "wifi", 38, false, true},
        {"receiver", "AV Receiver · eARC", "receiver", 50, false, true},
        {"usb", "USB Headset · Buds", "usb", 28, false, true},
    };
    for (const auto& d : defaults) {
      if (!UpsertOutput(d)) return false;
    }
    if (!store_.SetValue("system.seeded", "1")) return false;
    if (!store_.SetValue("system.last_action", "Ready")) return false;
    if (!store_.SetValue("system.action_count", "0")) return false;
    return true;
  });
}

std::optional<VolumeOutput> SystemModel::GetOutput(
    const std::string& id) const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id, name, kind, level, muted, active FROM volume_outputs WHERE "
      "id = ?;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return std::nullopt;
  sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  std::optional<VolumeOutput> result;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    result = RowToOutput(stmt);
  }
  sqlite3_finalize(stmt);
  return result;
}

std::vector<VolumeOutput> SystemModel::ListOutputs() const {
  std::vector<VolumeOutput> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id, name, kind, level, muted, active FROM volume_outputs "
      "ORDER BY CASE id "
      "  WHEN 'master' THEN 0 WHEN 'bt' THEN 1 WHEN 'wifi' THEN 2 "
      "  WHEN 'receiver' THEN 3 WHEN 'usb' THEN 4 ELSE 5 END, id;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    items.push_back(RowToOutput(stmt));
  }
  sqlite3_finalize(stmt);
  return items;
}

VolumeOpResult SystemModel::SetVolume(const std::string& id, int level) {
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  if (!cur->active) {
    return {false, "unavailable: output '" + id + "' is not active", cur};
  }
  std::string reason;
  int clamped = std::clamp(level, 0, 100);
  if (clamped != level) {
    reason = "clamped: volume clamped to " + std::to_string(clamped);
  } else if (cur->level == clamped && !cur->muted) {
    reason = "noop: already at " + std::to_string(clamped);
  }
  cur->level = clamped;
  if (clamped > 0) cur->muted = false;
  const bool ok = store_.RunInTransaction(
      [this, &cur](action_common::StateStore&) { return UpsertOutput(*cur); });
  if (!ok) {
    return {false, "unavailable: failed to persist volume", std::nullopt};
  }
  return {true, reason, cur};
}

VolumeOpResult SystemModel::RaiseVolume(const std::string& id, int step) {
  if (step <= 0) {
    return {false, "invalid: step must be a positive integer", GetOutput(id)};
  }
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  if (!cur->active) {
    return {false, "unavailable: output '" + id + "' is not active", cur};
  }
  const int target = cur->level + step;
  return SetVolume(id, target);
}

VolumeOpResult SystemModel::LowerVolume(const std::string& id, int step) {
  if (step <= 0) {
    return {false, "invalid: step must be a positive integer", GetOutput(id)};
  }
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  if (!cur->active) {
    return {false, "unavailable: output '" + id + "' is not active", cur};
  }
  const int target = cur->level - step;
  return SetVolume(id, target);
}

VolumeOpResult SystemModel::Mute(const std::string& id) {
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  if (!cur->active) {
    return {false, "unavailable: output '" + id + "' is not active", cur};
  }
  const std::string reason = cur->muted ? "noop: already muted" : "";
  cur->muted = true;
  const bool ok = store_.RunInTransaction(
      [this, &cur](action_common::StateStore&) { return UpsertOutput(*cur); });
  if (!ok) {
    return {false, "unavailable: failed to persist mute state", std::nullopt};
  }
  return {true, reason, cur};
}

VolumeOpResult SystemModel::Unmute(const std::string& id) {
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  if (!cur->active) {
    return {false, "unavailable: output '" + id + "' is not active", cur};
  }
  const std::string reason = !cur->muted ? "noop: already unmuted" : "";
  cur->muted = false;
  const bool ok = store_.RunInTransaction(
      [this, &cur](action_common::StateStore&) { return UpsertOutput(*cur); });
  if (!ok) {
    return {false, "unavailable: failed to persist unmute state", std::nullopt};
  }
  return {true, reason, cur};
}

VolumeOpResult SystemModel::SetActive(const std::string& id, bool active) {
  auto cur = GetOutput(id);
  if (!cur.has_value()) {
    return {false, "unavailable: output '" + id + "' not found", std::nullopt};
  }
  cur->active = active;
  const bool ok = store_.RunInTransaction(
      [this, &cur](action_common::StateStore&) { return UpsertOutput(*cur); });
  if (!ok) {
    return {false, "unavailable: failed to persist active state", std::nullopt};
  }
  return {true, "", cur};
}

bool SystemModel::RecordAction(const std::string& action,
                               const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("system.last_action", entry)) return false;
        const int next = ActionCount() + 1;
        return store_.SetValue("system.action_count", std::to_string(next));
      });
}

std::string SystemModel::LastAction() const {
  return store_.GetValue("system.last_action").value_or("Ready");
}

int SystemModel::ActionCount() const {
  const auto val = store_.GetValue("system.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace system_domain
