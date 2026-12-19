#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplAppAccount.h"
#include "model/appaccount_model.h"

namespace appaccount_domain {

class AppaccountFgActionService final : public rpc_port::implappaccount::stub::
                                            TizenActionAppAccount::ServiceBase {
 public:
  AppaccountFgActionService(
      std::string sender, std::string instance, AppaccountModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implappaccount::stub::TizenActionAppAccount::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implappaccount::TizenEntityStatus Get(
      rpc_port::implappaccount::TizenEntityAppAccount& /*result*/) override {
    return {false, "Handled by org.tizen.dali.appaccount.service"};
  }
  rpc_port::implappaccount::TizenEntityStatus GetProfiles(
      std::vector<rpc_port::implappaccount::TizenEntityAppProfile>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.appaccount.service"};
  }
  rpc_port::implappaccount::TizenEntityStatus SwitchProfile(
      rpc_port::implappaccount::TizenEntityAppProfile appProfile) override {
    const std::string name = appProfile.GetName();
    const auto r = model_.SwitchProfile(name);
    if (!r.success) return {false, r.reason};
    model_.RecordAction("FG.SwitchProfile", name);
    if (on_change_) on_change_("SwitchProfile");
    return {true, r.reason};
  }
  rpc_port::implappaccount::TizenEntityStatus GetSubscriptionPlans(
      std::vector<
          rpc_port::implappaccount::TizenEntitySubscriptionPlan>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.appaccount.service"};
  }

 private:
  AppaccountModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class AppaccountFgFactory final
    : public rpc_port::implappaccount::stub::TizenActionAppAccount::
          ServiceBase::Factory {
 public:
  explicit AppaccountFgFactory(
      AppaccountModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implappaccount::stub::TizenActionAppAccount::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<AppaccountFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  AppaccountModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace appaccount_domain
