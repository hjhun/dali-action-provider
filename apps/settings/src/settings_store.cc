#include "settings_store.h"

#include <json/json.h>
#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <limits>

namespace settings_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS bt_devices (
  address        TEXT PRIMARY KEY,
  id             TEXT NOT NULL,
  name           TEXT NOT NULL,
  kind           TEXT NOT NULL,
  paired         INTEGER NOT NULL DEFAULT 1,
  connected      INTEGER NOT NULL DEFAULT 0,
  last_connected INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS settings_items (
  menu_id             TEXT PRIMARY KEY,
  display_name        TEXT NOT NULL,
  category            TEXT NOT NULL,
  value               TEXT NOT NULL,
  value_name          TEXT NOT NULL,
  help_text           TEXT NOT NULL,
  kind                TEXT NOT NULL,
  min_val             INTEGER NOT NULL DEFAULT 0,
  max_val             INTEGER NOT NULL DEFAULT 100,
  step_val            INTEGER NOT NULL DEFAULT 1,
  allowed_values_json TEXT NOT NULL DEFAULT '[]'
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

bool ParseStrictInt(const std::string& s, int& out) {
  if (s.empty()) {
    return false;
  }
  // strtol() would skip leading blanks and accept a plus sign.
  if (s[0] != '-' && !std::isdigit(static_cast<unsigned char>(s[0]))) {
    return false;
  }
  char* end = nullptr;
  errno = 0;
  const long val = std::strtol(s.c_str(), &end, 10);
  if (end == s.c_str() || end != s.c_str() + s.size() || errno == ERANGE ||
      val < std::numeric_limits<int>::min() ||
      val > std::numeric_limits<int>::max()) {
    return false;
  }
  out = static_cast<int>(val);
  return true;
}

}  // namespace

SettingsDomainStore::SettingsDomainStore(action_common::StateStore& store)
    : store_(store) {}

bool SettingsDomainStore::IsSpeakerKind(const std::string& kind) {
  const std::string k = ToLower(kind);
  return k == "speaker" || k == "soundbar" || k == "headphones" || k == "buds";
}

bool SettingsDomainStore::EnsureSeeded() {
  if (!store_.IsOpen()) {
    return false;
  }
  if (!store_.Exec(kSchemaSql)) {
    return false;
  }
  const char* ensure_general_items = R"(
    INSERT OR IGNORE INTO settings_items
      (menu_id, display_name, category, value, value_name, help_text, kind, min_val, max_val, step_val, allowed_values_json)
    VALUES
      ('general.auto_update', 'Auto Update', 'General', 'true', 'On', 'Automatically install system updates', 'switch', 0, 0, 1,
       '[{"value":"true","valueName":"On","EnableStatus":"Enabled"},{"value":"false","valueName":"Off","EnableStatus":"Enabled"}]'),
      ('general.language', 'Language', 'General', 'en_US', 'English', 'Choose interface display language', 'option', 0, 0, 1,
       '[{"value":"en_US","valueName":"English","EnableStatus":"Enabled"},{"value":"ko_KR","valueName":"한국어","EnableStatus":"Enabled"}]');
  )";
  if (!store_.Exec(ensure_general_items)) {
    return false;
  }
  if (store_.GetValue("settings.seeded") == "1") {
    return true;
  }
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    const char* seed_bt = R"(
      INSERT OR IGNORE INTO bt_devices(address, id, name, kind, paired, connected, last_connected) VALUES
        ('AA:BB:CC:DD:EE:01', 'bt-soundbar-1', 'Samsung Soundbar Q990', 'soundbar', 1, 0, 1),
        ('AA:BB:CC:DD:EE:02', 'bt-buds-1', 'Galaxy Buds3 Pro', 'buds', 1, 0, 0),
        ('AA:BB:CC:DD:EE:03', 'bt-kbd-1', 'Smart Bluetooth Keyboard', 'keyboard', 1, 0, 0);
    )";
    const char* seed_items = R"(
      INSERT OR IGNORE INTO settings_items
        (menu_id, display_name, category, value, value_name, help_text, kind, min_val, max_val, step_val, allowed_values_json)
      VALUES
        ('picture.mode', 'Picture Mode', 'Picture', '0', 'Standard', 'Select picture preset mode', 'option', 0, 0, 1,
         '[{"value":"0","valueName":"Standard","EnableStatus":"Enabled"},{"value":"1","valueName":"Dynamic","EnableStatus":"Enabled"},{"value":"2","valueName":"Movie","EnableStatus":"Enabled"}]'),
        ('picture.brightness', 'Brightness', 'Picture', '50', '50', 'Adjust screen brightness level', 'slider', 0, 100, 5, '[]'),
        ('sound.output', 'Sound Output', 'Sound', '0', 'TV Speaker', 'Choose audio output device', 'option', 0, 0, 1,
         '[{"value":"0","valueName":"TV Speaker","EnableStatus":"Enabled"},{"value":"1","valueName":"Living Room Wi-Fi Speaker","EnableStatus":"Enabled"},{"value":"2","valueName":"Bedroom Wi-Fi Speaker","EnableStatus":"Enabled"},{"value":"3","valueName":"Q-Symphony","EnableStatus":"Enabled"}]'),
        ('display.theme', 'Theme Mode', 'Display', 'light', 'Light', 'Switch between Light and Dark One UI theme', 'option', 0, 0, 1,
         '[{"value":"light","valueName":"Light","EnableStatus":"Enabled"},{"value":"dark","valueName":"Dark","EnableStatus":"Enabled"}]'),
        ('accessibility.magnification_enabled', 'Magnification', 'Accessibility', 'false', 'Off', 'Enable screen magnification zoom', 'switch', 0, 0, 1,
         '[{"value":"true","valueName":"On","EnableStatus":"Enabled"},{"value":"false","valueName":"Off","EnableStatus":"Enabled"}]'),
        ('accessibility.magnification_zoom', 'Magnification Zoom', 'Accessibility', '100', '100%', 'Adjust screen magnification percentage (100-500)', 'slider', 100, 500, 25, '[]');
    )";
    if (!s.Exec(seed_bt) || !s.Exec(seed_items)) {
      return false;
    }
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('settings.seeded', '1'),"
        "('settings.active_page', 'home'),"
        "('settings.sound_output', 'TV Speaker'),"
        "('settings.qsymphony', 'false'),"
        "('settings.magnification_zoom', '100'),"
        "('settings.magnification_enabled', 'false');");
  });
}

std::vector<BtDevice> SettingsDomainStore::GetPairedDevices(
    bool speakers_only) const {
  std::vector<BtDevice> out;
  sqlite3* db = store_.Handle();
  if (!db) {
    return out;
  }
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT address, id, name, kind, paired, connected, last_connected "
      "FROM bt_devices WHERE paired = 1 ORDER BY name ASC;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    BtDevice d;
    d.address = ReadColText(stmt, 0);
    d.id = ReadColText(stmt, 1);
    d.name = ReadColText(stmt, 2);
    d.kind = ReadColText(stmt, 3);
    d.paired = sqlite3_column_int(stmt, 4) != 0;
    d.connected = sqlite3_column_int(stmt, 5) != 0;
    d.last_connected = sqlite3_column_int(stmt, 6) != 0;
    if (!speakers_only || IsSpeakerKind(d.kind)) {
      out.push_back(std::move(d));
    }
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<BtDevice> SettingsDomainStore::GetConnectedSpeakers() const {
  std::vector<BtDevice> out;
  for (auto& d : GetPairedDevices(true)) {
    if (d.connected) {
      out.push_back(std::move(d));
    }
  }
  return out;
}

std::optional<BtDevice> SettingsDomainStore::FindDevice(
    const std::string& address) const {
  if (address.empty()) {
    return std::nullopt;
  }
  sqlite3* db = store_.Handle();
  if (!db) {
    return std::nullopt;
  }
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT address, id, name, kind, paired, connected, last_connected "
      "FROM bt_devices WHERE address = ?1;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  sqlite3_bind_text(stmt, 1, address.c_str(), static_cast<int>(address.size()),
                    SQLITE_TRANSIENT);
  std::optional<BtDevice> res;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    BtDevice d;
    d.address = ReadColText(stmt, 0);
    d.id = ReadColText(stmt, 1);
    d.name = ReadColText(stmt, 2);
    d.kind = ReadColText(stmt, 3);
    d.paired = sqlite3_column_int(stmt, 4) != 0;
    d.connected = sqlite3_column_int(stmt, 5) != 0;
    d.last_connected = sqlite3_column_int(stmt, 6) != 0;
    res = std::move(d);
  }
  sqlite3_finalize(stmt);
  return res;
}

OpResult SettingsDomainStore::ConnectDevice(const std::string& address,
                                            const std::string& mode) {
  if (address.empty()) {
    return {false, "Bluetooth device address must not be empty"};
  }
  const auto existing = FindDevice(address);
  if (!existing.has_value()) {
    return {false, "Bluetooth device not found: " + address};
  }
  const bool replace_mode = (ToLower(mode) == "replace");
  const bool is_speaker = IsSpeakerKind(existing->kind);

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (replace_mode && is_speaker) {
      if (!s.Exec(
              "UPDATE bt_devices SET connected = 0 "
              "WHERE kind IN ('speaker','soundbar','headphones','buds');")) {
        return false;
      }
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE bt_devices SET connected = 1, last_connected = 1 "
            "WHERE address = ?1;",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, address.c_str(),
                      static_cast<int>(address.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
      return false;
    }
    if (is_speaker) {
      const std::string out_name = existing->name;
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
              "('settings.sound_output', ?1);",
              -1, &kv, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(kv, 1, out_name.c_str(),
                          static_cast<int>(out_name.size()), SQLITE_TRANSIENT);
        sqlite3_step(kv);
        sqlite3_finalize(kv);
      }
    }
    return true;
  });
  return ok ? OpResult{true, ""} : OpResult{false, "Database update failed"};
}

OpResult SettingsDomainStore::DisconnectDevice(const std::string& address) {
  if (!address.empty() && !FindDevice(address).has_value()) {
    return {false, "Bluetooth device not found: " + address};
  }
  // One transaction: another connection may connect a speaker at any time, and
  // the fallback must not replace the output of that one.
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    const char* use_tv_speaker =
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('settings.sound_output', 'TV Speaker');";
    if (address.empty()) {
      return s.Exec("UPDATE bt_devices SET connected = 0;") &&
             s.Exec(use_tv_speaker);
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE bt_devices SET connected = 0 WHERE address = ?1;", -1,
            &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, address.c_str(),
                      static_cast<int>(address.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
      return false;
    }
    if (!GetConnectedSpeakers().empty() ||
        s.GetValue("settings.qsymphony") == "true") {
      return true;
    }
    return s.Exec(use_tv_speaker);
  });
  return ok ? OpResult{true, ""}
            : OpResult{false, "Failed to disconnect device"};
}

OpResult SettingsDomainStore::ConnectLastSpeakers() {
  std::vector<std::string> last_addrs;
  for (const auto& d : GetPairedDevices(true)) {
    if (d.last_connected) {
      last_addrs.push_back(d.address);
    }
  }
  if (last_addrs.empty()) {
    return {false, "No last connected Bluetooth speaker found"};
  }
  for (const auto& addr : last_addrs) {
    const auto r = ConnectDevice(addr, "multi");
    if (!r.success) {
      return r;
    }
  }
  return {true, ""};
}

OpResult SettingsDomainStore::UnpairDevice(const std::string& address) {
  if (address.empty()) {
    return {false, "Bluetooth device address must not be empty"};
  }
  if (!FindDevice(address).has_value()) {
    return {false, "Bluetooth device not found: " + address};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "DELETE FROM bt_devices WHERE address = ?1;", -1,
                           &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, address.c_str(),
                      static_cast<int>(address.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  return ok ? OpResult{true, ""} : OpResult{false, "Failed to unpair device"};
}

std::vector<BtDevice> SettingsDomainStore::ScanDevices() {
  // Deterministic simulated scan discovery entry for VM without real BT radio.
  store_.RunInTransaction([&](action_common::StateStore& s) {
    return s.Exec(
        "INSERT OR IGNORE INTO bt_devices"
        "(address, id, name, kind, paired, connected, last_connected) VALUES "
        "('AA:BB:CC:DD:EE:09', 'bt-speaker-scan', 'Portable Speaker Mini', "
        "'speaker', 1, 0, 0);");
  });
  return GetPairedDevices(false);
}

std::vector<SettingItem> SettingsDomainStore::SearchItems(
    const std::string& query) const {
  std::vector<SettingItem> out;
  sqlite3* db = store_.Handle();
  if (!db) {
    return out;
  }
  const std::string q = ToLower(query);
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT menu_id, display_name, category, value, value_name, help_text, "
      "kind, min_val, max_val, step_val, allowed_values_json "
      "FROM settings_items ORDER BY menu_id ASC;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    SettingItem it;
    it.menu_id = ReadColText(stmt, 0);
    it.display_name = ReadColText(stmt, 1);
    it.category = ReadColText(stmt, 2);
    it.value = ReadColText(stmt, 3);
    it.value_name = ReadColText(stmt, 4);
    it.help_text = ReadColText(stmt, 5);
    it.kind = ReadColText(stmt, 6);
    it.min_val = sqlite3_column_int(stmt, 7);
    it.max_val = sqlite3_column_int(stmt, 8);
    it.step_val = sqlite3_column_int(stmt, 9);
    it.allowed_values_json = ReadColText(stmt, 10);

    if (q.empty() || ToLower(it.menu_id).find(q) != std::string::npos ||
        ToLower(it.display_name).find(q) != std::string::npos ||
        ToLower(it.help_text).find(q) != std::string::npos ||
        ToLower(it.category).find(q) != std::string::npos) {
      out.push_back(std::move(it));
      if (out.size() >= 10) {
        break;
      }
    }
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<SettingItem> SettingsDomainStore::GetItem(
    const std::string& menu_id) const {
  if (menu_id.empty()) {
    return std::nullopt;
  }
  sqlite3* db = store_.Handle();
  if (!db) {
    return std::nullopt;
  }
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT menu_id, display_name, category, value, value_name, help_text, "
      "kind, min_val, max_val, step_val, allowed_values_json "
      "FROM settings_items WHERE menu_id = ?1;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  sqlite3_bind_text(stmt, 1, menu_id.c_str(), static_cast<int>(menu_id.size()),
                    SQLITE_TRANSIENT);
  std::optional<SettingItem> res;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    SettingItem it;
    it.menu_id = ReadColText(stmt, 0);
    it.display_name = ReadColText(stmt, 1);
    it.category = ReadColText(stmt, 2);
    it.value = ReadColText(stmt, 3);
    it.value_name = ReadColText(stmt, 4);
    it.help_text = ReadColText(stmt, 5);
    it.kind = ReadColText(stmt, 6);
    it.min_val = sqlite3_column_int(stmt, 7);
    it.max_val = sqlite3_column_int(stmt, 8);
    it.step_val = sqlite3_column_int(stmt, 9);
    it.allowed_values_json = ReadColText(stmt, 10);
    res = std::move(it);
  }
  sqlite3_finalize(stmt);
  return res;
}

OpResult SettingsDomainStore::SetItemValue(const std::string& menu_id,
                                           const std::string& value) {
  const auto item = GetItem(menu_id);
  if (!item.has_value()) {
    return {false, "Setting item not found: " + menu_id};
  }
  std::string display_val = value;
  if (item->kind == "slider") {
    int num = 0;
    if (!ParseStrictInt(value, num) || num < item->min_val ||
        num > item->max_val) {
      return {false, "Value out of range [" + std::to_string(item->min_val) +
                         ", " + std::to_string(item->max_val) + "]"};
    }
    display_val = menu_id == "accessibility.magnification_zoom"
                      ? (std::to_string(num) + "%")
                      : std::to_string(num);
  } else if (menu_id == "picture.mode") {
    if (value == "0") {
      display_val = "Standard";
    } else if (value == "1") {
      display_val = "Dynamic";
    } else if (value == "2") {
      display_val = "Movie";
    } else {
      return {false, "Invalid picture.mode value: " + value};
    }
  } else if (menu_id == "display.theme") {
    if (value == "light") {
      display_val = "Light";
    } else if (value == "dark") {
      display_val = "Dark";
    } else {
      return {false, "Invalid display.theme value (expected light|dark)"};
    }
  } else if (menu_id == "accessibility.magnification_enabled" ||
             menu_id == "general.auto_update") {
    if (value == "true") {
      display_val = "On";
    } else if (value == "false") {
      display_val = "Off";
    } else {
      return {false, "Expected true or false"};
    }
  } else if (menu_id == "general.language") {
    if (value == "en_US") {
      display_val = "English";
    } else if (value == "ko_KR") {
      display_val = "한국어";
    } else {
      return {false, "Invalid general.language value (expected en_US|ko_KR)"};
    }
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE settings_items SET value = ?1, value_name = ?2 "
            "WHERE menu_id = ?3;",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, value.c_str(), static_cast<int>(value.size()),
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, display_val.c_str(),
                      static_cast<int>(display_val.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, menu_id.c_str(),
                      static_cast<int>(menu_id.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
      return false;
    }
    // Keep synced KV mirrors for fast reads.
    if (menu_id == "accessibility.magnification_zoom") {
      s.Exec(
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
          "('settings.magnification_zoom', '" +
          value + "');");
    } else if (menu_id == "accessibility.magnification_enabled") {
      s.Exec(
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
          "('settings.magnification_enabled', '" +
          value + "');");
    }
    return true;
  });
  return ok ? OpResult{true, ""} : OpResult{false, "Failed to update setting"};
}

int SettingsDomainStore::GetMagnificationZoom() const {
  const auto val = store_.GetValue("settings.magnification_zoom");
  int num = 100;
  if (val.has_value() && ParseStrictInt(*val, num)) {
    return num;
  }
  return 100;
}

bool SettingsDomainStore::IsMagnificationEnabled() const {
  return store_.GetValue("settings.magnification_enabled") == "true";
}

std::string SerializeMagnificationResult(const OpResult& result,
                                         int current_zoom) {
  Json::Value root(Json::objectValue);
  root["return"]["Success"] = result.success;
  root["return"]["Reason"] = result.reason;
  root["CurrentZoomLevel"] = std::to_string(current_zoom);
  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  return Json::writeString(writer, root);
}

OpResult SettingsDomainStore::HandleMagnificationAppControl(
    const std::string& action_name, const std::string& percentage) {
  if (action_name != kSetMagnificationZoomAction) {
    return {false, "Unsupported AppControl action"};
  }
  int value = 0;
  if (!ParseStrictInt(percentage, value)) {
    return {false, "percentage must be a decimal integer"};
  }
  return SetMagnificationZoom(value);
}

OpResult SettingsDomainStore::SetMagnificationZoom(int percentage) {
  if (percentage < 100 || percentage > 500) {
    return {false, "Magnification zoom must be between 100 and 500"};
  }
  const auto r1 = SetItemValue("accessibility.magnification_zoom",
                               std::to_string(percentage));
  if (!r1.success) {
    return r1;
  }
  return SetItemValue("accessibility.magnification_enabled",
                      percentage > 100 ? "true" : "false");
}

OpResult SettingsDomainStore::ConnectWifiSpeaker(
    int speaker_id, std::string& sound_output_out) {
  if (speaker_id == 1) {
    sound_output_out = "Living Room Wi-Fi Speaker";
  } else if (speaker_id == 2) {
    sound_output_out = "Bedroom Wi-Fi Speaker";
  } else {
    return {false, "Unknown Wi-Fi SpeakerID: " + std::to_string(speaker_id)};
  }
  store_.SetValue("settings.sound_output", sound_output_out);
  store_.SetValue("settings.qsymphony", "false");
  SetItemValue("sound.output", std::to_string(speaker_id));
  return {true, ""};
}

OpResult SettingsDomainStore::DisconnectWifiSpeaker(
    std::string& sound_output_out) {
  sound_output_out = "TV Speaker";
  store_.SetValue("settings.sound_output", sound_output_out);
  SetItemValue("sound.output", "0");
  return {true, ""};
}

OpResult SettingsDomainStore::ConnectQSymphony() {
  store_.SetValue("settings.qsymphony", "true");
  store_.SetValue("settings.sound_output", "Q-Symphony");
  SetItemValue("sound.output", "3");
  return {true, ""};
}

OpResult SettingsDomainStore::DisconnectQSymphony(
    std::string& sound_output_out) {
  sound_output_out = "TV Speaker";
  store_.SetValue("settings.qsymphony", "false");
  store_.SetValue("settings.sound_output", sound_output_out);
  SetItemValue("sound.output", "0");
  return {true, ""};
}

std::string SettingsDomainStore::ActiveSoundOutput() const {
  return store_.GetValue("settings.sound_output").value_or("TV Speaker");
}

void SettingsDomainStore::SetActivePage(const std::string& page_id) {
  store_.SetValue("settings.active_page", page_id);
}

std::string SettingsDomainStore::ActivePage() const {
  return store_.GetValue("settings.active_page").value_or("home");
}

}  // namespace settings_domain
