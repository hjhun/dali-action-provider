#include <gtest/gtest.h>

#include <filesystem>

#include "model/health_model.h"

namespace health_domain {
namespace {

TEST(HealthModelTest, SummaryWorkoutLifecycleNegativeAndRollback) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_health_model_test";
  std::filesystem::remove_all(dir);
  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open((dir / "state.db").string()));

  HealthModel model(raw);
  ASSERT_TRUE(model.EnsureSeeded());

  const auto sum = model.GetSummary();
  EXPECT_EQ(sum.steps, 8640);
  EXPECT_EQ(sum.active_calories, 412);
  EXPECT_EQ(model.WeeklyHistory().size(), 7u);

  // Negative: StopWorkout when idle returns not-running:.
  const auto stop_idle = model.StopWorkout();
  EXPECT_FALSE(stop_idle.success);
  EXPECT_NE(stop_idle.reason.find("not-running"), std::string::npos);

  // Negative: StartWorkout missing title or invalid difficulty.
  WorkoutSession bad;
  EXPECT_FALSE(model.StartWorkout(bad).success);
  bad.title = "Sprint";
  bad.difficulty = "legendary";
  EXPECT_FALSE(model.StartWorkout(bad).success);

  // Valid StartWorkout -> StopWorkout adds calories & active minutes.
  WorkoutSession w;
  w.title = "HIIT Cardio";
  w.type = "hiit";
  w.duration_minutes = 25;
  w.estimated_calories = 280;
  w.difficulty = "advanced";
  EXPECT_TRUE(model.StartWorkout(w).success);
  EXPECT_TRUE(model.IsWorkoutActive());
  ASSERT_TRUE(model.ActiveWorkout().has_value());
  EXPECT_EQ(model.ActiveWorkout()->title, "HIIT Cardio");

  EXPECT_TRUE(model.StopWorkout().success);
  EXPECT_FALSE(model.IsWorkoutActive());
  EXPECT_EQ(model.GetSummary().active_calories, 692);
  EXPECT_EQ(model.GetSummary().active_minutes, 79);

  // Rollback preserves state.
  const bool tx = raw.RunInTransaction([&](action_common::StateStore& s) {
    s.SetValue("health.steps", "0");
    return false;
  });
  EXPECT_FALSE(tx);
  EXPECT_EQ(model.GetSummary().steps, 8640);

  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace health_domain
