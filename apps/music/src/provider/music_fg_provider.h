#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplMusic.h"
#include "model/music_model.h"

namespace music_domain {

class MusicFgActionService final : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase {
 public:
  MusicFgActionService(std::string sender, std::string instance,
                          MusicModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmusic::stub::TizenActionMusic::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmusic::TizenEntityStatus AddToLibrary(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus AddToPlaylist(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/, rpc_port::implmusic::TizenEntityPlaylist /*playlist*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus AddToQueue(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus Control(rpc_port::implmusic::TizenEntityPlaybackCommand /*playbackCommand*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetCurrent(std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>& /*item*/, std::optional<rpc_port::implmusic::TizenEntityStation>& /*station*/, std::optional<rpc_port::implmusic::TizenEntityPlaybackState>& /*state*/, std::optional<rpc_port::implmusic::TizenEntityPlaybackContext>& /*context*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetPlaylistTracks(rpc_port::implmusic::TizenEntityPlaylist /*playlist*/, std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetPodcastEpisodes(rpc_port::implmusic::TizenEntityPodcastShow /*show*/, std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetQueue(std::optional<int> /*limit*/, std::optional<rpc_port::implmusic::TizenEntityQueue>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus Play(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus PlayFile(rpc_port::implmusic::TizenEntityFile /*source*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus RemoveFromLibrary(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus RemoveFromPlaylist(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/, rpc_port::implmusic::TizenEntityPlaylist /*playlist*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus RemoveFromQueue(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus Search(rpc_port::implmusic::TizenEntityUtteranceQuery /*utteranceQuery*/, std::vector<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchAlbum(rpc_port::implmusic::TizenEntityMusicQuery /*musicQuery*/, std::vector<rpc_port::implmusic::TizenEntityAlbum>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchAndPlay(rpc_port::implmusic::TizenEntityUtteranceQuery /*query*/, std::optional<std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable>>& /*item*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchArtist(rpc_port::implmusic::TizenEntityMusicQuery /*musicQuery*/, std::vector<rpc_port::implmusic::TizenEntityArtist>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPlaylist(rpc_port::implmusic::TizenEntityMusicQuery /*musicQuery*/, std::vector<rpc_port::implmusic::TizenEntityPlaylist>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPodcast(rpc_port::implmusic::TizenEntityPodcastQuery /*podcastQuery*/, std::vector<rpc_port::implmusic::TizenEntityPodcastShow>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchPodcastEpisode(rpc_port::implmusic::TizenEntityPodcastQuery /*podcastQuery*/, std::vector<rpc_port::implmusic::TizenEntityPodcastEpisode>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchStation(rpc_port::implmusic::TizenEntityMusicQuery /*musicQuery*/, std::vector<rpc_port::implmusic::TizenEntityStation>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SearchTrack(rpc_port::implmusic::TizenEntityMusicQuery /*musicQuery*/, std::vector<rpc_port::implmusic::TizenEntityTrack>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SetAffinity(std::unique_ptr<rpc_port::implmusic::TizenEntityPlayable> /*item*/, std::string /*affinity*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus SetState(rpc_port::implmusic::TizenEntityPlaybackSetting /*playbackSetting*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus StartStation(rpc_port::implmusic::TizenEntityStation /*station*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }
  rpc_port::implmusic::TizenEntityStatus GetRecentlyPlayed(std::optional<int> /*limit*/, std::vector<rpc_port::implmusic::TizenEntityTrack>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.music.service"};
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MusicFgFactory final : public rpc_port::implmusic::stub::TizenActionMusic::ServiceBase::Factory {
 public:
  explicit MusicFgFactory(MusicModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implmusic::stub::TizenActionMusic::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<MusicFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MusicModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace music_domain
