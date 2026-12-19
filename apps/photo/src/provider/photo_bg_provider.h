#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplPhoto.h"
#include "model/photo_model.h"

namespace photo_domain {

namespace detail {

inline rpc_port::implphoto::TizenEntityFile ToWireFile(const PhotoFile& f) {
  rpc_port::implphoto::TizenEntityFile wf;
  wf.SetPath(f.path);
  wf.SetStorageType(f.storage_type);
  if (f.size > 0) wf.SetSize(f.size);
  if (!f.modified_date.empty()) wf.SetModifiedDate(f.modified_date);
  return wf;
}

inline rpc_port::implphoto::TizenEntityPhoto ToWirePhoto(const PhotoItem& p) {
  rpc_port::implphoto::TizenEntityPhoto wp;
  wp.SetId(p.id);
  if (!p.location.empty()) wp.SetLocation(p.location);
  if (!p.date.empty()) wp.SetDate(p.date);
  if (p.file.has_value()) wp.SetFile(ToWireFile(*p.file));
  if (!p.note.empty()) wp.SetNote(p.note);
  if (!p.thumbnail_url.empty()) wp.SetThumbnailUrl(p.thumbnail_url);
  wp.SetMediaType(p.media_type);
  if (!p.people.empty()) wp.SetPeople(p.people);
  if (!p.activities.empty()) wp.SetActivities(p.activities);
  if (!p.objects.empty()) wp.SetObjects(p.objects);
  wp.SetSource(p.source);
  return wp;
}

inline PhotoItem FromWirePhoto(
    const rpc_port::implphoto::TizenEntityPhoto& wp) {
  PhotoItem p;
  p.id = wp.GetId().value_or("");
  p.location = wp.GetLocation().value_or("");
  p.date = wp.GetDate().value_or("");
  if (wp.GetFile().has_value()) {
    const auto& f = *wp.GetFile();
    p.file = PhotoFile{f.GetPath(), f.GetStorageType(), f.GetSize().value_or(0),
                       f.GetModifiedDate().value_or("")};
  }
  p.note = wp.GetNote().value_or("");
  p.thumbnail_url = wp.GetThumbnailUrl().value_or("");
  p.media_type = wp.GetMediaType().value_or("photo");
  if (wp.GetPeople().has_value()) p.people = *wp.GetPeople();
  if (wp.GetActivities().has_value()) p.activities = *wp.GetActivities();
  if (wp.GetObjects().has_value()) p.objects = *wp.GetObjects();
  p.source = wp.GetSource().value_or("gallery");
  return p;
}

}  // namespace detail

class PhotoBgActionService final
    : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase {
 public:
  PhotoBgActionService(std::string sender, std::string instance,
                       PhotoModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implphoto::TizenEntityStatus AddPhoto(
      rpc_port::implphoto::TizenEntityPhoto photo,
      std::optional<rpc_port::implphoto::TizenEntityPhoto>& result) override {
    PhotoItem created;
    const auto r = model_.AddPhoto(detail::FromWirePhoto(photo), created);
    dlog_print(DLOG_INFO, "DALI_PHOTO_SVC", "BG AddPhoto(%s) -> ok=%d",
               created.id.c_str(), r.success ? 1 : 0);
    if (!r.success) {
      result.reset();
      return {false, r.reason};
    }
    result = detail::ToWirePhoto(created);
    if (on_change_) on_change_("AddPhoto");
    return {true, ""};
  }

  rpc_port::implphoto::TizenEntityStatus DeletePhoto(
      std::vector<rpc_port::implphoto::TizenEntityPhoto> Photo) override {
    std::vector<std::string> ids;
    for (const auto& p : Photo) {
      ids.push_back(p.GetId().value_or(""));
    }
    const auto r = model_.DeletePhotos(ids);
    dlog_print(DLOG_INFO, "DALI_PHOTO_SVC", "BG DeletePhoto -> ok=%d (%s)",
               r.success ? 1 : 0, r.reason.c_str());
    if (r.success && on_change_) on_change_("DeletePhoto");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus GetCurrent(
      std::optional<rpc_port::implphoto::TizenEntityPhoto>& /*result*/)
      override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }

  rpc_port::implphoto::TizenEntityStatus GetMemories(
      rpc_port::implphoto::TizenEntityMemoryFeed& result) override {
    const auto feed = model_.GetMemories();
    std::vector<rpc_port::implphoto::TizenEntityMemory> mems;
    for (const auto& m : feed.memories) {
      rpc_port::implphoto::TizenEntityMemory wm;
      wm.SetId(m.id);
      wm.SetTitle(m.title);
      if (!m.subtitle.empty()) wm.SetSubtitle(m.subtitle);
      if (m.cover_photo.has_value()) {
        wm.SetCoverPhoto(detail::ToWireFile(*m.cover_photo));
      }
      if (!m.deep_link.empty()) wm.SetDeepLink(m.deep_link);
      mems.push_back(std::move(wm));
    }
    result.SetMemories(std::move(mems));
    result.SetRecommendationIndex(feed.recommendation_index);
    result.SetLocked(feed.locked);
    result.SetNextRefreshTime(feed.next_refresh_time);
    model_.RecordAction("GetMemories",
                        std::to_string(feed.memories.size()) + " memories");
    return {true, ""};
  }

  rpc_port::implphoto::TizenEntityStatus PlayMemory(
      rpc_port::implphoto::TizenEntityMemory /*memory*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }

  rpc_port::implphoto::TizenEntityStatus Search(
      rpc_port::implphoto::TizenEntityPhotoQuery photoQuery,
      std::vector<rpc_port::implphoto::TizenEntityPhoto>& result) override {
    PhotoQuery q;
    q.keyword = photoQuery.GetKeyword();
    q.date_from = photoQuery.GetDateFrom();
    q.date_to = photoQuery.GetDateTo();
    q.location = photoQuery.GetLocation();
    q.person = photoQuery.GetPerson();
    q.activity = photoQuery.GetActivity();
    q.object = photoQuery.GetObject();
    q.source = photoQuery.GetSource();
    q.limit = photoQuery.GetLimit().value_or(50);

    const auto hits = model_.Search(q);
    result.clear();
    for (const auto& p : hits) result.push_back(detail::ToWirePhoto(p));
    dlog_print(DLOG_INFO, "DALI_PHOTO_SVC", "BG Search -> %zu photo(s)",
               result.size());
    model_.RecordAction("Search", std::to_string(result.size()) + " hit(s)");
    return {true, ""};
  }

  rpc_port::implphoto::TizenEntityStatus Show(
      rpc_port::implphoto::TizenEntityPhoto /*photo*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }
  rpc_port::implphoto::TizenEntityStatus StartSlideshow(
      std::vector<rpc_port::implphoto::TizenEntityPhoto> /*Photo*/,
      std::vector<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }
  rpc_port::implphoto::TizenEntityStatus StopSlideshow() override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }
  rpc_port::implphoto::TizenEntityStatus ShowInArtMode(
      std::optional<rpc_port::implphoto::TizenEntityPhoto> /*photo*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }
  rpc_port::implphoto::TizenEntityStatus Open(
      std::optional<std::string> /*source*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }
  rpc_port::implphoto::TizenEntityStatus OpenInGenerativePhoto(
      std::optional<rpc_port::implphoto::TizenEntityPhoto> /*photo*/) override {
    return {false, "Foreground action handled by org.tizen.dali.photo"};
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class PhotoBgFactory final
    : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase::Factory {
 public:
  explicit PhotoBgFactory(
      PhotoModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<PhotoBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace photo_domain
