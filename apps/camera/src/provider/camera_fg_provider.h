#pragma once

#include <functional>
#include <memory>
#include <string>

#include "ImplCamera.h"
#include "model/camera_model.h"

namespace camera_domain {

class CameraFgActionService final
    : public rpc_port::implcamera::stub::TizenActionCamera::ServiceBase {
 public:
  CameraFgActionService(std::string sender, std::string instance,
                        CameraModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcamera::stub::TizenActionCamera::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcamera::TizenEntityStatus GetStatus(
      rpc_port::implcamera::TizenEntityCameraStatus& /*result*/) override {
    return {false, "Handled by org.tizen.dali.camera.service"};
  }

  rpc_port::implcamera::TizenEntityStatus TakePhoto() override {
    const auto res = model_.TakePhoto();
    if (on_change_) on_change_("TakePhoto");
    return {res.success, res.reason};
  }

  rpc_port::implcamera::TizenEntityStatus AnalyzeView() override {
    const auto res = model_.AnalyzeView();
    if (on_change_) on_change_("AnalyzeView");
    return {res.success, res.reason};
  }

 private:
  CameraModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class CameraFgFactory final : public rpc_port::implcamera::stub::
                                  TizenActionCamera::ServiceBase::Factory {
 public:
  explicit CameraFgFactory(
      CameraModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implcamera::stub::TizenActionCamera::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<CameraFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  CameraModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace camera_domain
