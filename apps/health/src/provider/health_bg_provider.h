#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplHealth.h"
#include "model/health_model.h"

namespace health_domain {

class HealthBgActionService final
    : public rpc_port::implhealth::stub::TizenActionHealth::ServiceBase {
 public:
  HealthBgActionService(std::string sender, std::string instance,
                        HealthModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implhealth::stub::TizenActionHealth::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implhealth::TizenEntityStatus GetSummary(
      rpc_port::implhealth::TizenEntityHealthSummary& result) override {
    const auto s = model_.GetSummary();
    result.SetId("summary-" + s.date);
    result.SetDate(s.date);
    result.SetSteps(s.steps);
    result.SetActiveCalories(s.active_calories);
    result.SetActiveMinutes(s.active_minutes);
    result.SetExerciseStreakDays(s.exercise_streak_days);
    result.SetStrengthTrainingCount(s.strength_training_count);
    result.SetHeartRate(rpc_port::implhealth::TizenEntityHeartRateStats(
        s.heart_rate.day, s.heart_rate.current, s.heart_rate.min,
        s.heart_rate.max, s.heart_rate.measured_time));
    result.SetSleep(rpc_port::implhealth::TizenEntitySleepData(
        s.sleep.start_time, s.sleep.end_time, s.sleep.duration_minutes,
        s.sleep.score));
    result.SetStress(rpc_port::implhealth::TizenEntityStressData(
        s.stress.day, s.stress.score, std::nullopt));
    std::vector<rpc_port::implhealth::TizenEntityHealthPreference> prefs;
    for (const auto& p : s.preferences) {
      prefs.emplace_back(p.activity_id, p.activity_title, p.intensity_level,
                         p.activity_value, std::nullopt);
    }
    result.SetPreferences(std::move(prefs));
    model_.RecordAction("GetSummary", std::to_string(s.steps) + " steps");
    dlog_print(DLOG_INFO, "DALI_HEALTH_SVC",
               "BG GetSummary -> steps=%d kcal=%d", s.steps, s.active_calories);
    return {true, ""};
  }

  rpc_port::implhealth::TizenEntityStatus StartWorkout(
      rpc_port::implhealth::TizenEntityWorkout /*workout*/) override {
    return {false, "Foreground action handled by org.tizen.dali.health"};
  }

  rpc_port::implhealth::TizenEntityStatus StopWorkout() override {
    return {false, "Foreground action handled by org.tizen.dali.health"};
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class HealthBgFactory final : public rpc_port::implhealth::stub::
                                  TizenActionHealth::ServiceBase::Factory {
 public:
  explicit HealthBgFactory(
      HealthModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implhealth::stub::TizenActionHealth::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<HealthBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  HealthModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace health_domain
