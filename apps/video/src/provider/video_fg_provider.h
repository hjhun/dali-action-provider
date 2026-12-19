#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplVideo.h"
#include "model/video_model.h"

namespace video_domain {

inline std::unique_ptr<rpc_port::implvideo::TizenEntityContent> ToTidlContent(
    const VideoItem& v) {
  auto out = std::make_unique<rpc_port::implvideo::TizenEntityContent>();
  out->SetId(v.id);
  out->SetTitle(v.title);
  out->SetContentType(v.content_type);
  out->SetSourceType(v.source_type);
  if (!v.file_path.empty()) {
    rpc_port::implvideo::TizenEntityFile f;
    f.SetPath(v.file_path);
    f.SetStorageType(v.storage_type);
    out->SetFile(f);
  }
  if (v.running_time_sec > 0) out->SetRunningTime(v.running_time_sec);
  out->SetGenres(v.genres);
  if (!v.age_rating.empty()) out->SetAgeRating(v.age_rating);
  if (!v.release_date.empty()) out->SetReleaseDate(v.release_date);
  if (v.score > 0.0) out->SetScore(v.score);
  if (!v.synopsis.empty()) out->SetSynopsis(v.synopsis);
  out->SetCast(v.cast);
  out->SetDirector(v.director);
  out->SetWriter(v.writer);
  rpc_port::implvideo::TizenEntityOffer offer;
  offer.SetPriceType(v.price_type);
  out->SetOffer(offer);
  return out;
}

inline rpc_port::implvideo::TizenEntitySeries ToTidlSeries(
    const SeriesItem& s) {
  rpc_port::implvideo::TizenEntitySeries out;
  out.SetId(s.id);
  out.SetTitle(s.title);
  out.SetCast(s.cast);
  out.SetDirector(s.director);
  out.SetWriter(s.writer);
  out.SetGenres(s.genres);
  if (!s.age_rating.empty()) out.SetAgeRating(s.age_rating);
  if (!s.release_date.empty()) out.SetReleaseDate(s.release_date);
  if (s.score > 0.0) out.SetScore(s.score);
  if (!s.synopsis.empty()) out.SetSynopsis(s.synopsis);
  out.SetSeasonCount(s.season_count);
  out.SetEpisodeCount(s.episode_count);
  rpc_port::implvideo::TizenEntityOffer offer;
  offer.SetPriceType(s.price_type);
  out.SetOffer(offer);
  return out;
}

inline rpc_port::implvideo::TizenEntityEpisode ToTidlEpisode(
    const VideoItem& v, const std::optional<SeriesItem>& sr) {
  rpc_port::implvideo::TizenEntityEpisode out;
  out.SetId(v.id);
  out.SetTitle(v.title);
  out.SetContentType("episode");
  out.SetSourceType(v.source_type);
  if (v.running_time_sec > 0) out.SetRunningTime(v.running_time_sec);
  out.SetGenres(v.genres);
  if (!v.age_rating.empty()) out.SetAgeRating(v.age_rating);
  if (!v.release_date.empty()) out.SetReleaseDate(v.release_date);
  if (v.score > 0.0) out.SetScore(v.score);
  if (!v.synopsis.empty()) out.SetSynopsis(v.synopsis);
  out.SetCast(v.cast);
  out.SetDirector(v.director);
  out.SetWriter(v.writer);
  if (v.season_number > 0) out.SetSeasonNumber(v.season_number);
  if (v.episode_number > 0) out.SetEpisodeNumber(v.episode_number);
  if (sr.has_value()) out.SetSeries(ToTidlSeries(*sr));
  return out;
}

inline rpc_port::implvideo::TizenEntityPlaybackState ToTidlState(
    const PlaybackState& st) {
  rpc_port::implvideo::TizenEntityPlaybackState out;
  out.SetStatus(st.status);
  out.SetPosition(st.position_sec);
  out.SetShuffle(st.shuffle);
  out.SetRepeat(st.repeat);
  out.SetSpeed(st.speed);
  out.SetPlaybackMode(st.playback_mode);
  return out;
}

class VideoFgActionService final
    : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase {
 public:
  VideoFgActionService(std::string sender, std::string instance,
                       VideoModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implvideo::stub::TizenActionVideo::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implvideo::TizenEntityStatus AddToWatchlist(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus Control(
      rpc_port::implvideo::TizenEntityPlaybackCommand PlaybackCommand,
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>
          content) override {
    if (content.has_value() && *content) {
      model_.PlayItem((*content)->GetId().value_or(""), (*content)->GetTitle(),
                      (*content)->GetContentType());
    }
    const auto res = model_.Control(PlaybackCommand.GetOperation(),
                                    PlaybackCommand.GetOffset(),
                                    PlaybackCommand.GetPosition());
    if (on_change_) on_change_("Control");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus GetCurrent(
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>&
          item,
      std::optional<rpc_port::implvideo::TizenEntityPlaybackState>& state)
      override {
    const auto cur = model_.GetCurrentVideo();
    if (cur.has_value()) {
      item = ToTidlContent(*cur);
    } else {
      item.reset();
    }
    state = ToTidlState(model_.GetPlaybackState());
    model_.RecordAction("GetCurrent", cur ? cur->title : "none");
    if (on_change_) on_change_("GetCurrent");
    return {true, ""};
  }

  rpc_port::implvideo::TizenEntityStatus GetDetails(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>,
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>&) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus GetSeriesEpisodes(
      rpc_port::implvideo::TizenEntitySeries,
      std::vector<rpc_port::implvideo::TizenEntityEpisode>&) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus GetWatchlist(
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus Play(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable> item) override {
    if (!item) return {false, "invalid: playable item missing"};
    const auto res =
        model_.PlayItem(item->GetId().value_or(""), item->GetTitle(), "movie");
    if (on_change_) on_change_("Play");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus PlayFile(
      rpc_port::implvideo::TizenEntityFile target) override {
    const auto res = model_.PlayFile(target.GetPath(), target.GetStorageType());
    if (on_change_) on_change_("PlayFile");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus RemoveFromWatchlist(
      std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus Search(
      rpc_port::implvideo::TizenEntityUtteranceQuery,
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&)
      override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus SearchAndPlay(
      rpc_port::implvideo::TizenEntityUtteranceQuery query,
      std::optional<std::unique_ptr<rpc_port::implvideo::TizenEntityPlayable>>&
          item) override {
    VideoItem played;
    const auto res = model_.SearchAndPlay(query.GetUtterance(), &played);
    if (res.success) item = ToTidlContent(played);
    if (on_change_) on_change_("SearchAndPlay");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus SearchContent(
      rpc_port::implvideo::TizenEntityContentQuery,
      std::vector<std::unique_ptr<rpc_port::implvideo::TizenEntityContent>>&)
      override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus SearchSeries(
      rpc_port::implvideo::TizenEntityContentQuery,
      std::vector<rpc_port::implvideo::TizenEntitySeries>&) override {
    return {false, "Handled by org.tizen.dali.video.service"};
  }

  rpc_port::implvideo::TizenEntityStatus SetState(
      rpc_port::implvideo::TizenEntityPlaybackSetting playbackSetting)
      override {
    const auto res = model_.SetPlaybackState(playbackSetting.GetShuffle(),
                                             playbackSetting.GetRepeat(),
                                             playbackSetting.GetSpeed());
    if (on_change_) on_change_("SetState");
    return {res.success, res.reason};
  }

  rpc_port::implvideo::TizenEntityStatus SetSubtitle(
      bool enabled, std::optional<std::string> language) override {
    const auto res = model_.SetSubtitle(enabled, language);
    if (on_change_) on_change_("SetSubtitle");
    return {res.success, res.reason};
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class VideoFgFactory final
    : public rpc_port::implvideo::stub::TizenActionVideo::ServiceBase::Factory {
 public:
  explicit VideoFgFactory(
      VideoModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implvideo::stub::TizenActionVideo::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<VideoFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  VideoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace video_domain
