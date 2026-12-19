#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace calendar_domain {

struct CalendarAlarm {
  int minutes_before = 10;
  std::string method = "notification";
};

struct CalendarRecurrence {
  std::string frequency;  // DAILY, WEEKLY, MONTHLY, YEARLY
  int interval = 1;
  int count = 0;  // 0 = unbounded within window
  std::string until;
};

struct CalendarEvent {
  std::string id;
  std::string title;
  std::string start_date;  // ISO-8601 e.g. 2026-12-20T09:00:00Z or 2026-12-20
  std::string end_date;
  std::string note;
  std::string location;
  bool is_all_day = false;
  std::string timezone = "UTC";
  std::string color_id = "blue";  // blue, green, orange, red, purple
  std::string calendar_id = "default";
  std::string calendar_name = "Personal";
  std::optional<std::vector<CalendarAlarm>> alarms;
  std::optional<CalendarRecurrence> recurrence;
  std::vector<std::string> excluded_dates;
};

struct CalendarEventPatch {
  std::optional<std::string> title;
  std::optional<std::string> start_date;
  std::optional<std::string> end_date;
  std::optional<std::string> note;
  std::optional<std::string> location;
  std::optional<bool> is_all_day;
  std::optional<std::string> timezone;
  std::optional<std::string> color_id;
  std::optional<std::string> calendar_id;
  std::optional<std::string> calendar_name;
  std::optional<std::vector<CalendarAlarm>> alarms;
  std::optional<CalendarRecurrence> recurrence;
};

struct CalendarQuery {
  std::optional<std::string> keyword;
  std::optional<std::string> start_date;
  std::optional<std::string> end_date;
  std::optional<std::string> calendar_id;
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

// Shared SQLite WAL domain store for org.tizen.dali.calendar.
class CalendarModel {
 public:
  explicit CalendarModel(action_common::StateStore& store);

  bool EnsureSeeded();

  // Date utilities (ISO-8601 YYYY-MM-DD / YYYY-MM-DDTHH:MM(:SS)(Z|offset)).
  static bool IsValidIsoDate(const std::string& s);
  static std::string ExtractDatePart(const std::string& iso);
  static std::string TodayDateString();
  static std::string AddDaysToDate(const std::string& date_ymd, int days);
  static int DaysInMonth(int year, int month);
  static int DayOfWeek(int year, int month, int day);  // 0=Sun..6=Sat

  // Full CRUD + recurrence expansion.
  OpResult AddEvent(CalendarEvent input, CalendarEvent& created_out);
  OpResult DeleteEvent(const std::string& id,
                       const std::string& occurrence_start = {});
  OpResult UpdateEvent(const std::string& id, const CalendarEventPatch& patch,
                       CalendarEvent& updated_out,
                       const std::string& occurrence_start = {});
  std::optional<CalendarEvent> FindById(const std::string& id) const;
  std::vector<CalendarEvent> SearchEvents(const CalendarQuery& query) const;
  std::vector<CalendarEvent> EventsForDate(const std::string& date_ymd) const;
  std::vector<CalendarEvent> EventsForMonth(int year, int month) const;

  // UI/Telemetry helpers.
  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  int EventCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  std::string NextEventId();
  static std::string SerializeAlarms(const std::vector<CalendarAlarm>& alarms);
  static std::vector<CalendarAlarm> DeserializeAlarms(const std::string& s);
  static std::string SerializeExcluded(const std::vector<std::string>& dates);
  static std::vector<std::string> DeserializeExcluded(const std::string& s);
  static std::string FormatYmd(int y, int m, int d);
  static bool ParseYmd(const std::string& s, int& y, int& m, int& d);

  action_common::StateStore& store_;
};

}  // namespace calendar_domain
