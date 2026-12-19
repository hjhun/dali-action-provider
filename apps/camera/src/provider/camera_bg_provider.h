#pragma once

#include <functional>
#include <memory>
#include <string>

#include "ImplCamera.h"
#include "model/camera_model.h"

namespace camera_domain {

class CameraBgActionService final
    : public rpc_port::implcamera::stub::TizenActionCamera::ServiceBase {
 public:
  CameraBgActionService(std::string sender, std::string instance,
                        CameraModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcamera::stub::TizenActionCamera::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcamera::TizenEntityStatus GetStatus(
      rpc_port::implcamera::TizenEntityCameraStatus& result) override {
    const auto st = model_.GetStatus();
    result.SetPower(st.power);
    result.SetShutter(st.shutter);
    result.SetAttached(st.attached);
    result.SetView(st.view);
    model_.RecordAction("GetStatus", "power=" + st.power + ", attached=" +
                                         (st.attached ? "true" : "false") +
                                         ", view=" + st.view);
    if (on_change_) on_change_("GetStatus");
    return {true, ""};
  }

  rpc_port::implcamera::TizenEntityStatus TakePhoto() override {
    return {false, "Handled by org.tizen.dali.camera"};
  }

  rpc_port::implcamera::TizenEntityStatus AnalyzeView() override {
    return {false, "Handled by org.tizen.dali.camera"};
  }

 private:
  CameraModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class CameraBgFactory final : public rpc_port::implcamera::stub::
                                  TizenActionCamera::ServiceBase::Factory {
 public:
  explicit CameraBgFactory(
      CameraModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implcamera::stub::TizenActionCamera::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<CameraBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  CameraModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace camera_domain
