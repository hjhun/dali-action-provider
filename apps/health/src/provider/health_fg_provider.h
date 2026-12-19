#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>

#include "ImplHealth.h"
#include "model/health_model.h"

namespace health_domain {

class HealthFgActionService final
    : public rpc_port::implhealth::stub::TizenActionHealth::ServiceBase {
 public:
  HealthFgActionService(std::string sender, std::string instance,
                        HealthModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implhealth::stub::TizenActionHealth::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implhealth::TizenEntityStatus GetSummary(
      rpc_port::implhealth::TizenEntityHealthSummary& /*result*/) override {
    return {false,
            "Background action handled by org.tizen.dali.health.service"};
  }

  rpc_port::implhealth::TizenEntityStatus StartWorkout(
      rpc_port::implhealth::TizenEntityWorkout workout) override {
    WorkoutSession w;
    w.title = workout.GetTitle();
    w.type = workout.GetType().value_or("cardio");
    w.duration_minutes = workout.GetDuration().value_or(20);
    w.estimated_calories = workout.GetEstimatedCalories().value_or(150);
    w.difficulty = workout.GetDifficulty().value_or("beginner");
    const auto r = model_.StartWorkout(w);
    dlog_print(DLOG_INFO, "DALI_HEALTH_UI", "FG StartWorkout(%s) -> ok=%d",
               w.title.c_str(), r.success ? 1 : 0);
    if (r.success && on_change_) on_change_("StartWorkout");
    return {r.success, r.reason};
  }

  rpc_port::implhealth::TizenEntityStatus StopWorkout() override {
    const auto r = model_.StopWorkout();
    dlog_print(DLOG_INFO, "DALI_HEALTH_UI", "FG StopWorkout -> ok=%d (%s)",
               r.success ? 1 : 0, r.reason.c_str());
    if (r.success && on_change_) on_change_("StopWorkout");
    return {r.success, r.reason};
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class HealthFgFactory final : public rpc_port::implhealth::stub::
                                  TizenActionHealth::ServiceBase::Factory {
 public:
  explicit HealthFgFactory(
      HealthModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implhealth::stub::TizenActionHealth::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<HealthFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace health_domain
