#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplAppAccount.h"
#include "model/appaccount_model.h"

namespace appaccount_domain {

inline rpc_port::implappaccount::TizenEntityAppProfile ToEntityProfile(
    const AppProfile& p) {
  rpc_port::implappaccount::TizenEntityAppProfile e;
  e.SetName(p.name);
  if (!p.image_url.empty()) e.SetImageUrl(p.image_url);
  if (!p.rating_system.empty()) e.SetRatingSystem(p.rating_system);
  if (!p.max_rating.empty()) e.SetMaxRating(p.max_rating);
  e.SetIsCurrent(p.is_current);
  return e;
}

inline rpc_port::implappaccount::TizenEntitySubscriptionPromotion ToEntityPromo(
    const SubscriptionPromotion& pr) {
  rpc_port::implappaccount::TizenEntitySubscriptionPromotion e;
  e.SetPrice(pr.price);
  if (!pr.ends_on.empty()) e.SetEndsOn(pr.ends_on);
  if (!pr.duration.empty()) e.SetDuration(pr.duration);
  if (!pr.description.empty()) e.SetDescription(pr.description);
  return e;
}

inline rpc_port::implappaccount::TizenEntitySubscriptionPlan ToEntityPlan(
    const SubscriptionPlan& pl) {
  rpc_port::implappaccount::TizenEntitySubscriptionPlan e;
  e.SetName(pl.name);
  e.SetBillingPeriod(pl.billing_period);
  e.SetPrice(pl.price);
  e.SetCurrency(pl.currency);
  e.SetHasAds(pl.has_ads);
  if (!pl.trial_period.empty()) e.SetTrialPeriod(pl.trial_period);
  if (pl.promotion.has_value()) e.SetPromotion(ToEntityPromo(*pl.promotion));
  return e;
}

inline rpc_port::implappaccount::TizenEntityAppAccount ToEntityAccount(
    const AppAccountInfo& info) {
  rpc_port::implappaccount::TizenEntityAppAccount e;
  e.SetSignedIn(info.signed_in);
  if (info.current_profile.has_value()) {
    e.SetCurrentProfile(ToEntityProfile(*info.current_profile));
  }
  if (info.subscription.has_value()) {
    rpc_port::implappaccount::TizenEntitySubscription s;
    s.SetState(info.subscription->state);
    s.SetPlanId(info.subscription->plan_id);
    s.SetPlanName(info.subscription->plan_name);
    s.SetHasAds(info.subscription->has_ads);
    s.SetStartedOn(info.subscription->started_on);
    s.SetExpiresOn(info.subscription->expires_on);
    s.SetAutoRenew(info.subscription->auto_renew);
    s.SetPrice(info.subscription->price);
    s.SetCurrency(info.subscription->currency);
    s.SetBillingPeriod(info.subscription->billing_period);
    if (info.subscription->promotion.has_value()) {
      s.SetPromotion(ToEntityPromo(*info.subscription->promotion));
    }
    e.SetSubscription(std::move(s));
  }
  return e;
}

class AppaccountBgActionService final : public rpc_port::implappaccount::stub::
                                            TizenActionAppAccount::ServiceBase {
 public:
  AppaccountBgActionService(
      std::string sender, std::string instance, AppaccountModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implappaccount::stub::TizenActionAppAccount::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implappaccount::TizenEntityStatus Get(
      rpc_port::implappaccount::TizenEntityAppAccount& result) override {
    const auto info = model_.GetAccount();
    result = ToEntityAccount(info);
    model_.RecordAction("BG.Get", info.signed_in ? "signed_in" : "signed_out");
    if (on_change_) on_change_("Get");
    return {true, ""};
  }

  rpc_port::implappaccount::TizenEntityStatus GetProfiles(
      std::vector<rpc_port::implappaccount::TizenEntityAppProfile>& result)
      override {
    result.clear();
    for (const auto& p : model_.GetProfiles()) {
      result.push_back(ToEntityProfile(p));
    }
    model_.RecordAction("BG.GetProfiles", std::to_string(result.size()));
    if (on_change_) on_change_("GetProfiles");
    return {true, ""};
  }

  rpc_port::implappaccount::TizenEntityStatus SwitchProfile(
      rpc_port::implappaccount::TizenEntityAppProfile /*appProfile*/) override {
    return {false, "Handled by org.tizen.dali.appaccount"};
  }

  rpc_port::implappaccount::TizenEntityStatus GetSubscriptionPlans(
      std::vector<rpc_port::implappaccount::TizenEntitySubscriptionPlan>&
          result) override {
    result.clear();
    for (const auto& pl : model_.GetSubscriptionPlans()) {
      result.push_back(ToEntityPlan(pl));
    }
    model_.RecordAction("BG.GetSubscriptionPlans",
                        std::to_string(result.size()));
    if (on_change_) on_change_("GetSubscriptionPlans");
    return {true, ""};
  }

 private:
  AppaccountModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class AppaccountBgFactory final
    : public rpc_port::implappaccount::stub::TizenActionAppAccount::
          ServiceBase::Factory {
 public:
  explicit AppaccountBgFactory(
      AppaccountModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implappaccount::stub::TizenActionAppAccount::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<AppaccountBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  AppaccountModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace appaccount_domain
