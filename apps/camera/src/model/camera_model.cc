#include "model/camera_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdio>

namespace camera_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS captures (
  id          TEXT PRIMARY KEY,
  seq         INTEGER NOT NULL,
  mode        TEXT NOT NULL,
  flash       TEXT NOT NULL,
  timer_sec   INTEGER NOT NULL DEFAULT 0,
  zoom        TEXT NOT NULL DEFAULT '1x',
  scene_tag   TEXT NOT NULL DEFAULT '',
  file_path   TEXT NOT NULL,
  captured_at TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS scene_analyses (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  scene       TEXT NOT NULL,
  objects     TEXT NOT NULL,
  lighting    TEXT NOT NULL,
  suggestion  TEXT NOT NULL,
  analyzed_at TEXT NOT NULL DEFAULT (datetime('now'))
);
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

template <size_t N>
bool IsOneOf(const std::string& val, const std::array<const char*, N>& opts) {
  return std::find(opts.begin(), opts.end(), val) != opts.end();
}

}  // namespace

CameraModel::CameraModel(action_common::StateStore& store) : store_(store) {}

bool CameraModel::UpsertKv(action_common::StateStore& s, const char* key,
                           const std::string& val) {
  sqlite3_stmt* kv = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);", -1,
          &kv, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(kv, 1, key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(kv, 2, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(kv);
  sqlite3_finalize(kv);
  return rc == SQLITE_DONE;
}

bool CameraModel::InsertActionLog(action_common::StateStore& s,
                                  const std::string& action_name,
                                  const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(),
                    static_cast<int>(action_name.size()), SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), static_cast<int>(detail.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  const int next_count = ActionCount() + 1;
  return UpsertKv(s, "camera.last_action", action_name) &&
         UpsertKv(s, "camera.last_detail", detail) &&
         UpsertKv(s, "camera.action_count", std::to_string(next_count));
}

bool CameraModel::EnsureSeeded() {
  if (!store_.IsOpen()) {
    return false;
  }
  if (!store_.Exec(kSchemaSql)) {
    return false;
  }
  if (store_.GetValue("camera.v3_seeded") == "1") {
    return true;
  }
  return store_.RunInTransaction([this](action_common::StateStore& s) {
    if (!UpsertKv(s, "camera.v3_seeded", "1") ||
        !UpsertKv(s, "camera.seeded", "1") ||
        !UpsertKv(s, "camera.power", "on") ||
        !UpsertKv(s, "camera.shutter", "open") ||
        !UpsertKv(s, "camera.attached", "1") ||
        !UpsertKv(s, "camera.view", "fullscreen") ||
        !UpsertKv(s, "camera.mode", "Photo") ||
        !UpsertKv(s, "camera.flash", "auto") ||
        !UpsertKv(s, "camera.timer_sec", "0") ||
        !UpsertKv(s, "camera.zoom", "1x") ||
        !UpsertKv(s, "camera.capture_seq", "3") ||
        !UpsertKv(s, "camera.last_action", "ready") ||
        !UpsertKv(s, "camera.last_detail", "Camera One UI ready") ||
        !UpsertKv(s, "camera.action_count", "0")) {
      return false;
    }
    const bool ins = s.Exec(
        "INSERT OR IGNORE INTO captures(id, seq, mode, flash, timer_sec, zoom, "
        "scene_tag, file_path) VALUES "
        "('CAP-0001', 1, 'Photo', 'auto', 0, '1x', 'Living Room', "
        "'/opt/usr/home/owner/media/DCIM/IMG_0001.jpg'),"
        "('CAP-0002', 2, 'Portrait', 'off', 3, '2x', 'Family Group', "
        "'/opt/usr/home/owner/media/DCIM/IMG_0002.jpg'),"
        "('CAP-0003', 3, 'Night', 'off', 5, '0.6x', 'City View', "
        "'/opt/usr/home/owner/media/DCIM/IMG_0003.jpg');");
    if (!ins) return false;
    return s.Exec(
        "INSERT INTO scene_analyses(scene, objects, lighting, suggestion) "
        "SELECT 'Modern Living Room', 'Sofa, TV Console, Indoor Plant, "
        "Window', "
        "'Balanced Daylight (68%)', 'Rule-of-thirds aligned; try 2x Portrait "
        "for subject focus' WHERE NOT EXISTS (SELECT 1 FROM scene_analyses);");
  });
}

CameraStatus CameraModel::GetStatus() const {
  CameraStatus st;
  st.power = store_.GetValue("camera.power").value_or("on");
  st.attached = store_.GetValue("camera.attached").value_or("1") == "1";
  if (st.attached) {
    st.shutter = store_.GetValue("camera.shutter").value_or("open");
  } else {
    st.shutter.reset();
  }
  st.view = store_.GetValue("camera.view").value_or("fullscreen");
  return st;
}

bool CameraModel::CanOperate(std::string& reason_out) const {
  const auto st = GetStatus();
  if (!st.attached) {
    reason_out = "unavailable: camera module is detached";
    return false;
  }
  if (st.power != "on") {
    reason_out = "unavailable: camera power is off";
    return false;
  }
  if (st.shutter.value_or("closed") != "open") {
    reason_out = "unavailable: privacy shutter is closed";
    return false;
  }
  return true;
}

bool CameraModel::SetPower(const std::string& power) {
  static constexpr std::array<const char*, 2> kAllowed = {"on", "off"};
  if (!IsOneOf(power, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.power", power) &&
           InsertActionLog(s, "SetPower", "power=" + power);
  });
}

bool CameraModel::SetShutter(const std::string& shutter) {
  static constexpr std::array<const char*, 2> kAllowed = {"open", "closed"};
  if (!IsOneOf(shutter, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.shutter", shutter) &&
           InsertActionLog(s, "SetShutter", "shutter=" + shutter);
  });
}

bool CameraModel::SetAttached(bool attached) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.attached", attached ? "1" : "0") &&
           InsertActionLog(s, "SetAttached",
                           attached ? "attached=true" : "attached=false");
  });
}

bool CameraModel::SetView(const std::string& view) {
  static constexpr std::array<const char*, 3> kAllowed = {"closed", "floating",
                                                          "fullscreen"};
  if (!IsOneOf(view, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.view", view) &&
           InsertActionLog(s, "SetView", "view=" + view);
  });
}

std::string CameraModel::Mode() const {
  return store_.GetValue("camera.mode").value_or("Photo");
}

std::string CameraModel::Flash() const {
  return store_.GetValue("camera.flash").value_or("auto");
}

int CameraModel::TimerSec() const {
  const auto v = store_.GetValue("camera.timer_sec");
  return v.has_value() ? std::atoi(v->c_str()) : 0;
}

std::string CameraModel::Zoom() const {
  return store_.GetValue("camera.zoom").value_or("1x");
}

bool CameraModel::SetMode(const std::string& mode) {
  static constexpr std::array<const char*, 5> kAllowed = {
      "Photo", "Video", "Portrait", "Night", "Pro"};
  if (!IsOneOf(mode, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.mode", mode) &&
           InsertActionLog(s, "SetMode", mode);
  });
}

bool CameraModel::SetFlash(const std::string& flash) {
  static constexpr std::array<const char*, 3> kAllowed = {"off", "auto", "on"};
  if (!IsOneOf(flash, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.flash", flash) &&
           InsertActionLog(s, "SetFlash", flash);
  });
}

bool CameraModel::SetTimerSec(int timer_sec) {
  if (timer_sec != 0 && timer_sec != 3 && timer_sec != 5 && timer_sec != 10) {
    return false;
  }
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.timer_sec", std::to_string(timer_sec)) &&
           InsertActionLog(s, "SetTimer", std::to_string(timer_sec) + "s");
  });
}

bool CameraModel::SetZoom(const std::string& zoom) {
  static constexpr std::array<const char*, 4> kAllowed = {"0.6x", "1x", "2x",
                                                          "3x"};
  if (!IsOneOf(zoom, kAllowed)) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "camera.zoom", zoom) &&
           InsertActionLog(s, "SetZoom", zoom);
  });
}

ActionResult CameraModel::TakePhoto(CameraCapture* out_capture) {
  std::string reason;
  if (!CanOperate(reason)) {
    return {false, reason};
  }
  const int next_seq =
      std::atoi(store_.GetValue("camera.capture_seq").value_or("0").c_str()) +
      1;
  char id_buf[32];
  std::snprintf(id_buf, sizeof(id_buf), "CAP-%04d", next_seq);
  char path_buf[128];
  std::snprintf(path_buf, sizeof(path_buf),
                "/opt/usr/home/owner/media/DCIM/IMG_%04d.jpg", next_seq);

  const std::string mode = Mode();
  const std::string flash = Flash();
  const int timer_sec = TimerSec();
  const std::string zoom = Zoom();
  const std::string scene =
      LatestAnalysis().has_value() ? LatestAnalysis()->scene : "Living Room";

  CameraCapture cap{id_buf, mode, flash, timer_sec, zoom, scene, path_buf, ""};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO captures(id, seq, mode, flash, timer_sec, zoom, "
            "scene_tag, file_path) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, cap.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, next_seq);
    sqlite3_bind_text(stmt, 3, cap.mode.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, cap.flash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 5, cap.timer_sec);
    sqlite3_bind_text(stmt, 6, cap.zoom.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, cap.scene_tag.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, cap.file_path.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return false;
    if (!UpsertKv(s, "camera.capture_seq", std::to_string(next_seq))) {
      return false;
    }
    if (store_.GetValue("camera.view").value_or("closed") == "closed") {
      if (!UpsertKv(s, "camera.view", "fullscreen")) return false;
    }
    return InsertActionLog(s, "TakePhoto", cap.id + " (" + cap.mode + ")");
  });
  if (!ok) {
    return {false, "rejected: failed to persist captured photo"};
  }
  if (out_capture) {
    *out_capture = std::move(cap);
  }
  return {true, ""};
}

ActionResult CameraModel::AnalyzeView(SceneAnalysis* out_analysis) {
  std::string reason;
  if (!CanOperate(reason)) {
    return {false, reason};
  }
  const std::string mode = Mode();
  const std::string zoom = Zoom();
  SceneAnalysis a;
  if (mode == "Portrait") {
    a.scene = "Indoor Subject Portrait";
    a.objects = "Person (Centered), Sofa, Warm Lamp";
    a.lighting = "Soft Key Light (74%)";
    a.suggestion =
        "Natural depth active at " + zoom + "; hold steady for capture";
  } else if (mode == "Night") {
    a.scene = "Evening Ambient Room";
    a.objects = "Window Skyline, Floor Lamp, Coffee Table";
    a.lighting = "Low Light (28%)";
    a.suggestion = "Night multi-frame active; timer 3s recommended";
  } else {
    a.scene = "Modern Living Room";
    a.objects = "Sofa, TV Console, Indoor Plant, Bookshelf";
    a.lighting = "Balanced Daylight (71%)";
    a.suggestion = "Horizon level; framing optimal at " + zoom;
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO scene_analyses(scene, objects, lighting, suggestion) "
            "VALUES (?1, ?2, ?3, ?4);",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, a.scene.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, a.objects.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, a.lighting.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, a.suggestion.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return false;
    return InsertActionLog(s, "AnalyzeView", a.scene + " · " + a.lighting);
  });
  if (!ok) {
    return {false, "rejected: failed to persist scene analysis"};
  }
  if (out_analysis) {
    *out_analysis = std::move(a);
  }
  return {true, ""};
}

int CameraModel::CaptureCount() const {
  sqlite3* db = store_.Handle();
  if (!db) return 0;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM captures;", -1, &stmt,
                         nullptr) != SQLITE_OK) {
    return 0;
  }
  int cnt = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  return cnt;
}

std::vector<CameraCapture> CameraModel::RecentCaptures(int limit) const {
  std::vector<CameraCapture> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, mode, flash, timer_sec, zoom, scene_tag, file_path, "
          "captured_at FROM captures ORDER BY seq DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), sqlite3_column_int(stmt, 3),
                   ReadColText(stmt, 4), ReadColText(stmt, 5),
                   ReadColText(stmt, 6), ReadColText(stmt, 7)});
  }
  sqlite3_finalize(stmt);
  return out;
}

int CameraModel::AnalysisCount() const {
  sqlite3* db = store_.Handle();
  if (!db) return 0;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM scene_analyses;", -1, &stmt,
                         nullptr) != SQLITE_OK) {
    return 0;
  }
  int cnt = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  return cnt;
}

std::optional<SceneAnalysis> CameraModel::LatestAnalysis() const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT scene, objects, lighting, suggestion, analyzed_at "
          "FROM scene_analyses ORDER BY id DESC LIMIT 1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  std::optional<SceneAnalysis> out;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    out = SceneAnalysis{ReadColText(stmt, 0), ReadColText(stmt, 1),
                        ReadColText(stmt, 2), ReadColText(stmt, 3),
                        ReadColText(stmt, 4)};
  }
  sqlite3_finalize(stmt);
  return out;
}

bool CameraModel::RecordAction(const std::string& action_name,
                               const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertActionLog(s, action_name, detail);
  });
}

std::string CameraModel::LastAction() const {
  return store_.GetValue("camera.last_action").value_or("ready");
}

std::string CameraModel::LastDetail() const {
  return store_.GetValue("camera.last_detail").value_or("Camera ready");
}

int CameraModel::ActionCount() const {
  const auto val = store_.GetValue("camera.action_count");
  if (!val.has_value() || val->empty()) {
    return 0;
  }
  return std::atoi(val->c_str());
}

std::vector<ActionLogEntry> CameraModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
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

}  // namespace camera_domain
