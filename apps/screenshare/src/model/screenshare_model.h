#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace screenshare_domain {

struct ActionStatus {
  bool success = false;
  std::string reason;
};

struct CastSession {
  bool active = false;
  std::string id;
  std::string protocol;  // airplay | googlecast | miracast | dex | remote_pc
  std::string mode;      // "" (idle) | mirroring | media_cast
  std::string sender_name;
  std::string resolution;  // e.g. "3840x2160 @ 60Hz"
  std::string state;       // playing | paused | mirroring | stopped
  std::string media_title;
  int position_sec = 0;
  int duration_sec = 0;
  int track_index = 1;
  int track_count = 3;
  std::string signal_quality;  // e.g. "Excellent · 5GHz Wi-Fi"
  std::vector<std::string> supported_operations;
};

struct SourcePreset {
  std::string id;
  std::string sender_name;
  std::string protocol;
  std::string mode;
  std::string resolution;
  std::string media_title;
};

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for Samsung Smart View / ScreenShare.
class ScreenshareModel {
 public:
  explicit ScreenshareModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::optional<CastSession> GetActiveSession() const;
  CastSession GetSessionSnapshot() const;
  std::vector<SourcePreset> Presets() const;

  ActionStatus ConnectPreset(const std::string& preset_id);
  ActionStatus SetMode(const std::string& mode);
  ActionStatus Control(const std::string& operation,
                       std::optional<int> offset = std::nullopt,
                       std::optional<int> position = std::nullopt);
  ActionStatus Stop();

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 8) const;

 private:
  bool SaveSession(const CastSession& session);
  std::vector<std::string> ComputeSupportedOps(const CastSession& s) const;

  action_common::StateStore& store_;
};

}  // namespace screenshare_domain
