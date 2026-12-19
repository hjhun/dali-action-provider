#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplPhoto.h"
#include "model/photo_model.h"
#include "provider/photo_bg_provider.h"

namespace photo_domain {

class PhotoFgActionService final
    : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase {
 public:
  PhotoFgActionService(std::string sender, std::string instance,
                       PhotoModel& model,
                       std::function<void(const std::string&)> on_change = {})
      : rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implphoto::TizenEntityStatus AddPhoto(
      rpc_port::implphoto::TizenEntityPhoto /*photo*/,
      std::optional<rpc_port::implphoto::TizenEntityPhoto>& /*result*/)
      override {
    return {false, "Background action handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus DeletePhoto(
      std::vector<rpc_port::implphoto::TizenEntityPhoto> /*Photo*/) override {
    return {false, "Background action handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus GetMemories(
      rpc_port::implphoto::TizenEntityMemoryFeed& /*result*/) override {
    return {false, "Background action handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus Search(
      rpc_port::implphoto::TizenEntityPhotoQuery /*photoQuery*/,
      std::vector<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Background action handled by org.tizen.dali.photo.service"};
  }

  rpc_port::implphoto::TizenEntityStatus GetCurrent(
      std::optional<rpc_port::implphoto::TizenEntityPhoto>& result) override {
    const auto cur = model_.GetCurrentPhoto();
    if (cur.has_value()) {
      result = detail::ToWirePhoto(*cur);
    } else {
      result.reset();
    }
    return {true, ""};
  }

  rpc_port::implphoto::TizenEntityStatus PlayMemory(
      rpc_port::implphoto::TizenEntityMemory memory) override {
    const auto r = model_.PlayMemory(memory.GetId().value_or(""));
    if (r.success && on_change_) on_change_("PlayMemory");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus Show(
      rpc_port::implphoto::TizenEntityPhoto photo) override {
    std::optional<PhotoFile> f;
    if (photo.GetFile().has_value()) {
      f = PhotoFile{photo.GetFile()->GetPath(),
                    photo.GetFile()->GetStorageType(),
                    photo.GetFile()->GetSize().value_or(0),
                    photo.GetFile()->GetModifiedDate().value_or("")};
    }
    const auto r = model_.ShowPhoto(photo.GetId().value_or(""), f);
    if (r.success && on_change_) on_change_("Show");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus StartSlideshow(
      std::vector<rpc_port::implphoto::TizenEntityPhoto> Photo,
      std::vector<rpc_port::implphoto::TizenEntityPhoto>& result) override {
    std::vector<std::string> ids;
    for (const auto& p : Photo) {
      if (p.GetId().has_value() && !p.GetId()->empty()) {
        ids.push_back(*p.GetId());
      }
    }
    std::vector<PhotoItem> playing;
    const auto r = model_.StartSlideshow(ids, playing);
    result.clear();
    if (!r.success) return {false, r.reason};
    for (const auto& p : playing) result.push_back(detail::ToWirePhoto(p));
    if (on_change_) on_change_("StartSlideshow");
    return {true, ""};
  }

  rpc_port::implphoto::TizenEntityStatus StopSlideshow() override {
    const auto r = model_.StopSlideshow();
    if (r.success && on_change_) on_change_("StopSlideshow");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus ShowInArtMode(
      std::optional<rpc_port::implphoto::TizenEntityPhoto> photo) override {
    std::optional<std::string> id;
    if (photo.has_value()) id = photo->GetId();
    const auto r = model_.ShowInArtMode(id);
    if (r.success && on_change_) on_change_("ShowInArtMode");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus Open(
      std::optional<std::string> source) override {
    const auto r = model_.OpenSource(source.value_or("gallery"));
    if (r.success && on_change_) on_change_("Open");
    return {r.success, r.reason};
  }

  rpc_port::implphoto::TizenEntityStatus OpenInGenerativePhoto(
      std::optional<rpc_port::implphoto::TizenEntityPhoto> photo) override {
    std::optional<std::string> id;
    if (photo.has_value()) id = photo->GetId();
    const auto r = model_.OpenInGenerativePhoto(id);
    if (r.success && on_change_) on_change_("OpenInGenerativePhoto");
    return {r.success, r.reason};
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class PhotoFgFactory final
    : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase::Factory {
 public:
  explicit PhotoFgFactory(
      PhotoModel& model, std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<PhotoFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace photo_domain
