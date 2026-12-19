#include "model/health_model.h"

#include <sqlite3.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace health_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS daily_metrics (
  day_order   INTEGER PRIMARY KEY,
  day_label   TEXT NOT NULL,
  steps       INTEGER NOT NULL,
  calories    INTEGER NOT NULL,
  heart_rate  INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS workout_sessions (
  id                 INTEGER PRIMARY KEY AUTOINCREMENT,
  title              TEXT NOT NULL,
  type               TEXT NOT NULL,
  duration_minutes   INTEGER NOT NULL,
  estimated_calories INTEGER NOT NULL,
  difficulty         TEXT NOT NULL,
  started_at         TEXT NOT NULL DEFAULT (datetime('now')),
  status             TEXT NOT NULL DEFAULT 'active'
);
)";

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

void BindText(sqlite3_stmt* stmt, int idx, const std::string& val) {
  sqlite3_bind_text(stmt, idx, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
}

int GetIntKv(const action_common::StateStore& store, const char* key,
             int fallback) {
  const auto v = store.GetValue(key);
  return (v && !v->empty()) ? std::atoi(v->c_str()) : fallback;
}

}  // namespace

HealthModel::HealthModel(action_common::StateStore& store) : store_(store) {}

std::string HealthModel::TodayDateString() {
  std::time_t now = std::time(nullptr);
  struct tm tm_buf{};
  localtime_r(&now, &tm_buf);
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tm_buf.tm_year + 1900,
                tm_buf.tm_mon + 1, tm_buf.tm_mday);
  return std::string(buf);
}

bool HealthModel::IsValidDifficulty(const std::string& d) {
  return d.empty() || d == "beginner" || d == "intermediate" || d == "advanced";
}

bool HealthModel::EnsureSeeded() {
  if (!store_.IsOpen() || !store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("health.metrics_seeded") == "1") return true;

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    const char* seed_days = R"(
      INSERT OR IGNORE INTO daily_metrics(day_order, day_label, steps, calories, heart_rate) VALUES
        (1, 'Mon', 6420, 290, 68),
        (2, 'Tue', 8310, 385, 72),
        (3, 'Wed', 7150, 330, 66),
        (4, 'Thu', 10240, 480, 75),
        (5, 'Fri', 9180, 425, 71),
        (6, 'Sat', 11450, 540, 74),
        (7, 'Sun', 8640, 412, 68);
    )";
    if (!s.Exec(seed_days)) return false;
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('health.seeded', '1'),"
        "('health.metrics_seeded', '1'),"
        "('health.steps', '8640'),"
        "('health.active_calories', '412'),"
        "('health.active_minutes', '54'),"
        "('health.streak_days', '12'),"
        "('health.strength_count', '4'),"
        "('health.hr_current', '68'),"
        "('health.hr_min', '52'),"
        "('health.hr_max', '146'),"
        "('health.sleep_minutes', '445'),"
        "('health.sleep_score', '86'),"
        "('health.stress_score', '26'),"
        "('health.completed_workouts', '3'),"
        "('health.last_action', 'ready'),"
        "('health.last_detail', 'Samsung Health One UI initialized'),"
        "('health.action_count', '0');");
  });
}

HealthSummary HealthModel::GetSummary() const {
  HealthSummary sum;
  sum.date = TodayDateString();
  sum.steps = GetIntKv(store_, "health.steps", 8640);
  sum.active_calories = GetIntKv(store_, "health.active_calories", 412);
  sum.active_minutes = GetIntKv(store_, "health.active_minutes", 54);
  sum.exercise_streak_days = GetIntKv(store_, "health.streak_days", 12);
  sum.strength_training_count = GetIntKv(store_, "health.strength_count", 4);
  sum.heart_rate = {sum.date, GetIntKv(store_, "health.hr_current", 68),
                    GetIntKv(store_, "health.hr_min", 52),
                    GetIntKv(store_, "health.hr_max", 146),
                    sum.date + "T09:15:00Z"};
  sum.sleep = {sum.date + "T23:30:00Z", sum.date + "T06:55:00Z",
               GetIntKv(store_, "health.sleep_minutes", 445),
               GetIntKv(store_, "health.sleep_score", 86)};
  sum.stress = {sum.date, GetIntKv(store_, "health.stress_score", 26)};
  sum.preferences = {
      {1, "Morning Yoga", 2, true},
      {2, "HIIT Cardio", 3, true},
      {3, "Core Strength", 2, true},
  };
  return sum;
}

std::vector<DailyPoint> HealthModel::WeeklyHistory() const {
  std::vector<DailyPoint> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(store_.Handle(),
                         "SELECT day_label, steps, calories, heart_rate "
                         "FROM daily_metrics ORDER BY day_order ASC;",
                         -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), sqlite3_column_int(stmt, 1),
                   sqlite3_column_int(stmt, 2), sqlite3_column_int(stmt, 3)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<WorkoutSession> HealthModel::Presets() const {
  return {
      {"Morning Yoga", "yoga", 20, 95, "beginner", "", false},
      {"HIIT Cardio Burn", "hiit", 25, 280, "advanced", "", false},
      {"Core Strength Flow", "strength", 30, 210, "intermediate", "", false},
  };
}

OpResult HealthModel::StartWorkout(const WorkoutSession& workout) {
  if (workout.title.empty()) {
    return {false, "invalid: Workout Title is required"};
  }
  if (!IsValidDifficulty(workout.difficulty)) {
    return {false, "invalid: unsupported Difficulty: " + workout.difficulty};
  }
  if (workout.duration_minutes < 0 || workout.estimated_calories < 0) {
    return {false, "invalid: Duration and calories must be non-negative"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (!s.Exec("UPDATE workout_sessions SET status='stopped' "
                "WHERE status='active';")) {
      return false;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO workout_sessions"
        "(title, type, duration_minutes, estimated_calories, difficulty, "
        "status) VALUES (?1,?2,?3,?4,?5,'active');";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, workout.title);
    BindText(stmt, 2, workout.type.empty() ? "general" : workout.type);
    sqlite3_bind_int(
        stmt, 3, workout.duration_minutes > 0 ? workout.duration_minutes : 20);
    sqlite3_bind_int(
        stmt, 4,
        workout.estimated_calories > 0 ? workout.estimated_calories : 150);
    BindText(stmt, 5,
             workout.difficulty.empty() ? "beginner" : workout.difficulty);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) return {false, "Failed to start workout"};
  RecordAction("StartWorkout", workout.title);
  return {true, ""};
}

OpResult HealthModel::StopWorkout() {
  const auto active = ActiveWorkout();
  if (!active.has_value()) {
    return {false, "not-running: No workout is currently active"};
  }
  const int next_cal = GetIntKv(store_, "health.active_calories", 412) +
                       active->estimated_calories;
  const int next_min =
      GetIntKv(store_, "health.active_minutes", 54) + active->duration_minutes;
  const int next_done = CompletedWorkoutsCount() + 1;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (!s.Exec("UPDATE workout_sessions SET status='completed' "
                "WHERE status='active';")) {
      return false;
    }
    auto upsert = [&](const char* k, const std::string& v) -> bool {
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);",
              -1, &kv, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(kv, 1, k, -1, SQLITE_TRANSIENT);
      BindText(kv, 2, v);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    };
    return upsert("health.active_calories", std::to_string(next_cal)) &&
           upsert("health.active_minutes", std::to_string(next_min)) &&
           upsert("health.completed_workouts", std::to_string(next_done));
  });
  if (!ok) return {false, "Failed to stop workout"};
  RecordAction("StopWorkout", active->title + " completed");
  return {true, ""};
}

std::optional<WorkoutSession> HealthModel::ActiveWorkout() const {
  if (!store_.Handle()) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT title, type, duration_minutes, estimated_calories, difficulty, "
      "started_at FROM workout_sessions WHERE status='active' "
      "ORDER BY id DESC LIMIT 1;";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return std::nullopt;
  }
  std::optional<WorkoutSession> out;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    out = WorkoutSession{ReadColText(stmt, 0),
                         ReadColText(stmt, 1),
                         sqlite3_column_int(stmt, 2),
                         sqlite3_column_int(stmt, 3),
                         ReadColText(stmt, 4),
                         ReadColText(stmt, 5),
                         true};
  }
  sqlite3_finalize(stmt);
  return out;
}

bool HealthModel::IsWorkoutActive() const {
  return ActiveWorkout().has_value();
}

int HealthModel::CompletedWorkoutsCount() const {
  return GetIntKv(store_, "health.completed_workouts", 0);
}

bool HealthModel::RecordAction(const std::string& action_name,
                               const std::string& detail) {
  const int next_count = ActionCount() + 1;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, action_name);
    BindText(stmt, 2, detail);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return false;
    auto upsert = [&](const char* k, const std::string& v) -> bool {
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);",
              -1, &kv, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(kv, 1, k, -1, SQLITE_TRANSIENT);
      BindText(kv, 2, v);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    };
    return upsert("health.last_action", action_name) &&
           upsert("health.last_detail", detail) &&
           upsert("health.action_count", std::to_string(next_count));
  });
}

std::string HealthModel::LastAction() const {
  return store_.GetValue("health.last_action").value_or("ready");
}

std::string HealthModel::LastDetail() const {
  return store_.GetValue("health.last_detail").value_or("Health ready");
}

int HealthModel::ActionCount() const {
  return GetIntKv(store_, "health.action_count", 0);
}

std::vector<ActionLogEntry> HealthModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          store_.Handle(),
          "SELECT action_name, detail, updated_at FROM action_log "
          "ORDER BY id DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return out;
}

}  // namespace health_domain
