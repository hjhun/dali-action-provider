#include <gtest/gtest.h>

#include <filesystem>

#include "model/reminder_model.h"

namespace reminder_domain {
namespace {

TEST(ReminderModelTest, SeedCrudStateFilterAndNegativeCases) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_reminder_model_test";
  std::filesystem::remove_all(dir);
  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open((dir / "state.db").string()));

  ReminderModel model(raw);
  ASSERT_TRUE(model.EnsureSeeded());
  const auto c0 = model.Counts();
  EXPECT_EQ(c0.all, 5);
  EXPECT_EQ(c0.completed, 1);

  // Search omitting State excludes Done reminders.
  ReminderQuery q_open;
  const auto open_items = model.Search(q_open);
  EXPECT_EQ(open_items.size(), 4u);

  // Search with State="Done" returns only completed reminders.
  ReminderQuery q_done;
  q_done.state = "Done";
  EXPECT_EQ(model.Search(q_done).size(), 1u);

  // Add valid reminder.
  ReminderItem in;
  in.title = "Prepare Wave 3 plan";
  in.state = "To-do";
  in.due_date = ReminderModel::TodayDateString() + "T20:00:00Z";
  in.priority = "high";
  ReminderItem created;
  EXPECT_TRUE(model.Add(in, created).success);
  EXPECT_FALSE(created.id.empty());

  // Negative: missing Title / missing State / malformed DueDate.
  ReminderItem bad;
  bad.state = "To-do";
  ReminderItem unused;
  EXPECT_FALSE(model.Add(bad, unused).success);
  bad.title = "No state";
  bad.state = "";
  EXPECT_FALSE(model.Add(bad, unused).success);
  bad.state = "To-do";
  bad.due_date = "not-a-date";
  const auto bad_res = model.Add(bad, unused);
  EXPECT_FALSE(bad_res.success);
  EXPECT_NE(bad_res.reason.find("invalid:"), std::string::npos);

  // Update toggles state to Done and preserves title.
  ReminderPatch p;
  p.id = created.id;
  p.state = "Done";
  ReminderItem updated;
  EXPECT_TRUE(model.Update(p, updated).success);
  EXPECT_EQ(updated.title, "Prepare Wave 3 plan");
  EXPECT_EQ(updated.state, "Done");

  // Delete removes item; missing returns invalid:.
  EXPECT_TRUE(model.Delete(created.id).success);
  EXPECT_FALSE(model.FindById(created.id).has_value());
  EXPECT_FALSE(model.Delete("rem-9999").success);

  // Transaction rollback preserves state.
  const int before = model.ItemCount();
  EXPECT_FALSE(raw.RunInTransaction([&](action_common::StateStore& s) {
    s.Exec("DELETE FROM reminders;");
    return false;
  }));
  EXPECT_EQ(model.ItemCount(), before);

  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace reminder_domain
