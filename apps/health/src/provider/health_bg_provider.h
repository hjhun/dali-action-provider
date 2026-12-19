#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplHealth.h"
#include "model/health_model.h"

namespace health_domain {

class HealthBgActionService final : public rpc_port::implhealth::stub::TizenActionHealth::ServiceBase {
 public:
  HealthBgActionService(std::string sender, std::string instance,
                          HealthModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implhealth::stub::TizenActionHealth::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implhealth::TizenEntityStatus GetSummary(rpc_port::implhealth::TizenEntityHealthSummary& /*result*/) override {
    return {false, "Handled by org.tizen.dali.health"};
  }
  rpc_port::implhealth::TizenEntityStatus StartWorkout(rpc_port::implhealth::TizenEntityWorkout /*workout*/) override {
    return {false, "Handled by org.tizen.dali.health"};
  }
  rpc_port::implhealth::TizenEntityStatus StopWorkout() override {
    return {false, "Handled by org.tizen.dali.health"};
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class HealthBgFactory final : public rpc_port::implhealth::stub::TizenActionHealth::ServiceBase::Factory {
 public:
  explicit HealthBgFactory(HealthModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implhealth::stub::TizenActionHealth::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<HealthBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace health_domain
