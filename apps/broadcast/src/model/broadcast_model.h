#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace broadcast_domain {

struct ChannelItem {
  int major = 0;
  int minor = 0;
  std::string name;
  std::string service_id;
  std::string service_provider;
  int channel_source_id = 1;
  bool is_deleted = false;
};

struct BroadcastSourceItem {
  std::string source_type;  // tuner, cable, ip, satellite
  std::string detected_name;
  bool is_current = false;
};

struct ProgramItem {
  int channel_major = 0;
  int channel_minor = 0;
  std::string channel_name;
  std::string title;
  std::string start_time;
  std::string end_time;
  std::string genre;
  std::string age_rating;
  std::string description;
  bool is_live = false;
};

struct FavoriteListItem {
  int list_id = 1;
  std::string name;
  int channel_count = 0;
};

struct ReservationItem {
  std::string id;
  ChannelItem channel;
  std::string program_title;
  std::string start_time;
  std::string end_time;
  std::string repeat;  // once, daily, weekly
  std::string kind;    // viewing, recording
};

struct RecordingItem {
  std::string path;
  std::string channel_name;
  std::string program_name;
  int size_mb = 0;
  int duration_sec = 0;
  std::string start_time;
};

struct PvrState {
  bool recording = false;
  std::string recording_channel;
  bool timeshift = false;
  std::string playback_status = "live";  // live, playing, paused
  int position_sec = 0;
  std::string playing_path;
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

// Shared SQLite WAL domain store for Broadcast (UI + Service + 17 Plugins).
class BroadcastModel {
 public:
  explicit BroadcastModel(action_common::StateStore& store);

  bool EnsureSeeded();

  // Channel & Tuning
  std::optional<ChannelItem> GetCurrentChannel() const;
  std::optional<ChannelItem> FindChannel(int major, int minor,
                                         const std::string& name = "") const;
  std::vector<ChannelItem> ListChannels(bool include_deleted = false) const;
  std::vector<ChannelItem> SearchChannels(
      const std::string& name, std::optional<int> major = std::nullopt,
      std::optional<int> minor = std::nullopt, int limit = 20) const;
  std::vector<ChannelItem> GetDeletedChannels() const;

  ActionResult TuneChannel(int major, int minor, const std::string& name,
                           ChannelItem* out_channel = nullptr);
  ActionResult TunePreviousChannel(ChannelItem* out_channel = nullptr);
  ActionResult RaiseChannel(ChannelItem* out_channel = nullptr);
  ActionResult LowerChannel(ChannelItem* out_channel = nullptr);
  ActionResult DeleteChannels(const std::vector<ChannelItem>& channels);
  ActionResult RestoreDeletedChannels(const std::vector<ChannelItem>& channels);
  ActionResult RestoreAllDeletedChannels();

  // Sources
  std::vector<BroadcastSourceItem> GetSources() const;
  std::optional<BroadcastSourceItem> GetCurrentSource() const;
  ActionResult SetSource(const std::string& source_type,
                         const std::string& detected_name = "");

  // Programs (EPG)
  std::optional<ProgramItem> GetCurrentProgram() const;
  std::vector<ProgramItem> GetPrograms(std::optional<int> major = std::nullopt,
                                       std::optional<int> minor = std::nullopt,
                                       const std::string& channel_name = "",
                                       int limit = 20) const;

  // Favorites
  std::vector<FavoriteListItem> GetFavoriteLists() const;
  std::vector<ChannelItem> GetChannelsFromFavoriteList(int list_id) const;
  bool IsChannelInFavoriteList(int list_id, int major, int minor) const;
  ActionResult AddChannelToFavoriteList(int list_id, int major, int minor,
                                        const std::string& name = "");
  ActionResult RemoveChannelFromFavoriteList(int list_id, int major, int minor,
                                             const std::string& name = "");

  // Reservations
  std::vector<ReservationItem> GetReservations() const;
  ActionResult AddReservation(const ReservationItem& r,
                              ReservationItem* out_saved = nullptr);
  ActionResult CancelReservation(const std::string& id);

  // PVR
  PvrState GetPvrState() const;
  std::vector<RecordingItem> GetPvrRecordings() const;
  ActionResult StartPvrRecording(int major, int minor, const std::string& name,
                                 RecordingItem* out_rec = nullptr);
  ActionResult StopPvrRecording();
  ActionResult StartPvrTimeshift();
  ActionResult StopPvrTimeshift();
  ActionResult ControlPvr(const std::string& operation,
                          std::optional<int> offset = std::nullopt);
  ActionResult PlayPvrRecording(const std::string& path);
  ActionResult DeletePvrRecording(const std::string& path);

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  bool UpsertKv(action_common::StateStore& s, const char* key,
                const std::string& val);
  bool InsertActionLog(action_common::StateStore& s,
                       const std::string& action_name,
                       const std::string& detail);
  std::string ChannelKey(int major, int minor) const;

  action_common::StateStore& store_;
};

}  // namespace broadcast_domain
