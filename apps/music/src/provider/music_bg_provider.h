#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplMusic.h"
#include "model/music_model.h"
#include "provider/music_fg_provider.h"

namespace music_domain {

class MusicBgActionService final
    : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase {
 public:
  MusicBgActionService(std::string sender, std::string instance,
                       MusicModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmusic::stub::TizenActionMusic::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmusic::TizenEntityStatus AddToLibrary(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res =
        model_.AddToLibrary(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("AddToLibrary");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus AddToPlaylist(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item,
      rpc_port::implmusic::TizenEntityPlaylist playlist) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res = model_.AddToPlaylist(
        item->GetId().value_or(""), item->GetTitle(),
        playlist.GetId().value_or(""), playlist.GetTitle());
    if (on_change_) on_change_("AddToPlaylist");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus AddToQueue(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res =
        model_.AddToQueue(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("AddToQueue");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus Control(
      rpc_port::implmusic::TizenEntityPlaybackCommand playbackCommand)
      override {
    const auto res = model_.Control(playbackCommand.GetOperation(),
                                    playbackCommand.GetOffset(),
                                    playbackCommand.GetPosition());
    if (on_change_) on_change_("Control");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus GetCurrent(
      std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&
          item,
      std::optional<rpc_port::implmusic::TizenEntityStation>& station,
      std::optional<rpc_port::implmusic::TizenEntityPlaybackState>& state,
      std::optional<rpc_port::implmusic::TizenEntityPlaybackContext>& context)
      override {
    const auto st = model_.GetPlaybackState();
    if (auto tr = model_.GetCurrentTrack()) {
      item = std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
          ToTidlTrack(*tr));
      station.reset();
    } else if (auto sn = model_.GetCurrentStation()) {
      item.reset();
      station = ToTidlStation(*sn);
    }
    state = ToTidlState(st);
    rpc_port::implmusic::TizenEntityPlaybackContext ctx;
    ctx.SetContextType(st.context_type);
    ctx.SetTitle(st.context_title);
    context = ctx;
    model_.RecordAction("GetCurrent", st.current_id);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus GetPlaylistTracks(
      rpc_port::implmusic::TizenEntityPlaylist playlist,
      std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&
          result) override {
    result.clear();
    const std::string key = playlist.GetId().value_or(playlist.GetTitle());
    for (const auto& t : model_.GetPlaylistTracks(key)) {
      result.push_back(std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
          ToTidlTrack(t)));
    }
    model_.RecordAction("GetPlaylistTracks", playlist.GetTitle());
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus GetPodcastEpisodes(
      rpc_port::implmusic::TizenEntityPodcastShow show,
      std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>& result)
      override {
    result.clear();
    const std::string key = show.GetId().value_or(show.GetTitle());
    for (const auto& ep : model_.GetPodcastEpisodes(key)) {
      result.push_back(ToTidlPodcastEpisode(ep));
    }
    model_.RecordAction("GetPodcastEpisodes", show.GetTitle());
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus GetQueue(
      std::optional<int> limit,
      std::optional<rpc_port::implmusic::TizenEntityQueue>& result) override {
    rpc_port::implmusic::TizenEntityQueue q;
    std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>
        items;
    for (const auto& t : model_.GetQueue(limit.value_or(50))) {
      items.push_back(std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
          ToTidlTrack(t)));
    }
    q.SetItems(std::move(items));
    if (auto cur = model_.GetCurrentTrack()) {
      std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>
          c = std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
              ToTidlTrack(*cur));
      q.SetCurrent(std::move(c));
    }
    result = std::move(q);
    model_.RecordAction("GetQueue", "ok");
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus Play(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.music"};
  }
  rpc_port::implmusic::TizenEntityStatus PlayFile(
      rpc_port::implmusic::TizenEntityFile) override {
    return {false, "Handled by org.tizen.dali.music"};
  }

  rpc_port::implmusic::TizenEntityStatus RemoveFromLibrary(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res =
        model_.RemoveFromLibrary(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("RemoveFromLibrary");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus RemoveFromPlaylist(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item,
      rpc_port::implmusic::TizenEntityPlaylist playlist) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res = model_.RemoveFromPlaylist(
        item->GetId().value_or(""), item->GetTitle(),
        playlist.GetId().value_or(""), playlist.GetTitle());
    if (on_change_) on_change_("RemoveFromPlaylist");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus RemoveFromQueue(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res =
        model_.RemoveFromQueue(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("RemoveFromQueue");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus Search(
      rpc_port::implmusic::TizenEntityUtteranceQuery utteranceQuery,
      std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&
          result) override {
    result.clear();
    for (const auto& t :
         model_.SearchTracks(utteranceQuery.GetUtterance(), "", "", false,
                             utteranceQuery.GetLimit().value_or(20))) {
      result.push_back(std::make_unique<rpc_port::implmusic::TizenEntityTrack>(
          ToTidlTrack(t)));
    }
    model_.RecordAction("Search", utteranceQuery.GetUtterance());
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchAlbum(
      rpc_port::implmusic::TizenEntityMusicQuery musicQuery,
      std::vector<rpc_port::implmusic::TizenEntityAlbum>& result) override {
    result.clear();
    const std::string kw =
        musicQuery.GetAlbum().value_or(musicQuery.GetKeyword().value_or(""));
    for (const auto& a :
         model_.SearchAlbums(kw, musicQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlAlbum(a));
    }
    model_.RecordAction("SearchAlbum", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchAndPlay(
      rpc_port::implmusic::TizenEntityUtteranceQuery,
      std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.music"};
  }

  rpc_port::implmusic::TizenEntityStatus SearchArtist(
      rpc_port::implmusic::TizenEntityMusicQuery musicQuery,
      std::vector<rpc_port::implmusic::TizenEntityArtist>& result) override {
    result.clear();
    const std::string kw =
        musicQuery.GetArtist().value_or(musicQuery.GetKeyword().value_or(""));
    for (const auto& a :
         model_.SearchArtists(kw, musicQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlArtist(a));
    }
    model_.RecordAction("SearchArtist", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchPlaylist(
      rpc_port::implmusic::TizenEntityMusicQuery musicQuery,
      std::vector<rpc_port::implmusic::TizenEntityPlaylist>& result) override {
    result.clear();
    const std::string kw =
        musicQuery.GetTitle().value_or(musicQuery.GetKeyword().value_or(""));
    for (const auto& p :
         model_.SearchPlaylists(kw, musicQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlPlaylist(p));
    }
    model_.RecordAction("SearchPlaylist", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchPodcast(
      rpc_port::implmusic::TizenEntityPodcastQuery podcastQuery,
      std::vector<rpc_port::implmusic::TizenEntityPodcastShow>& result)
      override {
    result.clear();
    const std::string kw = podcastQuery.GetKeyword().value_or("");
    for (const auto& p :
         model_.SearchPodcasts(kw, podcastQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlPodcastShow(p));
    }
    model_.RecordAction("SearchPodcast", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchPodcastEpisode(
      rpc_port::implmusic::TizenEntityPodcastQuery podcastQuery,
      std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>& result)
      override {
    result.clear();
    const std::string kw = podcastQuery.GetKeyword().value_or("");
    for (const auto& ep : model_.SearchPodcastEpisodes(
             kw, podcastQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlPodcastEpisode(ep));
    }
    model_.RecordAction("SearchPodcastEpisode", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchStation(
      rpc_port::implmusic::TizenEntityMusicQuery musicQuery,
      std::vector<rpc_port::implmusic::TizenEntityStation>& result) override {
    result.clear();
    const std::string kw =
        musicQuery.GetKeyword().value_or(musicQuery.GetGenre().value_or(""));
    for (const auto& st :
         model_.SearchStations(kw, musicQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlStation(st));
    }
    model_.RecordAction("SearchStation", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SearchTrack(
      rpc_port::implmusic::TizenEntityMusicQuery musicQuery,
      std::vector<rpc_port::implmusic::TizenEntityTrack>& result) override {
    result.clear();
    const std::string kw =
        musicQuery.GetTitle().value_or(musicQuery.GetKeyword().value_or(""));
    for (const auto& t :
         model_.SearchTracks(kw, musicQuery.GetArtist().value_or(""),
                             musicQuery.GetGenre().value_or(""),
                             musicQuery.GetInLibrary().value_or(false),
                             musicQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlTrack(t));
    }
    model_.RecordAction("SearchTrack", kw);
    return {true, ""};
  }

  rpc_port::implmusic::TizenEntityStatus SetAffinity(
      std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> item,
      std::string affinity) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res = model_.SetAffinity(item->GetId().value_or(""),
                                        item->GetTitle(), affinity);
    if (on_change_) on_change_("SetAffinity");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus SetState(
      rpc_port::implmusic::TizenEntityPlaybackSetting playbackSetting)
      override {
    const auto res = model_.SetPlaybackState(playbackSetting.GetShuffle(),
                                             playbackSetting.GetRepeat(),
                                             playbackSetting.GetSpeed());
    if (on_change_) on_change_("SetState");
    return {res.success, res.reason};
  }

  rpc_port::implmusic::TizenEntityStatus StartStation(
      rpc_port::implmusic::TizenEntityStation) override {
    return {false, "Handled by org.tizen.dali.music"};
  }

  rpc_port::implmusic::TizenEntityStatus GetRecentlyPlayed(
      std::optional<int> limit,
      std::vector<rpc_port::implmusic::TizenEntityTrack>& result) override {
    result.clear();
    for (const auto& t : model_.RecentlyPlayed(limit.value_or(10))) {
      result.push_back(ToTidlTrack(t));
    }
    model_.RecordAction("GetRecentlyPlayed",
                        std::to_string(result.size()) + " track(s)");
    return {true, ""};
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MusicBgFactory final
    : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase::Factory {
 public:
  explicit MusicBgFactory(
      MusicModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implmusic::stub::TizenActionMusic::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<MusicBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace music_domain
