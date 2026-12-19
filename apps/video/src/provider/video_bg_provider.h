#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplVideo.h"
#include "model/video_model.h"
#include "provider/video_fg_provider.h"

namespace video_domain {

class VideoBgActionService final
    : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase {
 public:
  VideoBgActionService(std::string sender, std::string instance,
                       VideoModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implvideo::stub::TizenActionVideo::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implvideo::TizenEntityStatus AddToWatchlist(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res =
        model_.AddToWatchlist(item->GetId().value_or(""), item->GetTitle());
    if (on_change_) on_change_("AddToWatchlist");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus Control(
      rpc_port::implvideo::TizenEntityPlaybackCommand,
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>)
      override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus GetCurrent(
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>&,
      std::optional<rpc_port::implvideo::TizenEntityPlaybackState>&) override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus GetDetails(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> item,
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>& result)
      override {
    if (!item) return {false, "invalid: item missing"};
    const std::string id = item->GetId().value_or("");
    const std::string title = item->GetTitle();
    if (auto v = model_.FindVideo(id, title)) {
      result = ToTidlContent(*v);
      model_.RecordAction("GetDetails", v->title);
      return {true, ""};
    }
    if (auto sr = model_.FindSeries(id, title)) {
      result = std::make_unique<rpc_port::implvideo::TizenEntitySeries>(
          ToTidlSeries(*sr));
      model_.RecordAction("GetDetails", sr->title);
      return {true, ""};
    }
    return {false, "unavailable: item not found"};
  }

  rpc_port::implvideo::TizenEntityStatus GetSeriesEpisodes(
      rpc_port::implvideo::TizenEntitySeries series,
      std::vector<rpc_port::implvideo::TizenEntityEpisode>& result) override {
    result.clear();
    const std::string key = series.GetId().value_or(series.GetTitle());
    const auto sr =
        model_.FindSeries(series.GetId().value_or(""), series.GetTitle());
    const auto eps = model_.GetSeriesEpisodes(sr ? sr->id : key);
    for (const auto& ep : eps) result.push_back(ToTidlEpisode(ep, sr));
    model_.RecordAction("GetSeriesEpisodes", series.GetTitle() + " -> " +
                                                 std::to_string(eps.size()));
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus GetWatchlist(
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&
          result) override {
    result.clear();
    for (const auto& v : model_.WatchlistVideos()) {
      result.push_back(ToTidlContent(v));
    }
    for (const auto& sr : model_.WatchlistSeries()) {
      result.push_back(std::make_unique<rpc_port::implvideo::TizenEntitySeries>(
          ToTidlSeries(sr)));
    }
    model_.RecordAction("GetWatchlist",
                        std::to_string(result.size()) + " item(s)");
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus Play(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus PlayFile(
      rpc_port::implvideo::TizenEntityFile) override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus RemoveFromWatchlist(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: item missing"};
    const auto res = model_.RemoveFromWatchlist(item->GetId().value_or(""),
                                                item->GetTitle());
    if (on_change_) on_change_("RemoveFromWatchlist");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus Search(
      rpc_port::implvideo::TizenEntityUtteranceQuery utteranceQuery,
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&
          result) override {
    result.clear();
    const int limit = utteranceQuery.GetLimit().value_or(20);
    for (const auto& v : model_.SearchVideos(utteranceQuery.GetUtterance(), "",
                                             "", false, limit)) {
      result.push_back(ToTidlContent(v));
    }
    for (const auto& sr :
         model_.SearchSeries(utteranceQuery.GetUtterance(), "", limit)) {
      result.push_back(std::make_unique<rpc_port::implvideo::TizenEntitySeries>(
          ToTidlSeries(sr)));
    }
    model_.RecordAction("Search", utteranceQuery.GetUtterance());
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus SearchAndPlay(
      rpc_port::implvideo::TizenEntityUtteranceQuery,
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus SearchContent(
      rpc_port::implvideo::TizenEntityContentQuery contentQuery,
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>&
          result) override {
    result.clear();
    const std::string kw = contentQuery.GetTitle().value_or(
        contentQuery.GetKeyword().value_or(""));
    const std::string genre = contentQuery.GetGenre().value_or("");
    const std::string src = contentQuery.GetSourceType().value_or("");
    const bool wl = contentQuery.GetInWatchlist().value_or(false);
    const int limit = contentQuery.GetLimit().value_or(20);
    for (const auto& v : model_.SearchVideos(kw, genre, src, wl, limit)) {
      result.push_back(ToTidlContent(v));
    }
    model_.RecordAction("SearchContent",
                        std::to_string(result.size()) + " match(es)");
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus SearchSeries(
      rpc_port::implvideo::TizenEntityContentQuery contentQuery,
      std::vector<rpc_port::implvideo::TizenEntitySeries>& result) override {
    result.clear();
    const std::string kw = contentQuery.GetTitle().value_or(
        contentQuery.GetKeyword().value_or(""));
    const std::string genre = contentQuery.GetGenre().value_or("");
    const int limit = contentQuery.GetLimit().value_or(20);
    for (const auto& sr : model_.SearchSeries(kw, genre, limit)) {
      result.push_back(ToTidlSeries(sr));
    }
    model_.RecordAction("SearchSeries",
                        std::to_string(result.size()) + " match(es)");
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus SetState(
      rpc_port::implvideo::TizenEntityPlaybackSetting) override {
    return {false, "Handled by org.tizen.dali.video"};
  }

  rpc_port::implvideo::TizenEntityStatus SetSubtitle(
      bool, std::optional<std::string>) override {
    return {false, "Handled by org.tizen.dali.video"};
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class VideoBgFactory final
    : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase::Factory {
 public:
  explicit VideoBgFactory(
      VideoModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implvideo::stub::TizenActionVideo::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<VideoBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace video_domain
