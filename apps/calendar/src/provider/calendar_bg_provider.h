#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplCalendar.h"
#include "model/calendar_model.h"

namespace calendar_domain {

class CalendarBgActionService final : public rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase {
 public:
  CalendarBgActionService(std::string sender, std::string instance,
                          CalendarModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcalendar::TizenEntityStatus AddEvent(rpc_port::implcalendar::TizenEntityCalendarEvent /*calendarEvent*/, std::optional<rpc_port::implcalendar::TizenEntityCalendarEvent>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.calendar"};
  }
  rpc_port::implcalendar::TizenEntityStatus DeleteEvent(rpc_port::implcalendar::TizenEntityCalendarEvent /*calendarEvent*/) override {
    return {false, "Handled by org.tizen.dali.calendar"};
  }
  rpc_port::implcalendar::TizenEntityStatus Search(rpc_port::implcalendar::TizenEntityCalendarQuery /*calendarQuery*/, std::vector<rpc_port::implcalendar::TizenEntityCalendarEvent>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.calendar"};
  }
  rpc_port::implcalendar::TizenEntityStatus UpdateEvent(rpc_port::implcalendar::TizenEntityCalendarEvent /*target*/, rpc_port::implcalendar::TizenEntityCalendarEvent /*changes*/, rpc_port::implcalendar::TizenEntityCalendarEvent& /*result*/) override {
    return {false, "Handled by org.tizen.dali.calendar"};
  }

 private:
  CalendarModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class CalendarBgFactory final : public rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase::Factory {
 public:
  explicit CalendarBgFactory(CalendarModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implcalendar::stub::TizenActionCalendar::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<CalendarBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  CalendarModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace calendar_domain
