#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace camera_domain {

struct CameraStatus {
  std::string power;                   // "on" | "off"
  std::optional<std::string> shutter;  // "open" | "closed" (absent if detached)
  bool attached = true;
  std::string view;  // "closed" | "floating" | "fullscreen"
};

struct CameraCapture {
  std::string id;
  std::string mode;   // Photo, Video, Portrait, Night, Pro
  std::string flash;  // off, auto, on
  int timer_sec = 0;  // 0, 3, 5, 10
  std::string zoom;   // 0.6x, 1x, 2x, 3x
  std::string scene_tag;
  std::string file_path;
  std::string captured_at;
};

struct SceneAnalysis {
  std::string scene;
  std::string objects;
  std::string lighting;
  std::string suggestion;
  std::string analyzed_at;
};

struct ActionResult {
  bool success = false;
  std::string reason;
};

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for Camera (UI + Service).
class CameraModel {
 public:
  explicit CameraModel(action_common::StateStore& store);

  bool EnsureSeeded();

  CameraStatus GetStatus() const;
  bool SetPower(const std::string& power);
  bool SetShutter(const std::string& shutter);
  bool SetAttached(bool attached);
  bool SetView(const std::string& view);

  // Camera viewfinder settings.
  std::string Mode() const;
  std::string Flash() const;
  int TimerSec() const;
  std::string Zoom() const;
  bool SetMode(const std::string& mode);
  bool SetFlash(const std::string& flash);
  bool SetTimerSec(int timer_sec);
  bool SetZoom(const std::string& zoom);

  // Core TIDL actions.
  ActionResult TakePhoto(CameraCapture* out_capture = nullptr);
  ActionResult AnalyzeView(SceneAnalysis* out_analysis = nullptr);

  int CaptureCount() const;
  std::vector<CameraCapture> RecentCaptures(int limit = 6) const;
  int AnalysisCount() const;
  std::optional<SceneAnalysis> LatestAnalysis() const;

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  bool CanOperate(std::string& reason_out) const;
  bool UpsertKv(action_common::StateStore& s, const char* key,
                const std::string& val);
  bool InsertActionLog(action_common::StateStore& s,
                       const std::string& action_name,
                       const std::string& detail);

  action_common::StateStore& store_;
};

}  // namespace camera_domain
