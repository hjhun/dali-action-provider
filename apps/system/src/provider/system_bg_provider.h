#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "ImplSystem.h"
#include "model/system_model.h"

namespace system_domain {

inline rpc_port::implsystem::TizenEntityVolume ToEntityVolume(
    const VolumeOutput& out) {
  rpc_port::implsystem::TizenEntityVolume v;
  v.SetLevel(out.level);
  v.SetMuted(out.muted);
  return v;
}

class SystemBgActionService final
    : public rpc_port::implsystem::stub::TizenActionSystem::ServiceBase {
 public:
  SystemBgActionService(std::string sender, std::string instance,
                        SystemModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implsystem::stub::TizenActionSystem::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implsystem::TizenEntityStatus GetVolume(
      rpc_port::implsystem::TizenEntityVolume& result) override {
    const auto out = model_.GetOutput("master");
    if (!out.has_value() || !out->active) {
      return {false, "unavailable: master volume output not active"};
    }
    result = ToEntityVolume(*out);
    model_.RecordAction("BG.GetVolume", std::to_string(out->level) + "%");
    if (on_change_) on_change_("GetVolume");
    return {true, ""};
  }

  rpc_port::implsystem::TizenEntityStatus LowerVolume(
      int /*step*/,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.system"};
  }
  rpc_port::implsystem::TizenEntityStatus MuteVolume() override {
    return {false, "Handled by org.tizen.dali.system"};
  }
  rpc_port::implsystem::TizenEntityStatus RaiseVolume(
      int /*step*/,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.system"};
  }
  rpc_port::implsystem::TizenEntityStatus SetVolume(
      int /*level*/,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.system"};
  }
  rpc_port::implsystem::TizenEntityStatus UnmuteVolume() override {
    return {false, "Handled by org.tizen.dali.system"};
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class SystemBgFactory final : public rpc_port::implsystem::stub::
                                  TizenActionSystem::ServiceBase::Factory {
 public:
  explicit SystemBgFactory(
      SystemModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implsystem::stub::TizenActionSystem::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<SystemBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace system_domain
