#include <gtest/gtest.h>

#include <filesystem>

#include "model/calendar_model.h"

namespace calendar_domain {
namespace {

TEST(CalendarModelTest, SeedCrudValidationAndAlarmsDefault) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_calendar_model_test";
  std::filesystem::remove_all(dir);
  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open((dir / "state.db").string()));

  CalendarModel model(raw);
  ASSERT_TRUE(model.EnsureSeeded());
  EXPECT_GE(model.EventCount(), 5);

  const std::string today = CalendarModel::TodayDateString();
  EXPECT_FALSE(model.EventsForDate(today).empty());

  // AddEvent: omitting Alarms defaults to 10-minute notification.
  CalendarEvent ev;
  ev.title = "Design Review";
  ev.start_date = today + "T16:00:00Z";
  CalendarEvent created;
  EXPECT_TRUE(model.AddEvent(ev, created).success);
  EXPECT_FALSE(created.id.empty());
  ASSERT_TRUE(created.alarms.has_value());
  ASSERT_EQ(created.alarms->size(), 1u);
  EXPECT_EQ((*created.alarms)[0].minutes_before, 10);

  // AddEvent: explicit empty Alarms: [] saves no alarms.
  CalendarEvent no_alarm;
  no_alarm.title = "Silent Focus";
  no_alarm.start_date = today + "T18:00:00Z";
  no_alarm.alarms = std::vector<CalendarAlarm>{};
  CalendarEvent created2;
  EXPECT_TRUE(model.AddEvent(no_alarm, created2).success);
  ASSERT_TRUE(created2.alarms.has_value());
  EXPECT_TRUE(created2.alarms->empty());

  // Negative: invalid StartDate / missing Title.
  CalendarEvent bad;
  bad.title = "Bad Date";
  bad.start_date = "2026-13-45T99:00:00Z";
  CalendarEvent unused;
  const auto bad_res = model.AddEvent(bad, unused);
  EXPECT_FALSE(bad_res.success);
  EXPECT_NE(bad_res.reason.find("invalid:"), std::string::npos);

  bad.title = "";
  bad.start_date = today + "T12:00:00Z";
  EXPECT_FALSE(model.AddEvent(bad, unused).success);

  // UpdateEvent preserves omitted fields.
  CalendarEventPatch patch;
  patch.location = "Boardroom A";
  CalendarEvent updated;
  EXPECT_TRUE(model.UpdateEvent(created.id, patch, updated).success);
  EXPECT_EQ(updated.title, "Design Review");
  EXPECT_EQ(updated.location, "Boardroom A");

  // Search by keyword & limit.
  CalendarQuery q;
  q.keyword = "design";
  q.start_date = CalendarModel::AddDaysToDate(today, -1);
  q.end_date = CalendarModel::AddDaysToDate(today, 1);
  const auto hits = model.SearchEvents(q);
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_EQ(hits[0].id, created.id);

  // DeleteEvent removes single event; missing fails with invalid:.
  EXPECT_TRUE(model.DeleteEvent(created.id).success);
  EXPECT_FALSE(model.FindById(created.id).has_value());
  EXPECT_FALSE(model.DeleteEvent("cal-9999").success);

  std::filesystem::remove_all(dir);
}

TEST(CalendarModelTest, RecurrenceExclusionAndRollback) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_calendar_recur_test";
  std::filesystem::remove_all(dir);
  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open((dir / "state.db").string()));

  CalendarModel model(raw);
  ASSERT_TRUE(model.EnsureSeeded());

  const std::string today = CalendarModel::TodayDateString();
  CalendarEvent rec;
  rec.title = "Daily Stretch";
  rec.start_date = today + "T08:00:00Z";
  rec.recurrence = CalendarRecurrence{"DAILY", 1, 5, ""};
  CalendarEvent created;
  ASSERT_TRUE(model.AddEvent(rec, created).success);

  CalendarQuery q;
  q.keyword = "stretch";
  q.start_date = today;
  q.end_date = CalendarModel::AddDaysToDate(today, 10);
  EXPECT_EQ(model.SearchEvents(q).size(), 5u);

  // Delete single occurrence keeps the other 4.
  const std::string skip_day = CalendarModel::AddDaysToDate(today, 2);
  EXPECT_TRUE(model.DeleteEvent(created.id, skip_day + "T08:00:00Z").success);
  EXPECT_EQ(model.SearchEvents(q).size(), 4u);

  // Rollback preserves event count.
  const int before = model.EventCount();
  const bool tx = raw.RunInTransaction([&](action_common::StateStore& s) {
    s.Exec("DELETE FROM calendar_events;");
    return false;
  });
  EXPECT_FALSE(tx);
  EXPECT_EQ(model.EventCount(), before);

  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace calendar_domain
