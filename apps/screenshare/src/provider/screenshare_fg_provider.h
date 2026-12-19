#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "ImplScreenShare.h"
#include "model/screenshare_model.h"

namespace screenshare_domain {

class ScreenshareFgActionService final
    : public rpc_port::implscreenshare::stub::TizenActionScreenShare::
          ServiceBase {
 public:
  ScreenshareFgActionService(
      std::string sender, std::string instance, ScreenshareModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implscreenshare::TizenEntityStatus Control(
      rpc_port::implscreenshare::TizenEntityPlaybackCommand playbackCommand)
      override {
    const auto res = model_.Control(playbackCommand.GetOperation(),
                                    playbackCommand.GetOffset(),
                                    playbackCommand.GetPosition());
    if (res.success && on_change_) {
      on_change_("Control:" + playbackCommand.GetOperation());
    }
    return {res.success, res.reason};
  }

  rpc_port::implscreenshare::TizenEntityStatus GetStatus(
      std::optional<rpc_port::implscreenshare::TizenEntityCastSource>& result)
      override {
    const auto active = model_.GetActiveSession();
    if (!active.has_value()) {
      result.reset();
      model_.RecordAction("ScreenShare_GetStatus", "No active session");
      if (on_change_) on_change_("GetStatus:idle");
      return {true, ""};
    }
    rpc_port::implscreenshare::TizenEntityCastSource cs;
    cs.SetId(active->id);
    cs.SetProtocol(active->protocol);
    if (!active->mode.empty()) cs.SetMode(active->mode);
    if (!active->sender_name.empty()) cs.SetSenderName(active->sender_name);
    cs.SetSupportedOperations(active->supported_operations);
    result = cs;
    model_.RecordAction("ScreenShare_GetStatus",
                        active->sender_name + " (" + active->mode + ")");
    if (on_change_) on_change_("GetStatus:" + active->state);
    return {true, ""};
  }

  rpc_port::implscreenshare::TizenEntityStatus Stop() override {
    const auto res = model_.Stop();
    if (res.success && on_change_) {
      on_change_("Stop");
    }
    return {res.success, res.reason};
  }

 private:
  ScreenshareModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ScreenshareFgFactory final
    : public rpc_port::implscreenshare::stub::TizenActionScreenShare::
          ServiceBase::Factory {
 public:
  explicit ScreenshareFgFactory(
      ScreenshareModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implscreenshare::stub::TizenActionScreenShare::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ScreenshareFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ScreenshareModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace screenshare_domain
