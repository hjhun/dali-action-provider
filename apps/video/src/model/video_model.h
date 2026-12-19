#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace video_domain {

struct VideoItem {
  std::string id;
  std::string title;
  std::string content_type = "movie";  // movie, episode, clip, other
  std::string source_type = "vod";     // local, vod, live
  std::string file_path;
  std::string storage_type = "internal";
  int running_time_sec = 0;
  std::vector<std::string> genres;
  std::string age_rating;
  std::string release_date;
  double score = 0.0;
  std::string synopsis;
  std::vector<std::string> cast;
  std::vector<std::string> director;
  std::vector<std::string> writer;
  std::string price_type = "subscription";  // free, subscription, rent, buy
  std::string series_id;
  int season_number = 0;
  int episode_number = 0;
  std::string provider = "tvplus";
  bool in_watchlist = false;
  uint32_t accent_hex = 0x1E3A5F;
};

struct SeriesItem {
  std::string id;
  std::string title;
  std::vector<std::string> genres;
  std::vector<std::string> cast;
  std::vector<std::string> director;
  std::vector<std::string> writer;
  std::string age_rating;
  std::string release_date;
  double score = 0.0;
  std::string synopsis;
  int season_count = 1;
  int episode_count = 0;
  std::string price_type = "subscription";
  bool in_watchlist = false;
  uint32_t accent_hex = 0x264653;
};

struct PlaybackState {
  std::string current_id;
  std::string status = "paused";  // playing, paused, stopped
  int position_sec = 0;
  std::string shuffle = "off";  // on, off
  std::string repeat = "off";   // off, one, all
  std::string speed = "1.0";    // 0.25..2.0
  std::string playback_mode = "video";
  bool subtitle_enabled = true;
  std::string subtitle_lang = "en";
};

struct EpgEntry {
  std::string channel;
  std::string service_name;
  std::string title;
  int64_t utc_start_time = 0;
  std::string iso_start_time;
  int duration_seconds = 3600;
  std::string genre;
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

// Shared SQLite WAL domain store for Video (UI + Service + 4 Plugins).
class VideoModel {
 public:
  explicit VideoModel(action_common::StateStore& store);

  bool EnsureSeeded();

  PlaybackState GetPlaybackState() const;
  std::optional<VideoItem> GetCurrentVideo() const;
  std::optional<VideoItem> FindVideo(const std::string& id,
                                     const std::string& title = "") const;
  std::optional<SeriesItem> FindSeries(const std::string& id,
                                       const std::string& title = "") const;

  std::vector<VideoItem> ListVideos() const;
  std::vector<SeriesItem> ListSeries() const;
  std::vector<VideoItem> GetSeriesEpisodes(
      const std::string& series_id_or_title) const;
  std::vector<VideoItem> SearchVideos(const std::string& keyword,
                                      const std::string& genre = "",
                                      const std::string& source_type = "",
                                      bool watchlist_only = false,
                                      int limit = 20) const;
  std::vector<SeriesItem> SearchSeries(const std::string& keyword,
                                       const std::string& genre = "",
                                       int limit = 20) const;
  std::vector<VideoItem> WatchlistVideos() const;
  std::vector<SeriesItem> WatchlistSeries() const;

  ActionResult PlayItem(const std::string& id, const std::string& title,
                        const std::string& content_type = "movie");
  ActionResult PlayFile(const std::string& path,
                        const std::string& storage_type = "internal");
  ActionResult SearchAndPlay(const std::string& utterance,
                             VideoItem* out_item = nullptr);
  ActionResult Control(const std::string& operation,
                       std::optional<int> offset = std::nullopt,
                       std::optional<int> position = std::nullopt);
  ActionResult SetPlaybackState(const std::optional<std::string>& shuffle,
                                const std::optional<std::string>& repeat,
                                const std::optional<std::string>& speed);
  ActionResult SetSubtitle(bool enabled,
                           const std::optional<std::string>& language);

  ActionResult AddToWatchlist(const std::string& id, const std::string& title);
  ActionResult RemoveFromWatchlist(const std::string& id,
                                   const std::string& title);

  std::vector<EpgEntry> ListPrograms(const std::string& channel,
                                     std::string& resolved_channel,
                                     std::string& service_name) const;

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  bool UpsertKv(action_common::StateStore& s, const char* key,
                const std::string& val);
  bool InsertActionLog(action_common::StateStore& s,
                       const std::string& action_name,
                       const std::string& detail);
  bool UpsertVideo(action_common::StateStore& s, const VideoItem& v);
  bool UpsertSeries(action_common::StateStore& s, const SeriesItem& sr);

  action_common::StateStore& store_;
};

}  // namespace video_domain
