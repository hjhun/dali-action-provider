#include "model/screenshare_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cstdlib>

namespace screenshare_domain {
namespace {

const std::array<SourcePreset, 4> kPresets = {{
    {"src-s25", "Galaxy S25 Ultra", "miracast", "media_cast",
     "3840x2160 @ 60Hz", "Jeju Sunset 4K Highlights"},
    {"src-mbp", "MacBook Pro 16", "airplay", "mirroring", "1920x1080 @ 60Hz",
     "Desktop Mirror"},
    {"src-pixel", "Pixel 9 Pro", "googlecast", "media_cast", "1920x1080 @ 60Hz",
     "Architecture Keynote"},
    {"src-pc", "Home Studio PC", "remote_pc", "mirroring", "2560x1440 @ 60Hz",
     "Remote Workspace"},
}};

const std::array<const char*, 3> kTracks = {{
    "Jeju Sunset 4K Highlights",
    "Seoul Night Timelapse",
    "Hallasan Drone Panorama",
}};

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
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
          "INSERT INTO screenshare_log(action_name, detail) VALUES (?1, ?2);",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(),
                    static_cast<int>(action_name.size()), SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), static_cast<int>(detail.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "ss.last_action", action_name) &&
         UpsertKv(s, "ss.last_detail", detail);
}

std::string GetKv(const action_common::StateStore& store, const char* key,
                  const std::string& fallback = "") {
  const auto val = store.GetValue(key);
  return val.has_value() ? *val : fallback;
}

int ParseInt(const std::string& s, int fallback) {
  if (s.empty()) return fallback;
  char* end = nullptr;
  long v = std::strtol(s.c_str(), &end, 10);
  if (end == s.c_str() || *end != '\0') return fallback;
  return static_cast<int>(v);
}

}  // namespace

ScreenshareModel::ScreenshareModel(action_common::StateStore& store)
    : store_(store) {}

bool ScreenshareModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  const bool ok = store_.Exec(
      "CREATE TABLE IF NOT EXISTS screenshare_log ("
      "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "  action_name TEXT NOT NULL,"
      "  detail TEXT NOT NULL,"
      "  updated_at TEXT NOT NULL DEFAULT (datetime('now'))"
      ");");
  if (!ok) return false;

  if (store_.GetValue("ss.initialized") == "1") {
    return true;
  }

  return store_.RunInTransaction([this](action_common::StateStore& s) {
    CastSession sess;
    sess.active = true;
    sess.id = kPresets[0].id;
    sess.protocol = kPresets[0].protocol;
    sess.mode = kPresets[0].mode;
    sess.sender_name = kPresets[0].sender_name;
    sess.resolution = kPresets[0].resolution;
    sess.state = "playing";
    sess.media_title = kPresets[0].media_title;
    sess.position_sec = 48;
    sess.duration_sec = 240;
    sess.track_index = 1;
    sess.track_count = static_cast<int>(kTracks.size());
    sess.signal_quality = "Excellent · 5GHz Wi-Fi Direct";

    return UpsertKv(s, "ss.initialized", "1") &&
           UpsertKv(s, "ss.active", "1") && UpsertKv(s, "ss.id", sess.id) &&
           UpsertKv(s, "ss.protocol", sess.protocol) &&
           UpsertKv(s, "ss.mode", sess.mode) &&
           UpsertKv(s, "ss.sender_name", sess.sender_name) &&
           UpsertKv(s, "ss.resolution", sess.resolution) &&
           UpsertKv(s, "ss.state", sess.state) &&
           UpsertKv(s, "ss.media_title", sess.media_title) &&
           UpsertKv(s, "ss.position_sec", std::to_string(sess.position_sec)) &&
           UpsertKv(s, "ss.duration_sec", std::to_string(sess.duration_sec)) &&
           UpsertKv(s, "ss.track_index", std::to_string(sess.track_index)) &&
           UpsertKv(s, "ss.track_count", std::to_string(sess.track_count)) &&
           UpsertKv(s, "ss.signal_quality", sess.signal_quality) &&
           InsertLog(s, "Seed",
                     "Connected " + sess.sender_name + " (" + sess.protocol +
                         "/" + sess.mode + ")");
  });
}

std::vector<std::string> ScreenshareModel::ComputeSupportedOps(
    const CastSession& s) const {
  if (!s.active || s.mode != "media_cast") {
    return {};
  }
  return {"play",         "pause",         "seek",     "skip_backward",
          "skip_forward", "item_previous", "item_next"};
}

bool ScreenshareModel::SaveSession(const CastSession& sess) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "ss.active", sess.active ? "1" : "0") &&
           UpsertKv(s, "ss.id", sess.id) &&
           UpsertKv(s, "ss.protocol", sess.protocol) &&
           UpsertKv(s, "ss.mode", sess.mode) &&
           UpsertKv(s, "ss.sender_name", sess.sender_name) &&
           UpsertKv(s, "ss.resolution", sess.resolution) &&
           UpsertKv(s, "ss.state", sess.state) &&
           UpsertKv(s, "ss.media_title", sess.media_title) &&
           UpsertKv(s, "ss.position_sec", std::to_string(sess.position_sec)) &&
           UpsertKv(s, "ss.duration_sec", std::to_string(sess.duration_sec)) &&
           UpsertKv(s, "ss.track_index", std::to_string(sess.track_index)) &&
           UpsertKv(s, "ss.track_count", std::to_string(sess.track_count)) &&
           UpsertKv(s, "ss.signal_quality", sess.signal_quality);
  });
}

CastSession ScreenshareModel::GetSessionSnapshot() const {
  CastSession s;
  s.active = (GetKv(store_, "ss.active", "0") == "1");
  s.id = GetKv(store_, "ss.id");
  s.protocol = GetKv(store_, "ss.protocol", "miracast");
  s.mode = GetKv(store_, "ss.mode");
  s.sender_name = GetKv(store_, "ss.sender_name");
  s.resolution = GetKv(store_, "ss.resolution", "1920x1080 @ 60Hz");
  s.state = GetKv(store_, "ss.state", s.active ? "mirroring" : "stopped");
  s.media_title = GetKv(store_, "ss.media_title");
  s.position_sec = ParseInt(GetKv(store_, "ss.position_sec", "0"), 0);
  s.duration_sec = ParseInt(GetKv(store_, "ss.duration_sec", "240"), 240);
  s.track_index = ParseInt(GetKv(store_, "ss.track_index", "1"), 1);
  s.track_count = ParseInt(GetKv(store_, "ss.track_count", "3"), 3);
  s.signal_quality =
      GetKv(store_, "ss.signal_quality", "Excellent · 5GHz Wi-Fi Direct");
  s.supported_operations = ComputeSupportedOps(s);
  return s;
}

std::optional<CastSession> ScreenshareModel::GetActiveSession() const {
  auto s = GetSessionSnapshot();
  if (!s.active) return std::nullopt;
  return s;
}

std::vector<SourcePreset> ScreenshareModel::Presets() const {
  return {kPresets.begin(), kPresets.end()};
}

ActionStatus ScreenshareModel::ConnectPreset(const std::string& preset_id) {
  auto it =
      std::find_if(kPresets.begin(), kPresets.end(),
                   [&](const SourcePreset& p) { return p.id == preset_id; });
  if (it == kPresets.end()) {
    return {false, "invalid: unknown cast source preset"};
  }
  CastSession s;
  s.active = true;
  s.id = it->id;
  s.protocol = it->protocol;
  s.mode = it->mode;
  s.sender_name = it->sender_name;
  s.resolution = it->resolution;
  s.state = (it->mode == "media_cast") ? "playing" : "mirroring";
  s.media_title = it->media_title;
  s.position_sec = 0;
  s.duration_sec = (it->mode == "media_cast") ? 240 : 0;
  s.track_index = 1;
  s.track_count = static_cast<int>(kTracks.size());
  s.signal_quality = (it->protocol == "airplay" || it->protocol == "miracast")
                         ? "Excellent · 5GHz Wi-Fi Direct"
                         : "Good · Local LAN";
  if (!SaveSession(s)) {
    return {false, "failed to persist session"};
  }
  RecordAction("Connect",
               s.sender_name + " (" + s.protocol + "/" + s.mode + ")");
  return {true, ""};
}

ActionStatus ScreenshareModel::SetMode(const std::string& mode) {
  auto s = GetSessionSnapshot();
  if (!s.active) {
    return {false, "not-running: no active screen share session"};
  }
  if (mode != "mirroring" && mode != "media_cast") {
    return {false, "invalid: mode must be mirroring or media_cast"};
  }
  s.mode = mode;
  if (mode == "mirroring") {
    s.state = "mirroring";
  } else {
    s.state = "playing";
    if (s.duration_sec <= 0) s.duration_sec = 240;
    if (s.media_title.empty()) s.media_title = kTracks[0];
  }
  if (!SaveSession(s)) {
    return {false, "failed to persist mode"};
  }
  RecordAction("SetMode", mode);
  return {true, ""};
}

ActionStatus ScreenshareModel::Control(const std::string& operation,
                                       std::optional<int> offset,
                                       std::optional<int> position) {
  if (operation == "stop") {
    return {false,
            "rejected: stop is not allowed in ScreenShare_Control; use "
            "ScreenShare_Stop"};
  }
  auto s = GetSessionSnapshot();
  if (!s.active) {
    return {false, "not-running: no active screen share session"};
  }
  const auto ops = ComputeSupportedOps(s);
  if (std::find(ops.begin(), ops.end(), operation) == ops.end()) {
    return {false, "rejected: operation '" + operation +
                       "' is not supported in mode '" +
                       (s.mode.empty() ? "idle" : s.mode) + "'"};
  }

  std::string detail = operation;
  if (operation == "play") {
    s.state = "playing";
  } else if (operation == "pause") {
    s.state = "paused";
  } else if (operation == "seek") {
    if (!position.has_value() || *position < 0 || *position > s.duration_sec) {
      return {false, "invalid: seek Position out of bounds"};
    }
    s.position_sec = *position;
    detail += " -> " + std::to_string(s.position_sec) + "s";
  } else if (operation == "skip_forward") {
    const int delta = offset.value_or(10);
    if (delta < 0) return {false, "invalid: negative skip Offset"};
    s.position_sec = std::min(s.duration_sec, s.position_sec + delta);
    detail += " +" + std::to_string(delta) + "s";
  } else if (operation == "skip_backward") {
    const int delta = offset.value_or(10);
    if (delta < 0) return {false, "invalid: negative skip Offset"};
    s.position_sec = std::max(0, s.position_sec - delta);
    detail += " -" + std::to_string(delta) + "s";
  } else if (operation == "item_next") {
    s.track_index = (s.track_index % static_cast<int>(kTracks.size())) + 1;
    s.media_title = kTracks[s.track_index - 1];
    s.position_sec = 0;
    s.state = "playing";
    detail += " -> " + s.media_title;
  } else if (operation == "item_previous") {
    s.track_index = ((s.track_index - 2 + static_cast<int>(kTracks.size())) %
                     static_cast<int>(kTracks.size())) +
                    1;
    s.media_title = kTracks[s.track_index - 1];
    s.position_sec = 0;
    s.state = "playing";
    detail += " -> " + s.media_title;
  }

  if (!SaveSession(s)) {
    return {false, "failed to persist playback control"};
  }
  RecordAction("ScreenShare_Control", detail);
  return {true, ""};
}

ActionStatus ScreenshareModel::Stop() {
  auto s = GetSessionSnapshot();
  if (!s.active) {
    return {false, "not-running: no active screen share session"};
  }
  const std::string prev_name = s.sender_name;
  s.active = false;
  s.mode.clear();
  s.state = "stopped";
  s.position_sec = 0;
  if (!SaveSession(s)) {
    return {false, "failed to persist stop state"};
  }
  RecordAction("ScreenShare_Stop", "Disconnected " + prev_name);
  return {true, ""};
}

bool ScreenshareModel::RecordAction(const std::string& action_name,
                                    const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertLog(s, action_name, detail);
  });
}

std::string ScreenshareModel::LastAction() const {
  return GetKv(store_, "ss.last_action", "Idle");
}

std::string ScreenshareModel::LastDetail() const {
  return GetKv(store_, "ss.last_detail", "");
}

int ScreenshareModel::ActionCount() const {
  sqlite3* db = store_.Handle();
  if (!db) return 0;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM screenshare_log;", -1, &stmt,
                         nullptr) != SQLITE_OK) {
    return 0;
  }
  int cnt = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  return cnt;
}

std::vector<ActionLogEntry> ScreenshareModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> rows;
  sqlite3* db = store_.Handle();
  if (!db) return rows;
  const int safe_limit = std::max(1, std::min(limit, 50));
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT action_name, detail, updated_at FROM screenshare_log "
          "ORDER BY id DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return rows;
  }
  sqlite3_bind_int(stmt, 1, safe_limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    rows.push_back(
        {ReadColText(stmt, 0), ReadColText(stmt, 1), ReadColText(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return rows;
}

}  // namespace screenshare_domain
