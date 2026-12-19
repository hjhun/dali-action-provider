#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace music_domain {

struct TrackItem {
  std::string id;
  std::string title;
  std::vector<std::string> artists;
  std::string album_id;
  std::string album_title;
  int running_time_sec = 210;
  std::vector<std::string> genres;
  int track_number = 1;
  std::string file_path;
  std::string storage_type = "internal";
  std::string affinity = "unset";  // liked, disliked, unset
  bool in_library = true;
  std::string last_played_at;
  uint32_t accent_hex = 0x1D4ED8;
};

struct AlbumItem {
  std::string id;
  std::string title;
  std::vector<std::string> artists;
  std::string release_date;
  std::string affinity = "unset";
  int track_count = 0;
};

struct ArtistItem {
  std::string id;
  std::string name;
  std::vector<std::string> genres;
};

struct PlaylistItem {
  std::string id;
  std::string title;
  std::string owner = "Me";
  std::string affinity = "unset";
  int track_count = 0;
};

struct StationItem {
  std::string id;
  std::string name;
  std::string seed;
  std::string seed_type = "genre";  // artist, track, album, genre
  bool is_live = false;
};

struct PodcastShowItem {
  std::string id;
  std::string title;
  std::string publisher;
  std::string synopsis;
  std::vector<std::string> genres;
  int episode_count = 0;
  bool in_library = true;
};

struct PodcastEpisodeItem {
  std::string id;
  std::string show_id;
  std::string title;
  std::string synopsis;
  std::string release_date;
  int running_time_sec = 1800;
  std::string play_state = "unplayed";  // unplayed, in_progress, played
  int resume_position_sec = 0;
};

struct PlaybackState {
  std::string current_type = "track";  // track, station, podcast_episode
  std::string current_id = "TRK-001";
  std::string context_type = "playlist";  // playlist, album, artist, show
  std::string context_title = "Evening Focus";
  std::string status = "playing";  // playing, paused, stopped
  int position_sec = 72;
  std::string shuffle = "off";  // on, off
  std::string repeat = "all";   // off, one, all
  std::string speed = "1.0";
  std::string playback_mode = "audio";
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

// Shared SQLite WAL domain store for Samsung Music (UI + Service).
class MusicModel {
 public:
  explicit MusicModel(action_common::StateStore& store);

  bool EnsureSeeded();

  PlaybackState GetPlaybackState() const;
  std::optional<TrackItem> GetCurrentTrack() const;
  std::optional<StationItem> GetCurrentStation() const;

  std::optional<TrackItem> FindTrack(const std::string& id,
                                     const std::string& title = "") const;
  std::optional<PlaylistItem> FindPlaylist(const std::string& id,
                                           const std::string& title = "") const;
  std::optional<PodcastShowItem> FindPodcastShow(
      const std::string& id, const std::string& title = "") const;

  std::vector<TrackItem> ListTracks(bool library_only = false) const;
  std::vector<TrackItem> RecentlyPlayed(int limit = 10) const;
  std::vector<AlbumItem> ListAlbums() const;
  std::vector<ArtistItem> ListArtists() const;
  std::vector<PlaylistItem> ListPlaylists() const;
  std::vector<TrackItem> GetPlaylistTracks(
      const std::string& playlist_id_or_title) const;
  std::vector<TrackItem> GetQueue(int limit = 50) const;
  std::vector<StationItem> ListStations() const;
  std::vector<PodcastShowItem> ListPodcasts() const;
  std::vector<PodcastEpisodeItem> GetPodcastEpisodes(
      const std::string& show_id_or_title) const;

  std::vector<TrackItem> SearchTracks(const std::string& keyword,
                                      const std::string& artist = "",
                                      const std::string& genre = "",
                                      bool library_only = false,
                                      int limit = 20) const;
  std::vector<AlbumItem> SearchAlbums(const std::string& keyword,
                                      int limit = 20) const;
  std::vector<ArtistItem> SearchArtists(const std::string& keyword,
                                        int limit = 20) const;
  std::vector<PlaylistItem> SearchPlaylists(const std::string& keyword,
                                            int limit = 20) const;
  std::vector<StationItem> SearchStations(const std::string& keyword,
                                          int limit = 20) const;
  std::vector<PodcastShowItem> SearchPodcasts(const std::string& keyword,
                                              int limit = 20) const;
  std::vector<PodcastEpisodeItem> SearchPodcastEpisodes(
      const std::string& keyword, int limit = 20) const;

  // FG Actions
  ActionResult PlayTrack(const std::string& id, const std::string& title);
  ActionResult PlayFile(const std::string& path,
                        const std::string& storage_type = "internal");
  ActionResult SearchAndPlay(const std::string& utterance,
                             TrackItem* out_track = nullptr);
  ActionResult StartStation(const StationItem& station);

  // BG Actions
  ActionResult Control(const std::string& operation,
                       std::optional<int> offset = std::nullopt,
                       std::optional<int> position = std::nullopt);
  ActionResult SetPlaybackState(const std::optional<std::string>& shuffle,
                                const std::optional<std::string>& repeat,
                                const std::optional<std::string>& speed);
  ActionResult SetAffinity(const std::string& id, const std::string& title,
                           const std::string& affinity);
  ActionResult AddToLibrary(const std::string& id, const std::string& title);
  ActionResult RemoveFromLibrary(const std::string& id,
                                 const std::string& title);
  ActionResult AddToPlaylist(const std::string& track_id,
                             const std::string& track_title,
                             const std::string& playlist_id,
                             const std::string& playlist_title);
  ActionResult RemoveFromPlaylist(const std::string& track_id,
                                  const std::string& track_title,
                                  const std::string& playlist_id,
                                  const std::string& playlist_title);
  ActionResult AddToQueue(const std::string& id, const std::string& title);
  ActionResult RemoveFromQueue(const std::string& id, const std::string& title);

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
  bool UpsertTrack(action_common::StateStore& s, const TrackItem& t);

  action_common::StateStore& store_;
};

}  // namespace music_domain
