#include "model/iot_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <set>

namespace iot_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS iot_locations (
  id        TEXT PRIMARY KEY,
  name      TEXT NOT NULL,
  latitude  REAL NOT NULL,
  longitude REAL NOT NULL,
  radius    REAL NOT NULL,
  is_self   INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS iot_rooms (
  id            TEXT PRIMARY KEY,
  name          TEXT NOT NULL,
  location_id   TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS iot_devices (
  id             TEXT PRIMARY KEY,
  name           TEXT NOT NULL,
  location_id    TEXT NOT NULL,
  room_id        TEXT NOT NULL,
  category       TEXT NOT NULL,
  health         INTEGER NOT NULL DEFAULT 1,
  favorite       INTEGER NOT NULL DEFAULT 0,
  switch_on      INTEGER NOT NULL DEFAULT 1,
  status_summary TEXT NOT NULL DEFAULT '',
  is_self_home   INTEGER NOT NULL DEFAULT 1
);
CREATE TABLE IF NOT EXISTS iot_capabilities (
  device_id   TEXT NOT NULL,
  component   TEXT NOT NULL,
  capability  TEXT NOT NULL,
  attribute   TEXT NOT NULL,
  value       TEXT NOT NULL,
  unit        TEXT NOT NULL DEFAULT '',
  timestamp   TEXT NOT NULL DEFAULT (datetime('now')),
  PRIMARY KEY (device_id, component, capability, attribute)
);
CREATE TABLE IF NOT EXISTS iot_scenes (
  id          TEXT PRIMARY KEY,
  name        TEXT NOT NULL,
  location_id TEXT NOT NULL,
  summary     TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS iot_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

bool UpsertKv(action_common::StateStore& s, const char* key,
              const std::string& val) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool InsertLog(action_common::StateStore& s, const std::string& action_name,
               const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO iot_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "iot.last_action", action_name) &&
         UpsertKv(s, "iot.last_detail", detail);
}

std::string ExtractJsonValue(const std::string& json) {
  // Extracts first simple scalar value from JSON array/object arguments like
  // "[22]" or "[\"cool\"]"
  if (json.empty()) return "";
  std::string out;
  for (char c : json) {
    if (c == '[' || c == ']' || c == '"' || c == ' ' || c == '\t') continue;
    if (c == ',') break;
    out.push_back(c);
  }
  return out;
}

}  // namespace

IotModel::IotModel(action_common::StateStore& store) : store_(store) {}

bool IotModel::UpsertCapability(action_common::StateStore& s,
                                const std::string& device_id,
                                const std::string& component,
                                const std::string& capability,
                                const std::string& attribute,
                                const std::string& value,
                                const std::string& unit) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO iot_capabilities(device_id, component, "
          "capability, attribute, value, unit, timestamp) "
          "VALUES (?1, ?2, ?3, ?4, ?5, ?6, datetime('now'));",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, device_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, component.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, capability.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, attribute.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, value.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, unit.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

void IotModel::RefreshDeviceSummary(action_common::StateStore& s,
                                    const std::string& device_id) {
  std::string summary;
  bool sw_on = true;
  sqlite3_stmt* q = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "SELECT capability, attribute, value, unit FROM iot_capabilities "
          "WHERE device_id=?1 ORDER BY capability, attribute;",
          -1, &q, nullptr) == SQLITE_OK) {
    sqlite3_bind_text(q, 1, device_id.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(q) == SQLITE_ROW) {
      const std::string cap = ReadColText(q, 0);
      const std::string val = ReadColText(q, 2);
      const std::string unit = ReadColText(q, 3);
      if (cap == "switch") {
        sw_on = (val == "on");
      } else {
        if (!summary.empty()) summary += " · ";
        summary += val + (unit.empty() ? "" : (" " + unit));
      }
    }
    sqlite3_finalize(q);
  }
  if (summary.empty()) summary = sw_on ? "ON" : "OFF";
  sqlite3_stmt* u = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "UPDATE iot_devices SET switch_on=?1, status_summary=?2 WHERE id=?3;",
          -1, &u, nullptr) == SQLITE_OK) {
    sqlite3_bind_int(u, 1, sw_on ? 1 : 0);
    sqlite3_bind_text(u, 2, summary.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(u, 3, device_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(u);
    sqlite3_finalize(u);
  }
}

bool IotModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("iot.v4_seeded") == "1") return true;

  return store_.RunInTransaction([this](action_common::StateStore& s) {
    const bool kv_ok = UpsertKv(s, "iot.v4_seeded", "1") &&
                       UpsertKv(s, "iot.screen", "devices") &&
                       UpsertKv(s, "iot.room_filter", "all") &&
                       UpsertKv(s, "iot.active_camera", "") &&
                       UpsertKv(s, "iot.last_scene", "None");
    if (!kv_ok) return false;

    const bool locs_ok = s.Exec(
        "INSERT OR IGNORE INTO iot_locations(id, name, latitude, longitude, "
        "radius, is_self) VALUES "
        "('loc-home', 'My Home', 37.5665, 126.9780, 150.0, 1),"
        "('loc-office', 'Studio Office', 37.2636, 127.0286, 120.0, 0);");
    if (!locs_ok) return false;

    const bool rooms_ok = s.Exec(
        "INSERT OR IGNORE INTO iot_rooms(id, name, location_id) VALUES "
        "('room-living', 'Living Room', 'loc-home'),"
        "('room-kitchen', 'Kitchen', 'loc-home'),"
        "('room-bed', 'Bedroom', 'loc-home'),"
        "('room-desk', 'Workstation', 'loc-office');");
    if (!rooms_ok) return false;

    const bool devs_ok = s.Exec(
        "INSERT OR IGNORE INTO iot_devices(id, name, location_id, room_id, "
        "category, health, favorite, switch_on, status_summary, is_self_home) "
        "VALUES "
        "('dev-ac', 'Air Conditioner', 'loc-home', 'room-living', "
        "'AirConditioner', 1, 1, 1, '22 C · cool', 1),"
        "('dev-tv', 'Samsung QLED TV', 'loc-home', 'room-living', "
        "'Television', "
        "1, 1, 1, 'Vol 24 · HDMI 1', 1),"
        "('dev-light', 'Smart Light', 'loc-home', 'room-living', 'Light', 1, "
        "1, 1, '80 % · warm', 1),"
        "('dev-vac', 'Robot Vacuum', 'loc-home', 'room-bed', 'RobotCleaner', "
        "1, "
        "0, 0, 'docked · 92 %', 1),"
        "('dev-fridge', 'Refrigerator', 'loc-home', 'room-kitchen', "
        "'Refrigerator', 1, 1, 1, '3 C · freezer -18 C', 1),"
        "('dev-cam', 'Front Door Camera', 'loc-home', 'room-living', 'Camera', "
        "1, 1, 1, 'armed · clear', 1),"
        "('dev-off-light', 'Desk Lamp', 'loc-office', 'room-desk', 'Light', 1, "
        "0, 0, '50 %', 0);");
    if (!devs_ok) return false;

    const bool caps_ok =
        UpsertCapability(s, "dev-ac", "main", "switch", "switch", "on", "") &&
        UpsertCapability(s, "dev-ac", "main", "thermostatCoolingSetpoint",
                         "coolingSetpoint", "22", "C") &&
        UpsertCapability(s, "dev-ac", "main", "airConditionerMode",
                         "airConditionerMode", "cool", "") &&
        UpsertCapability(s, "dev-tv", "main", "switch", "switch", "on", "") &&
        UpsertCapability(s, "dev-tv", "main", "audioVolume", "volume", "24",
                         "%") &&
        UpsertCapability(s, "dev-light", "main", "switch", "switch", "on",
                         "") &&
        UpsertCapability(s, "dev-light", "main", "switchLevel", "level", "80",
                         "%") &&
        UpsertCapability(s, "dev-vac", "main", "switch", "switch", "off", "") &&
        UpsertCapability(s, "dev-vac", "main", "robotCleanerCleaningMode",
                         "cleaningMode", "docked", "") &&
        UpsertCapability(s, "dev-vac", "main", "battery", "battery", "92",
                         "%") &&
        UpsertCapability(s, "dev-fridge", "main", "switch", "switch", "on",
                         "") &&
        UpsertCapability(s, "dev-fridge", "main", "temperatureMeasurement",
                         "temperature", "3", "C") &&
        UpsertCapability(s, "dev-cam", "main", "switch", "switch", "on", "") &&
        UpsertCapability(s, "dev-cam", "main", "motionSensor", "motion",
                         "inactive", "") &&
        UpsertCapability(s, "dev-off-light", "main", "switch", "switch", "off",
                         "");
    if (!caps_ok) return false;

    const bool scenes_ok = s.Exec(
        "INSERT OR IGNORE INTO iot_scenes(id, name, location_id, summary) "
        "VALUES "
        "('sc-morning', 'Good Morning', 'loc-home', 'Lights 100%, AC 23C'),"
        "('sc-movie', 'Movie Night', 'loc-home', 'Lights 25%, TV ON, AC 22C'),"
        "('sc-away', 'Away Mode', 'loc-home', 'Lights OFF, Vacuum auto'),"
        "('sc-night', 'Good Night', 'loc-home', 'Lights OFF, TV OFF, AC "
        "24C');");
    if (!scenes_ok) return false;
    return InsertLog(s, "Seed", "SmartThings seeded (2 homes, 7 devices)");
  });
}

std::vector<LocationInfo> IotModel::GetLocations() const {
  std::vector<LocationInfo> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, name, latitude, longitude, radius, is_self "
          "FROM iot_locations ORDER BY is_self DESC, name;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back(
        {ReadColText(stmt, 0), ReadColText(stmt, 1),
         sqlite3_column_double(stmt, 2), sqlite3_column_double(stmt, 3),
         sqlite3_column_double(stmt, 4), sqlite3_column_int(stmt, 5) != 0});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<LocationInfo> IotModel::GetSelfLocation() const {
  for (const auto& l : GetLocations()) {
    if (l.is_self) return l;
  }
  return std::nullopt;
}

std::vector<RoomInfo> IotModel::GetRooms(
    const std::string& location_id, const std::string& location_name) const {
  std::vector<RoomInfo> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT r.id, r.name, r.location_id, l.name "
          "FROM iot_rooms r JOIN iot_locations l ON r.location_id = l.id "
          "ORDER BY l.is_self DESC, r.name;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  const std::string want_name = ToLower(location_name);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    RoomInfo r{ReadColText(stmt, 0), ReadColText(stmt, 1), ReadColText(stmt, 2),
               ReadColText(stmt, 3)};
    if (!location_id.empty()) {
      if (r.location_id != location_id) continue;
    } else if (!want_name.empty()) {
      if (ToLower(r.location_name) != want_name) continue;
    }
    out.push_back(std::move(r));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<DeviceInfo> IotModel::GetDevices(const std::string& location_id,
                                             const std::string& location_name,
                                             const std::string& room_id,
                                             const std::string& room_name,
                                             std::optional<bool> health,
                                             const std::string& category,
                                             const std::string& keyword) const {
  std::vector<DeviceInfo> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT d.id, d.name, d.location_id, l.name, d.room_id, r.name, "
          "d.category, d.health, d.favorite, d.switch_on, d.status_summary, "
          "d.is_self_home "
          "FROM iot_devices d "
          "JOIN iot_locations l ON d.location_id = l.id "
          "JOIN iot_rooms r ON d.room_id = r.id "
          "ORDER BY d.favorite DESC, d.name;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  const std::string loc_l = ToLower(location_name);
  const std::string room_l = ToLower(room_name);
  const std::string cat_l = ToLower(category);
  const std::string kw_l = ToLower(keyword);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    DeviceInfo d{ReadColText(stmt, 0),
                 ReadColText(stmt, 1),
                 ReadColText(stmt, 2),
                 ReadColText(stmt, 3),
                 ReadColText(stmt, 4),
                 ReadColText(stmt, 5),
                 ReadColText(stmt, 6),
                 sqlite3_column_int(stmt, 7) != 0,
                 sqlite3_column_int(stmt, 8) != 0,
                 sqlite3_column_int(stmt, 9) != 0,
                 ReadColText(stmt, 10),
                 sqlite3_column_int(stmt, 11) != 0};
    if (!location_id.empty()) {
      if (d.location_id != location_id) continue;
    } else if (!loc_l.empty() && ToLower(d.location_name) != loc_l) {
      continue;
    }
    if (!room_id.empty()) {
      if (d.room_id != room_id) continue;
    } else if (!room_l.empty() && ToLower(d.room_name) != room_l) {
      continue;
    }
    if (health.has_value() && d.health != *health) continue;
    if (!cat_l.empty() && ToLower(d.category) != cat_l) continue;
    if (!kw_l.empty() && ToLower(d.name).find(kw_l) == std::string::npos &&
        ToLower(d.category).find(kw_l) == std::string::npos) {
      continue;
    }
    out.push_back(std::move(d));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<DeviceInfo> IotModel::GetSelfDevices() const {
  std::vector<DeviceInfo> out;
  for (const auto& d : GetDevices()) {
    if (d.is_self_home) out.push_back(d);
  }
  return out;
}

std::vector<SceneInfo> IotModel::GetScenes(
    const std::string& location_id, const std::string& location_name) const {
  std::vector<SceneInfo> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT sc.id, sc.name, sc.location_id, l.name, sc.summary "
          "FROM iot_scenes sc JOIN iot_locations l ON sc.location_id = l.id "
          "ORDER BY sc.name;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  const std::string loc_l = ToLower(location_name);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    SceneInfo sc{ReadColText(stmt, 0), ReadColText(stmt, 1),
                 ReadColText(stmt, 2), ReadColText(stmt, 3),
                 ReadColText(stmt, 4)};
    if (!location_id.empty()) {
      if (sc.location_id != location_id) continue;
    } else if (!loc_l.empty() && ToLower(sc.location_name) != loc_l) {
      continue;
    }
    out.push_back(std::move(sc));
  }
  sqlite3_finalize(stmt);
  return out;
}

bool IotModel::HasDevice(const std::string& device_id) const {
  for (const auto& d : GetDevices()) {
    if (d.id == device_id) return true;
  }
  return false;
}

std::vector<CapabilityStatus> IotModel::GetCapabilityStatuses(
    const std::string& device_id, const std::vector<std::string>& capabilities,
    const std::string& component) const {
  std::vector<CapabilityStatus> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  std::set<std::string> filter(capabilities.begin(), capabilities.end());
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT component, capability, attribute, value, unit, timestamp "
          "FROM iot_capabilities WHERE device_id=?1 "
          "ORDER BY component, capability;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_text(stmt, 1, device_id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    CapabilityStatus cs{ReadColText(stmt, 0), ReadColText(stmt, 1),
                        ReadColText(stmt, 2), ReadColText(stmt, 3),
                        ReadColText(stmt, 4), ReadColText(stmt, 5)};
    if (!component.empty() && cs.component != component) continue;
    if (!filter.empty() && filter.count(cs.capability) == 0) continue;
    out.push_back(std::move(cs));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<SupportedCommand> IotModel::GetSupportedCommands(
    const std::string& device_id) const {
  if (!HasDevice(device_id)) return {};
  std::vector<SupportedCommand> out = {
      {"main", "switch", "on", "[]"},
      {"main", "switch", "off", "[]"},
  };
  if (device_id == "dev-ac") {
    out.push_back({"main", "thermostatCoolingSetpoint", "setCoolingSetpoint",
                   "{\"type\":\"array\",\"items\":{\"type\":\"integer\"}}"});
    out.push_back({"main", "airConditionerMode", "setAirConditionerMode",
                   "{\"type\":\"array\",\"items\":{\"type\":\"string\"}}"});
  } else if (device_id == "dev-light" || device_id == "dev-off-light") {
    out.push_back({"main", "switchLevel", "setLevel",
                   "{\"type\":\"array\",\"items\":{\"type\":\"integer\"}}"});
  } else if (device_id == "dev-tv") {
    out.push_back({"main", "audioVolume", "setVolume",
                   "{\"type\":\"array\",\"items\":{\"type\":\"integer\"}}"});
  } else if (device_id == "dev-vac") {
    out.push_back({"main", "robotCleanerCleaningMode", "setCleaningMode",
                   "{\"type\":\"array\",\"items\":{\"type\":\"string\"}}"});
  }
  return out;
}

ActionStatus IotModel::ControlDevice(const std::string& device_id,
                                     const std::string& component,
                                     const std::string& capability,
                                     const std::string& command_name,
                                     const std::string& arguments_json) {
  if (!HasDevice(device_id)) {
    return {false, "not-found: device '" + device_id + "' not found"};
  }
  const std::string comp = component.empty() ? "main" : component;
  const std::string arg_val = ExtractJsonValue(arguments_json);

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (capability == "switch") {
      if (command_name != "on" && command_name != "off") return false;
      if (!UpsertCapability(s, device_id, comp, "switch", "switch",
                            command_name, "")) {
        return false;
      }
    } else if (capability == "switchLevel" && command_name == "setLevel") {
      const std::string v = arg_val.empty() ? "50" : arg_val;
      if (!UpsertCapability(s, device_id, comp, "switchLevel", "level", v,
                            "%")) {
        return false;
      }
      UpsertCapability(s, device_id, comp, "switch", "switch",
                       v == "0" ? "off" : "on", "");
    } else if (capability == "thermostatCoolingSetpoint" &&
               command_name == "setCoolingSetpoint") {
      const std::string v = arg_val.empty() ? "22" : arg_val;
      if (!UpsertCapability(s, device_id, comp, "thermostatCoolingSetpoint",
                            "coolingSetpoint", v, "C")) {
        return false;
      }
    } else if (capability == "airConditionerMode" &&
               command_name == "setAirConditionerMode") {
      const std::string v = arg_val.empty() ? "cool" : arg_val;
      if (!UpsertCapability(s, device_id, comp, "airConditionerMode",
                            "airConditionerMode", v, "")) {
        return false;
      }
    } else if (capability == "audioVolume" && command_name == "setVolume") {
      const std::string v = arg_val.empty() ? "20" : arg_val;
      if (!UpsertCapability(s, device_id, comp, "audioVolume", "volume", v,
                            "%")) {
        return false;
      }
    } else {
      return false;
    }
    RefreshDeviceSummary(s, device_id);
    return InsertLog(s, "IoT_ControlDevice",
                     device_id + " " + capability + "." + command_name);
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "invalid: unsupported command " + capability +
                                      "." + command_name};
}

ActionStatus IotModel::RunScene(const std::string& scene_id,
                                const std::string& scene_name) {
  std::string matched_id;
  std::string matched_name;
  for (const auto& sc : GetScenes()) {
    if ((!scene_id.empty() && sc.id == scene_id) ||
        (!scene_name.empty() && sc.name == scene_name)) {
      matched_id = sc.id;
      matched_name = sc.name;
      break;
    }
  }
  if (matched_id.empty()) {
    return {false, "not-found: scene does not exist"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (matched_id == "sc-movie") {
      UpsertCapability(s, "dev-light", "main", "switch", "switch", "on", "");
      UpsertCapability(s, "dev-light", "main", "switchLevel", "level", "25",
                       "%");
      UpsertCapability(s, "dev-tv", "main", "switch", "switch", "on", "");
      UpsertCapability(s, "dev-ac", "main", "thermostatCoolingSetpoint",
                       "coolingSetpoint", "22", "C");
    } else if (matched_id == "sc-morning") {
      UpsertCapability(s, "dev-light", "main", "switch", "switch", "on", "");
      UpsertCapability(s, "dev-light", "main", "switchLevel", "level", "100",
                       "%");
      UpsertCapability(s, "dev-ac", "main", "thermostatCoolingSetpoint",
                       "coolingSetpoint", "23", "C");
    } else if (matched_id == "sc-away") {
      UpsertCapability(s, "dev-light", "main", "switch", "switch", "off", "");
      UpsertCapability(s, "dev-tv", "main", "switch", "switch", "off", "");
      UpsertCapability(s, "dev-vac", "main", "switch", "switch", "on", "");
      UpsertCapability(s, "dev-vac", "main", "robotCleanerCleaningMode",
                       "cleaningMode", "auto", "");
    } else if (matched_id == "sc-night") {
      UpsertCapability(s, "dev-light", "main", "switch", "switch", "off", "");
      UpsertCapability(s, "dev-tv", "main", "switch", "switch", "off", "");
      UpsertCapability(s, "dev-ac", "main", "thermostatCoolingSetpoint",
                       "coolingSetpoint", "24", "C");
    }
    for (const char* did : {"dev-light", "dev-tv", "dev-ac", "dev-vac"}) {
      RefreshDeviceSummary(s, did);
    }
    return UpsertKv(s, "iot.last_scene", matched_name) &&
           InsertLog(s, "IoT_RunScene", matched_name);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "scene failed"};
}

std::string IotModel::CurrentScreen() const {
  return store_.GetValue("iot.screen").value_or("devices");
}

std::string IotModel::ActiveRoomFilter() const {
  return store_.GetValue("iot.room_filter").value_or("all");
}

std::string IotModel::ActiveCameraId() const {
  return store_.GetValue("iot.active_camera").value_or("");
}

std::string IotModel::LastSceneRun() const {
  return store_.GetValue("iot.last_scene").value_or("None");
}

ActionStatus IotModel::ShowScreen(const std::string& screen) {
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "iot.screen", screen) &&
           InsertLog(s, "IoT_Show_" + screen, screen);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "failed"};
}

ActionStatus IotModel::ShowCamera(const std::string& device_id) {
  if (!HasDevice(device_id)) {
    return {false, "not-found: camera device '" + device_id + "' not found"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "iot.screen", "camera") &&
           UpsertKv(s, "iot.active_camera", device_id) &&
           InsertLog(s, "IoT_ShowCamera", device_id);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "failed"};
}

void IotModel::SetActiveRoomFilter(const std::string& room_id) {
  store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "iot.room_filter", room_id.empty() ? "all" : room_id);
  });
}

bool IotModel::RecordAction(const std::string& action_name,
                            const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertLog(s, action_name, detail);
  });
}

std::string IotModel::LastAction() const {
  return store_.GetValue("iot.last_action").value_or("Ready");
}

std::string IotModel::LastDetail() const {
  return store_.GetValue("iot.last_detail").value_or("");
}

}  // namespace iot_domain
