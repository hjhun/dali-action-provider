#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplVideo.h"
#include "model/video_model.h"

namespace video_domain {

class VideoFgActionService final : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase {
 public:
  VideoFgActionService(std::string sender, std::string instance,
                          VideoModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implvideo::stub::TizenActionVideo::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implvideo::TizenEntityStatus AddToWatchlist(std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus Control(rpc_port::implvideo::TizenEntityPlaybackCommand /*PlaybackCommand*/, std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>> /*content*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus GetCurrent(std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>& /*item*/, std::optional<rpc_port::implvideo::TizenEntityPlaybackState>& /*state*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus GetDetails(std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> /*item*/, std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus GetSeriesEpisodes(rpc_port::implvideo::TizenEntitySeries /*series*/, std::vector<rpc_port::implvideo::TizenEntityEpisode>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus GetWatchlist(std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus Play(std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus PlayFile(rpc_port::implvideo::TizenEntityFile /*target*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus RemoveFromWatchlist(std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> /*item*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus Search(rpc_port::implvideo::TizenEntityUtteranceQuery /*utteranceQuery*/, std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus SearchAndPlay(rpc_port::implvideo::TizenEntityUtteranceQuery /*query*/, std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>& /*item*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus SearchContent(rpc_port::implvideo::TizenEntityContentQuery /*contentQuery*/, std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus SearchSeries(rpc_port::implvideo::TizenEntityContentQuery /*contentQuery*/, std::vector<rpc_port::implvideo::TizenEntitySeries>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus SetState(rpc_port::implvideo::TizenEntityPlaybackSetting /*playbackSetting*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }
  rpc_port::implvideo::TizenEntityStatus SetSubtitle(bool /*enabled*/, std::optional<std::string> /*language*/) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class VideoFgFactory final : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase::Factory {
 public:
  explicit VideoFgFactory(VideoModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implvideo::stub::TizenActionVideo::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<VideoFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace video_domain
