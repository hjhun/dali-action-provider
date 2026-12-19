#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace reminder_domain {

struct ReminderRepeat {
  std::string time_repeat;  // DAILY, WEEKLY, MONTHLY
  int interval = 1;
  int count = 0;
  std::string end_date;
};

struct ReminderItem {
  std::string id;
  std::string title;
  std::string due_date;  // ISO-8601 date or datetime; empty = undated to-do
  std::string note;
  std::string state = "To-do";  // "To-do", "In progress", "Done"
  bool is_all_day = false;
  std::string category_id = "personal";
  std::string category_name = "Personal";
  std::string source_app_id;
  std::string external_id;
  std::string notification_body;
  std::string extra;
  std::string priority = "medium";  // high, medium, low (UI badge)
  std::optional<ReminderRepeat> repeat;
};

struct ReminderPatch {
  std::string id;
  std::optional<std::string> title;
  std::optional<std::string> due_date;
  std::optional<std::string> note;
  std::optional<std::string> state;
  std::optional<bool> is_all_day;
  std::optional<std::string> category_id;
  std::optional<std::string> category_name;
  std::optional<std::string> source_app_id;
  std::optional<std::string> external_id;
  std::optional<std::string> notification_body;
  std::optional<std::string> extra;
  std::optional<std::string> priority;
  std::optional<ReminderRepeat> repeat;
};

struct ReminderQuery {
  std::optional<std::string> keyword;
  std::optional<std::string> start_date;
  std::optional<std::string> end_date;
  std::optional<std::string> state;  // omitted => exclude "Done"
  std::optional<std::string> category_id;
  std::optional<std::string> source_app_id;
  std::optional<std::string> external_id;
  int limit = 50;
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

struct ReminderCounts {
  int today = 0;
  int scheduled = 0;
  int completed = 0;
  int all = 0;
};

// Shared SQLite WAL domain store for org.tizen.dali.reminder.
class ReminderModel {
 public:
  explicit ReminderModel(action_common::StateStore& store);

  bool EnsureSeeded();

  static bool IsValidIsoDate(const std::string& s);
  static std::string ExtractDatePart(const std::string& iso);
  static std::string TodayDateString();
  static std::string AddDaysToDate(const std::string& date_ymd, int days);
  static bool IsDoneState(const std::string& state);

  OpResult Add(ReminderItem input, ReminderItem& created_out);
  OpResult Delete(const std::string& id);
  OpResult Update(const ReminderPatch& patch, ReminderItem& updated_out);
  std::optional<ReminderItem> FindById(const std::string& id) const;
  std::vector<ReminderItem> Search(const ReminderQuery& query) const;
  std::vector<ReminderItem> ListForFilter(
      const std::string& filter, const std::string& keyword = {}) const;
  ReminderCounts Counts() const;

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  int ItemCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  std::string NextId();
  action_common::StateStore& store_;
};

}  // namespace reminder_domain
