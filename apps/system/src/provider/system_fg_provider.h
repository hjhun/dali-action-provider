#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "ImplSystem.h"
#include "model/system_model.h"

namespace system_domain {

class SystemFgActionService final
    : public rpc_port::implsystem::stub::TizenActionSystem::ServiceBase {
 public:
  SystemFgActionService(std::string sender, std::string instance,
                        SystemModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implsystem::stub::TizenActionSystem::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implsystem::TizenEntityStatus GetVolume(
      rpc_port::implsystem::TizenEntityVolume& /*result*/) override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }

  rpc_port::implsystem::TizenEntityStatus LowerVolume(
      int step,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& result) override {
    const auto r = model_.LowerVolume("master", step);
    if (!r.success) return {false, r.reason};
    if (r.output) {
      rpc_port::implsystem::TizenEntityVolume v;
      v.SetLevel(r.output->level);
      v.SetMuted(r.output->muted);
      result = v;
    }
    model_.RecordAction("FG.LowerVolume",
                        "step=" + std::to_string(step) + " -> " +
                            std::to_string(r.output ? r.output->level : -1));
    if (on_change_) on_change_("LowerVolume");
    return {true, r.reason};
  }

  rpc_port::implsystem::TizenEntityStatus MuteVolume() override {
    const auto r = model_.Mute("master");
    if (!r.success) return {false, r.reason};
    model_.RecordAction("FG.MuteVolume", "muted=true");
    if (on_change_) on_change_("MuteVolume");
    return {true, r.reason};
  }

  rpc_port::implsystem::TizenEntityStatus RaiseVolume(
      int step,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& result) override {
    const auto r = model_.RaiseVolume("master", step);
    if (!r.success) return {false, r.reason};
    if (r.output) {
      rpc_port::implsystem::TizenEntityVolume v;
      v.SetLevel(r.output->level);
      v.SetMuted(r.output->muted);
      result = v;
    }
    model_.RecordAction("FG.RaiseVolume",
                        "step=" + std::to_string(step) + " -> " +
                            std::to_string(r.output ? r.output->level : -1));
    if (on_change_) on_change_("RaiseVolume");
    return {true, r.reason};
  }

  rpc_port::implsystem::TizenEntityStatus SetVolume(
      int level,
      std::optional<rpc_port::implsystem::TizenEntityVolume>& result) override {
    const auto r = model_.SetVolume("master", level);
    if (!r.success) return {false, r.reason};
    if (r.output) {
      rpc_port::implsystem::TizenEntityVolume v;
      v.SetLevel(r.output->level);
      v.SetMuted(r.output->muted);
      result = v;
    }
    model_.RecordAction(
        "FG.SetVolume",
        "level=" + std::to_string(r.output ? r.output->level : -1));
    if (on_change_) on_change_("SetVolume");
    return {true, r.reason};
  }

  rpc_port::implsystem::TizenEntityStatus UnmuteVolume() override {
    const auto r = model_.Unmute("master");
    if (!r.success) return {false, r.reason};
    model_.RecordAction("FG.UnmuteVolume", "muted=false");
    if (on_change_) on_change_("UnmuteVolume");
    return {true, r.reason};
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class SystemFgFactory final : public rpc_port::implsystem::stub::
                                  TizenActionSystem::ServiceBase::Factory {
 public:
  explicit SystemFgFactory(
      SystemModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implsystem::stub::TizenActionSystem::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<SystemFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace system_domain
