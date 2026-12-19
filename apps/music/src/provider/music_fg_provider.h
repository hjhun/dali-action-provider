#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplMusic.h"
#include "model/music_model.h"

namespace music_domain {

inline rpc_port::implmusic::TizenEntityTrack ToTidlTrack(const TrackItem& t) {
  rpc_port::implmusic::TizenEntityTrack out;
  out.SetId(t.id);
  out.SetTitle(t.title);
  out.SetArtists(t.artists);
  if (!t.album_title.empty()) {
    rpc_port::implmusic::TizenEntityAlbum alb;
    alb.SetId(t.album_id);
    alb.SetTitle(t.album_title);
    alb.SetArtists(t.artists);
    out.SetAlbum(alb);
  }
  if (t.running_time_sec > 0) out.SetRunningTime(t.running_time_sec);
  out.SetGenres(t.genres);
  if (t.track_number > 0) out.SetTrackNumber(t.track_number);
  if (!t.file_path.empty()) {
    rpc_port::implmusic::TizenEntityFile f;
    f.SetPath(t.file_path);
    f.SetStorageType(t.storage_type);
    out.SetFile(f);
  }
  out.SetAffinity(t.affinity);
  if (!t.last_played_at.empty()) out.SetLastPlayedAt(t.last_played_at);
  return out;
}

inline rpc_port::implmusic::TizenEntityAlbum ToTidlAlbum(const AlbumItem& a) {
  rpc_port::implmusic::TizenEntityAlbum out;
  out.SetId(a.id);
  out.SetTitle(a.title);
  out.SetArtists(a.artists);
  if (!a.release_date.empty()) out.SetReleaseDate(a.release_date);
  out.SetAffinity(a.affinity);
  out.SetTrackCount(a.track_count);
  return out;
}

inline rpc_port::implmusic::TizenEntityArtist ToTidlArtist(
    const ArtistItem& a) {
  rpc_port::implmusic::TizenEntityArtist out;
  out.SetId(a.id);
  out.SetName(a.name);
  out.SetGenres(a.genres);
  return out;
}

inline rpc_port::implmusic::TizenEntityPlaylist ToTidlPlaylist(
    const PlaylistItem& p) {
  rpc_port::implmusic::TizenEntityPlaylist out;
  out.SetId(p.id);
  out.SetTitle(p.title);
  out.SetOwner(p.owner);
  out.SetAffinity(p.affinity);
  out.SetTrackCount(p.track_count);
  return out;
}

inline rpc_port::implmusic::TizenEntityStation ToTidlStation(
    const StationItem& s) {
  rpc_port::implmusic::TizenEntityStation out;
  out.SetId(s.id);
  out.SetName(s.name);
  if (!s.is_live && !s.seed.empty()) {
    out.SetSeed(s.seed);
    out.SetSeedType(s.seed_type);
  }
  out.SetIsLive(s.is_live);
  return out;
}

inline rpc_port::implmusic::TizenEntityPodcastShow ToTidlPodcastShow(
    const PodcastShowItem& p) {
  rpc_port::implmusic::TizenEntityPodcastShow out;
  out.SetId(p.id);
  out.SetTitle(p.title);
  out.SetPublisher(p.publisher);
  out.SetSynopsis(p.synopsis);
  out.SetGenres(p.genres);
  out.SetEpisodeCount(p.episode_count);
  return out;
}

inline rpc_port::implmusic::TizenEntityPodcastEpisode ToTidlPodcastEpisode(
    const PodcastEpisodeItem& e) {
  rpc_port::implmusic::TizenEntityPodcastEpisode out;
  out.SetId(e.id);
  out.SetTitle(e.title);
  out.SetSynopsis(e.synopsis);
  out.SetReleaseDate(e.release_date);
  out.SetRunningTime(e.running_time_sec);
  out.SetPlayState(e.play_state);
  if (e.play_state == "in_progress") {
    out.SetResumePosition(e.resume_position_sec);
  }
  return out;
}

inline rpc_port::implmusic::TizenEntityPlaybackState ToTidlState(
    const PlaybackState& st) {
  rpc_port::implmusic::TizenEntityPlaybackState out;
  out.SetStatus(st.status);
  out.SetPosition(st.position_sec);
  out.SetShuffle(st.shuffle);
  out.SetRepeat(st.repeat);
  out.SetSpeed(st.speed);
  out.SetPlaybackMode(st.playback_mode);
  return out;
}

class MusicFgActionService final
    : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase {
 public:
  MusicFgActionService(std::string sender, std::string instance,
                       MusicModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmusic::stub::TizenActionMusic::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmusic::TizenEntityStatus AddToLibrary(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus AddToPlaylist(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>,
      rpc_port::implmusic::TizenEntityPlaylist) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus AddToQueue(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus Control(
      rpc_port::implmusic::TizenEntityPlaybackCommand) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetCurrent(
      std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&,
      std::optional<rpc_port::implmusic::TizenEntityStation>&,
      std::optional<rpc_port::implmusic::TizenEntityPlaybackState>&,
      std::optional<rpc_port::implmusic::TizenEntityPlaybackContext>&)
      override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetPlaylistTracks(
      rpc_port::implmusic::TizenEntityPlaylist,
      std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetPodcastEpisodes(
      rpc_port::implmusic::TizenEntityPodcastShow,
      std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetQueue(
      std::optional<int>,
      std::optional<rpc_port::implmusic::TizenEntityQueue>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }

  rpc_port::implmusic::TizenEntityStatus Play(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: playable item missing"};
    const auto res =
        model_.PlayTrack(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("Play");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus PlayFile(
      rpc_port::implmusic::TizenEntityFile source) override {
    const auto res = model_.PlayFile(source.GetPath(), source.GetStorageType());
    if (on_change_) on_change_("PlayFile");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus RemoveFromLibrary(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus RemoveFromPlaylist(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>,
      rpc_port::implmusic::TizenEntityPlaylist) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus RemoveFromQueue(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus Search(
      rpc_port::implmusic::TizenEntityUtteranceQuery,
      std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchAlbum(
      rpc_port::implmusic::TizenEntityMusicQuery,
      std::vector<rpc_port::implmusic::TizenEntityAlbum>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }

  rpc_port::implmusic::TizenEntityStatus SearchAndPlay(
      rpc_port::implmusic::TizenEntityUtteranceQuery query,
      std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&
          item) override {
    TrackItem played;
    const auto res = model_.SearchAndPlay(query.GetUtterance(), &played);
    if (res.success) {
      item = std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
          ToTidlTrack(played));
    }
    if (on_change_) on_change_("SearchAndPlay");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus SearchArtist(
      rpc_port::implmusic::TizenEntityMusicQuery,
      std::vector<rpc_port::implmusic::TizenEntityArtist>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPlaylist(
      rpc_port::implmusic::TizenEntityMusicQuery,
      std::vector<rpc_port::implmusic::TizenEntityPlaylist>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPodcast(
      rpc_port::implmusic::TizenEntityPodcastQuery,
      std::vector<rpc_port::implmusic::TizenEntityPodcastShow>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPodcastEpisode(
      rpc_port::implmusic::TizenEntityPodcastQuery,
      std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchStation(
      rpc_port::implmusic::TizenEntityMusicQuery,
      std::vector<rpc_port::implmusic::TizenEntityStation>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchTrack(
      rpc_port::implmusic::TizenEntityMusicQuery,
      std::vector<rpc_port::implmusic::TizenEntityTrack>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SetAffinity(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>,
      std::string) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SetState(
      rpc_port::implmusic::TizenEntityPlaybackSetting) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }

  rpc_port::implmusic::TizenEntityStatus StartStation(
      rpc_port::implmusic::TizenEntityStation station) override {
    StationItem s;
    s.id = station.GetId().value_or("STN-001");
    s.name = station.GetName();
    s.seed = station.GetSeed().value_or("");
    s.seed_type = station.GetSeedType().value_or("genre");
    s.is_live = station.GetIsLive();
    const auto res = model_.StartStation(s);
    if (on_change_) on_change_("StartStation");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus GetRecentlyPlayed(
      std::optional<int>,
      std::vector<rpc_port::implmusic::TizenEntityTrack>&) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MusicFgFactory final
    : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase::Factory {
 public:
  explicit MusicFgFactory(
      MusicModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implmusic::stub::TizenActionMusic::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<MusicFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace music_domain
