#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace appaccount_domain {

struct AppProfile {
  std::string name;
  std::string image_url;
  std::string rating_system;
  std::string max_rating;
  bool is_current = false;
};

struct SubscriptionPromotion {
  double price = 0.0;
  std::string ends_on;
  std::string duration;
  std::string description;
};

struct SubscriptionInfo {
  std::string state;  // active, trialing, expired
  std::string plan_id;
  std::string plan_name;
  bool has_ads = false;
  std::string started_on;
  std::string expires_on;
  bool auto_renew = true;
  double price = 0.0;
  std::string currency;
  std::string billing_period;
  std::optional<SubscriptionPromotion> promotion;
};

struct SubscriptionPlan {
  std::string id;
  std::string name;
  std::string billing_period;
  double price = 0.0;
  std::string currency;
  bool has_ads = false;
  std::string trial_period;
  std::optional<SubscriptionPromotion> promotion;
};

struct AppAccountInfo {
  bool signed_in = true;
  std::optional<SubscriptionInfo> subscription;
  std::optional<AppProfile> current_profile;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

class AppaccountModel {
 public:
  explicit AppaccountModel(action_common::StateStore& store);

  bool EnsureSeeded();

  AppAccountInfo GetAccount() const;
  std::vector<AppProfile> GetProfiles() const;
  std::optional<AppProfile> GetCurrentProfile() const;
  OpResult SwitchProfile(const std::string& name);

  std::vector<SubscriptionPlan> GetSubscriptionPlans() const;
  OpResult SelectPlan(const std::string& plan_id);
  OpResult SetSignedIn(bool signed_in);

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  bool InsertProfile(const AppProfile& p);
  bool InsertPlan(const SubscriptionPlan& p);

  action_common::StateStore& store_;
};

}  // namespace appaccount_domain
