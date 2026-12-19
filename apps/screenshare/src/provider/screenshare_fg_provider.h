#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplScreenShare.h"
#include "model/screenshare_model.h"

namespace screenshare_domain {

class ScreenshareFgActionService final : public rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase {
 public:
  ScreenshareFgActionService(std::string sender, std::string instance,
                          ScreenshareModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implscreenshare::TizenEntityStatus Control(rpc_port::implscreenshare::TizenEntityPlaybackCommand /*playbackCommand*/) override {
    return {false, "Handled by org.tizen.dali.screenshare.service"};
  }
  rpc_port::implscreenshare::TizenEntityStatus GetStatus(std::optional<rpc_port::implscreenshare::TizenEntityCastSource>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.screenshare.service"};
  }
  rpc_port::implscreenshare::TizenEntityStatus Stop() override {
    return {false, "Handled by org.tizen.dali.screenshare.service"};
  }

 private:
  ScreenshareModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ScreenshareFgFactory final : public rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase::Factory {
 public:
  explicit ScreenshareFgFactory(ScreenshareModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<ScreenshareFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ScreenshareModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace screenshare_domain
