#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplSystem.h"
#include "model/system_model.h"

namespace system_domain {

class SystemFgActionService final : public rpc_port::implsystem::stub::TizenActionSystem::ServiceBase {
 public:
  SystemFgActionService(std::string sender, std::string instance,
                          SystemModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implsystem::stub::TizenActionSystem::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implsystem::TizenEntityStatus GetVolume(rpc_port::implsystem::TizenEntityVolume& /*result*/) override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }
  rpc_port::implsystem::TizenEntityStatus LowerVolume(int /*step*/, std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }
  rpc_port::implsystem::TizenEntityStatus MuteVolume() override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }
  rpc_port::implsystem::TizenEntityStatus RaiseVolume(int /*step*/, std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }
  rpc_port::implsystem::TizenEntityStatus SetVolume(int /*level*/, std::optional<rpc_port::implsystem::TizenEntityVolume>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }
  rpc_port::implsystem::TizenEntityStatus UnmuteVolume() override {
    return {false, "Handled by org.tizen.dali.system.service"};
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class SystemFgFactory final : public rpc_port::implsystem::stub::TizenActionSystem::ServiceBase::Factory {
 public:
  explicit SystemFgFactory(SystemModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implsystem::stub::TizenActionSystem::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<SystemFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  SystemModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace system_domain
