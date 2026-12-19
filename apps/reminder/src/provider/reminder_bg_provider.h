#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplReminder.h"
#include "model/reminder_model.h"

namespace reminder_domain {

class ReminderBgActionService final : public rpc_port::implreminder::stub::TizenActionReminder::ServiceBase {
 public:
  ReminderBgActionService(std::string sender, std::string instance,
                          ReminderModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implreminder::stub::TizenActionReminder::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implreminder::TizenEntityStatus Add(rpc_port::implreminder::TizenEntityReminder /*reminder*/, std::optional<rpc_port::implreminder::TizenEntityReminder>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.reminder"};
  }
  rpc_port::implreminder::TizenEntityStatus Delete(rpc_port::implreminder::TizenEntityReminder /*reminder*/) override {
    return {false, "Handled by org.tizen.dali.reminder"};
  }
  rpc_port::implreminder::TizenEntityStatus Search(rpc_port::implreminder::TizenEntityReminderQuery /*reminderQuery*/, std::vector<rpc_port::implreminder::TizenEntityReminder>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.reminder"};
  }
  rpc_port::implreminder::TizenEntityStatus Update(rpc_port::implreminder::TizenEntityReminder /*reminder*/, rpc_port::implreminder::TizenEntityReminder& /*result*/) override {
    return {false, "Handled by org.tizen.dali.reminder"};
  }

 private:
  ReminderModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ReminderBgFactory final : public rpc_port::implreminder::stub::TizenActionReminder::ServiceBase::Factory {
 public:
  explicit ReminderBgFactory(ReminderModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implreminder::stub::TizenActionReminder::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<ReminderBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ReminderModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace reminder_domain
