#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplPhoto.h"
#include "model/photo_model.h"

namespace photo_domain {

class PhotoFgActionService final : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase {
 public:
  PhotoFgActionService(std::string sender, std::string instance,
                          PhotoModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implphoto::TizenEntityStatus AddPhoto(rpc_port::implphoto::TizenEntityPhoto /*photo*/, std::optional<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus DeletePhoto(std::vector<rpc_port::implphoto::TizenEntityPhoto> /*Photo*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus GetCurrent(std::optional<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus GetMemories(rpc_port::implphoto::TizenEntityMemoryFeed& /*result*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus PlayMemory(rpc_port::implphoto::TizenEntityMemory /*memory*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus Search(rpc_port::implphoto::TizenEntityPhotoQuery /*photoQuery*/, std::vector<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus Show(rpc_port::implphoto::TizenEntityPhoto /*photo*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus StartSlideshow(std::vector<rpc_port::implphoto::TizenEntityPhoto> /*Photo*/, std::vector<rpc_port::implphoto::TizenEntityPhoto>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus StopSlideshow() override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus ShowInArtMode(std::optional<rpc_port::implphoto::TizenEntityPhoto> /*photo*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus Open(std::optional<std::string> /*source*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }
  rpc_port::implphoto::TizenEntityStatus OpenInGenerativePhoto(std::optional<rpc_port::implphoto::TizenEntityPhoto> /*photo*/) override {
    return {false, "Handled by org.tizen.dali.photo.service"};
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class PhotoFgFactory final : public rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase::Factory {
 public:
  explicit PhotoFgFactory(PhotoModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implphoto::stub::TizenActionPhoto::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<PhotoFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  PhotoModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace photo_domain
