#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplCalendar.h"
#include "model/calendar_model.h"

namespace calendar_domain {

namespace detail {

inline rpc_port::implcalendar::TizenEntityCalendarEvent ToWireEvent(
    const CalendarEvent& e) {
  rpc_port::implcalendar::TizenEntityCalendarEvent w;
  w.SetId(e.id);
  w.SetTitle(e.title);
  w.SetStartDate(e.start_date);
  w.SetEndDate(e.end_date);
  if (!e.note.empty()) {
    w.SetNote(e.note);
  }
  if (!e.location.empty()) {
    w.SetLocation(e.location);
  }
  w.SetIsAllDay(e.is_all_day);
  w.SetTimeZone(e.timezone);
  w.SetColorId(e.color_id);
  w.SetCalendarId(e.calendar_id);
  w.SetCalendarName(e.calendar_name);
  if (e.alarms.has_value()) {
    std::vector<rpc_port::implcalendar::TizenEntityCalendarEventAlarm> alarms;
    for (const auto& a : *e.alarms) {
      alarms.emplace_back(a.minutes_before, a.method);
    }
    w.SetAlarms(std::move(alarms));
  }
  if (e.recurrence.has_value()) {
    rpc_port::implcalendar::TizenEntityCalendarRecurrence rec;
    std::string freq = e.recurrence->frequency;
    for (char& ch : freq) {
      if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    rec.SetFrequency(std::move(freq));
    rec.SetInterval(e.recurrence->interval);
    if (e.recurrence->count > 0) {
      rec.SetCount(e.recurrence->count);
    }
    if (!e.recurrence->until.empty()) {
      rec.SetUntil(e.recurrence->until);
    }
    w.SetRecurrence(std::move(rec));
  }
  return w;
}

inline CalendarEvent FromWireEvent(
    const rpc_port::implcalendar::TizenEntityCalendarEvent& w) {
  CalendarEvent e;
  e.id = w.GetId().value_or("");
  e.title = w.GetTitle().value_or("");
  e.start_date = w.GetStartDate().value_or("");
  e.end_date = w.GetEndDate().value_or("");
  e.note = w.GetNote().value_or("");
  e.location = w.GetLocation().value_or("");
  e.is_all_day = w.GetIsAllDay().value_or(false);
  e.timezone = w.GetTimeZone().value_or("UTC");
  e.color_id = w.GetColorId().value_or("blue");
  e.calendar_id = w.GetCalendarId().value_or("default");
  e.calendar_name = w.GetCalendarName().value_or("Personal");
  if (w.GetAlarms().has_value()) {
    std::vector<CalendarAlarm> alarms;
    for (const auto& a : *w.GetAlarms()) {
      alarms.push_back(
          {a.GetMinutesBefore(), a.GetMethod().value_or("notification")});
    }
    e.alarms = std::move(alarms);
  }
  if (w.GetRecurrence().has_value()) {
    const auto& r = *w.GetRecurrence();
    e.recurrence =
        CalendarRecurrence{r.GetFrequency(), r.GetInterval().value_or(1),
                           r.GetCount().value_or(0), r.GetUntil().value_or("")};
  }
  return e;
}

inline CalendarEventPatch PatchFromWireEvent(
    const rpc_port::implcalendar::TizenEntityCalendarEvent& w) {
  CalendarEventPatch p;
  p.title = w.GetTitle();
  p.start_date = w.GetStartDate();
  p.end_date = w.GetEndDate();
  p.note = w.GetNote();
  p.location = w.GetLocation();
  p.is_all_day = w.GetIsAllDay();
  p.timezone = w.GetTimeZone();
  p.color_id = w.GetColorId();
  p.calendar_id = w.GetCalendarId();
  p.calendar_name = w.GetCalendarName();
  if (w.GetAlarms().has_value()) {
    std::vector<CalendarAlarm> alarms;
    for (const auto& a : *w.GetAlarms()) {
      alarms.push_back(
          {a.GetMinutesBefore(), a.GetMethod().value_or("notification")});
    }
    p.alarms = std::move(alarms);
  }
  if (w.GetRecurrence().has_value()) {
    const auto& r = *w.GetRecurrence();
    p.recurrence =
        CalendarRecurrence{r.GetFrequency(), r.GetInterval().value_or(1),
                           r.GetCount().value_or(0), r.GetUntil().value_or("")};
  }
  return p;
}

}  // namespace detail

class CalendarBgActionService final
    : public rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase {
 public:
  CalendarBgActionService(
      std::string sender, std::string instance, CalendarModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcalendar::TizenEntityStatus AddEvent(
      rpc_port::implcalendar::TizenEntityCalendarEvent calendarEvent,
      std::optional<rpc_port::implcalendar::TizenEntityCalendarEvent>& result)
      override {
    CalendarEvent created;
    const auto r =
        model_.AddEvent(detail::FromWireEvent(calendarEvent), created);
    dlog_print(DLOG_INFO, "DALI_CALENDAR_SVC", "BG AddEvent(%s) -> ok=%d (%s)",
               created.id.c_str(), r.success ? 1 : 0, r.reason.c_str());
    if (!r.success) {
      result.reset();
      return {false, r.reason};
    }
    result = detail::ToWireEvent(created);
    if (on_change_) {
      on_change_("AddEvent");
    }
    return {true, ""};
  }

  rpc_port::implcalendar::TizenEntityStatus DeleteEvent(
      rpc_port::implcalendar::TizenEntityCalendarEvent calendarEvent) override {
    const std::string id = calendarEvent.GetId().value_or("");
    const std::string start = calendarEvent.GetStartDate().value_or("");
    const auto r = model_.DeleteEvent(id, start);
    dlog_print(DLOG_INFO, "DALI_CALENDAR_SVC",
               "BG DeleteEvent(%s) -> ok=%d (%s)", id.c_str(),
               r.success ? 1 : 0, r.reason.c_str());
    if (r.success && on_change_) {
      on_change_("DeleteEvent");
    }
    return {r.success, r.reason};
  }

  rpc_port::implcalendar::TizenEntityStatus Search(
      rpc_port::implcalendar::TizenEntityCalendarQuery calendarQuery,
      std::vector<rpc_port::implcalendar::TizenEntityCalendarEvent>& result)
      override {
    CalendarQuery q;
    q.keyword = calendarQuery.GetKeyword();
    q.start_date = calendarQuery.GetStartDate();
    q.end_date = calendarQuery.GetEndDate();
    q.calendar_id = calendarQuery.GetCalendarId();
    q.limit = calendarQuery.GetLimit().value_or(50);

    const auto events = model_.SearchEvents(q);
    result.clear();
    result.reserve(events.size());
    for (const auto& ev : events) {
      result.push_back(detail::ToWireEvent(ev));
    }
    dlog_print(DLOG_INFO, "DALI_CALENDAR_SVC", "BG Search -> %zu event(s)",
               result.size());
    model_.RecordAction("Search", std::to_string(result.size()) + " match(es)");
    return {true, ""};
  }

  rpc_port::implcalendar::TizenEntityStatus UpdateEvent(
      rpc_port::implcalendar::TizenEntityCalendarEvent target,
      rpc_port::implcalendar::TizenEntityCalendarEvent changes,
      rpc_port::implcalendar::TizenEntityCalendarEvent& result) override {
    const std::string id = target.GetId().value_or("");
    const std::string occ = target.GetStartDate().value_or("");
    CalendarEvent updated;
    const auto r = model_.UpdateEvent(id, detail::PatchFromWireEvent(changes),
                                      updated, occ);
    dlog_print(DLOG_INFO, "DALI_CALENDAR_SVC",
               "BG UpdateEvent(%s) -> ok=%d (%s)", id.c_str(),
               r.success ? 1 : 0, r.reason.c_str());
    if (!r.success) {
      return {false, r.reason};
    }
    result = detail::ToWireEvent(updated);
    if (on_change_) {
      on_change_("UpdateEvent");
    }
    return {true, ""};
  }

 private:
  CalendarModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class CalendarBgFactory final : public rpc_port::implcalendar::stub::
                                    TizenActionCalendar::ServiceBase::Factory {
 public:
  explicit CalendarBgFactory(
      CalendarModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<CalendarBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  CalendarModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace calendar_domain
