#pragma once

#include <dlog.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplReminder.h"
#include "model/reminder_model.h"

namespace reminder_domain {

namespace detail {

inline rpc_port::implreminder::TizenEntityReminder ToWireReminder(
    const ReminderItem& it) {
  rpc_port::implreminder::TizenEntityReminder w;
  w.SetId(it.id);
  if (!it.extra.empty()) w.SetExtra(it.extra);
  w.SetTitle(it.title);
  if (!it.due_date.empty()) w.SetDueDate(it.due_date);
  if (!it.note.empty()) w.SetNote(it.note);
  w.SetState(it.state);
  w.SetIsAllDay(it.is_all_day);
  w.SetCategoryId(it.category_id);
  w.SetCategoryName(it.category_name);
  if (!it.source_app_id.empty()) w.SetSourceAppId(it.source_app_id);
  if (!it.external_id.empty()) w.SetExternalId(it.external_id);
  if (!it.notification_body.empty())
    w.SetNotificationBody(it.notification_body);
  if (it.repeat.has_value()) {
    rpc_port::implreminder::TizenEntityReminderRepeat rep;
    rep.SetTimeRepeat(it.repeat->time_repeat);
    rep.SetTimeRepeatInterval(it.repeat->interval);
    if (it.repeat->count > 0) rep.SetTimeRepeatCount(it.repeat->count);
    if (!it.repeat->end_date.empty())
      rep.SetTimeRepeatEndDate(it.repeat->end_date);
    w.SetRepeat(std::move(rep));
  }
  return w;
}

inline ReminderItem FromWireReminder(
    const rpc_port::implreminder::TizenEntityReminder& w) {
  ReminderItem it;
  it.id = w.GetId().value_or("");
  it.extra = w.GetExtra().value_or("");
  it.title = w.GetTitle().value_or("");
  it.due_date = w.GetDueDate().value_or("");
  it.note = w.GetNote().value_or("");
  it.state = w.GetState().value_or("");
  it.is_all_day = w.GetIsAllDay().value_or(false);
  it.category_id = w.GetCategoryId().value_or("personal");
  it.category_name = w.GetCategoryName().value_or("Personal");
  it.source_app_id = w.GetSourceAppId().value_or("");
  it.external_id = w.GetExternalId().value_or("");
  it.notification_body = w.GetNotificationBody().value_or("");
  if (w.GetRepeat().has_value()) {
    const auto& r = *w.GetRepeat();
    it.repeat =
        ReminderRepeat{r.GetTimeRepeat(), r.GetTimeRepeatInterval().value_or(1),
                       r.GetTimeRepeatCount().value_or(0),
                       r.GetTimeRepeatEndDate().value_or("")};
  }
  return it;
}

inline ReminderPatch PatchFromWireReminder(
    const rpc_port::implreminder::TizenEntityReminder& w) {
  ReminderPatch p;
  p.id = w.GetId().value_or("");
  p.title = w.GetTitle();
  p.due_date = w.GetDueDate();
  p.note = w.GetNote();
  p.state = w.GetState();
  p.is_all_day = w.GetIsAllDay();
  p.category_id = w.GetCategoryId();
  p.category_name = w.GetCategoryName();
  p.source_app_id = w.GetSourceAppId();
  p.external_id = w.GetExternalId();
  p.notification_body = w.GetNotificationBody();
  p.extra = w.GetExtra();
  if (w.GetRepeat().has_value()) {
    const auto& r = *w.GetRepeat();
    p.repeat =
        ReminderRepeat{r.GetTimeRepeat(), r.GetTimeRepeatInterval().value_or(1),
                       r.GetTimeRepeatCount().value_or(0),
                       r.GetTimeRepeatEndDate().value_or("")};
  }
  return p;
}

}  // namespace detail

class ReminderBgActionService final
    : public rpc_port::implreminder::stub::TizenActionReminder::ServiceBase {
 public:
  ReminderBgActionService(
      std::string sender, std::string instance, ReminderModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implreminder::stub::TizenActionReminder::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implreminder::TizenEntityStatus Add(
      rpc_port::implreminder::TizenEntityReminder reminder,
      std::optional<rpc_port::implreminder::TizenEntityReminder>& result)
      override {
    ReminderItem created;
    const auto r = model_.Add(detail::FromWireReminder(reminder), created);
    dlog_print(DLOG_INFO, "DALI_REMINDER_SVC", "BG Add(%s) -> ok=%d (%s)",
               created.id.c_str(), r.success ? 1 : 0, r.reason.c_str());
    if (!r.success) {
      result.reset();
      return {false, r.reason};
    }
    result = detail::ToWireReminder(created);
    if (on_change_) on_change_("Add");
    return {true, ""};
  }

  rpc_port::implreminder::TizenEntityStatus Delete(
      rpc_port::implreminder::TizenEntityReminder reminder) override {
    const std::string id = reminder.GetId().value_or("");
    const auto r = model_.Delete(id);
    dlog_print(DLOG_INFO, "DALI_REMINDER_SVC", "BG Delete(%s) -> ok=%d (%s)",
               id.c_str(), r.success ? 1 : 0, r.reason.c_str());
    if (r.success && on_change_) on_change_("Delete");
    return {r.success, r.reason};
  }

  rpc_port::implreminder::TizenEntityStatus Search(
      rpc_port::implreminder::TizenEntityReminderQuery reminderQuery,
      std::vector<rpc_port::implreminder::TizenEntityReminder>& result)
      override {
    ReminderQuery q;
    q.keyword = reminderQuery.GetKeyword();
    q.start_date = reminderQuery.GetStartDate();
    q.end_date = reminderQuery.GetEndDate();
    q.state = reminderQuery.GetState();
    q.category_id = reminderQuery.GetCategoryId();
    q.source_app_id = reminderQuery.GetSourceAppId();
    q.external_id = reminderQuery.GetExternalId();
    q.limit = reminderQuery.GetLimit().value_or(50);

    const auto items = model_.Search(q);
    result.clear();
    result.reserve(items.size());
    for (const auto& it : items) {
      result.push_back(detail::ToWireReminder(it));
    }
    dlog_print(DLOG_INFO, "DALI_REMINDER_SVC", "BG Search -> %zu item(s)",
               result.size());
    model_.RecordAction("Search", std::to_string(result.size()) + " match(es)");
    return {true, ""};
  }

  rpc_port::implreminder::TizenEntityStatus Update(
      rpc_port::implreminder::TizenEntityReminder reminder,
      rpc_port::implreminder::TizenEntityReminder& result) override {
    ReminderItem updated;
    const auto r =
        model_.Update(detail::PatchFromWireReminder(reminder), updated);
    dlog_print(DLOG_INFO, "DALI_REMINDER_SVC", "BG Update(%s) -> ok=%d (%s)",
               updated.id.c_str(), r.success ? 1 : 0, r.reason.c_str());
    if (!r.success) {
      return {false, r.reason};
    }
    result = detail::ToWireReminder(updated);
    if (on_change_) on_change_("Update");
    return {true, ""};
  }

 private:
  ReminderModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ReminderBgFactory final : public rpc_port::implreminder::stub::
                                    TizenActionReminder::ServiceBase::Factory {
 public:
  explicit ReminderBgFactory(
      ReminderModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implreminder::stub::TizenActionReminder::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ReminderBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ReminderModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace reminder_domain
