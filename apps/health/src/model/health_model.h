#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace health_domain {

struct DailyPoint {
  std::string day;  // Mon..Sun
  int steps = 0;
  int calories = 0;
  int heart_rate = 68;
};

struct HeartRateStats {
  std::string day;
  int current = 68;
  int min = 54;
  int max = 142;
  std::string measured_time;
};

struct SleepData {
  std::string start_time;
  std::string end_time;
  int duration_minutes = 445;
  int score = 84;
};

struct StressData {
  std::string day;
  int score = 26;
};

struct HealthPreference {
  int activity_id = 0;
  std::string activity_title;
  int intensity_level = 2;
  bool activity_value = true;
};

struct HealthSummary {
  std::string date;
  int steps = 0;
  int active_calories = 0;
  int active_minutes = 0;
  int exercise_streak_days = 0;
  int strength_training_count = 0;
  HeartRateStats heart_rate;
  SleepData sleep;
  StressData stress;
  std::vector<HealthPreference> preferences;
};

struct WorkoutSession {
  std::string title;
  std::string type;
  int duration_minutes = 20;
  int estimated_calories = 150;
  std::string difficulty = "beginner";  // beginner, intermediate, advanced
  std::string started_at;
  bool active = false;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for org.tizen.dali.health.
class HealthModel {
 public:
  explicit HealthModel(action_common::StateStore& store);

  bool EnsureSeeded();

  static std::string TodayDateString();
  static bool IsValidDifficulty(const std::string& d);

  HealthSummary GetSummary() const;
  std::vector<DailyPoint> WeeklyHistory() const;
  std::vector<WorkoutSession> Presets() const;

  OpResult StartWorkout(const WorkoutSession& workout);
  OpResult StopWorkout();
  std::optional<WorkoutSession> ActiveWorkout() const;
  bool IsWorkoutActive() const;
  int CompletedWorkoutsCount() const;

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  action_common::StateStore& store_;
};

}  // namespace health_domain
