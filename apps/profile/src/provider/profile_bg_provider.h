#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplProfile.h"
#include "model/profile_model.h"

namespace profile_domain {

inline rpc_port::implprofile::TizenEntityProfile ToEntityProfile(
    const UserProfile& p) {
  rpc_port::implprofile::TizenEntityProfile e;
  e.SetName(p.name);
  if (!p.image_url.empty()) e.SetImageUrl(p.image_url);
  e.SetIsCurrent(p.is_current);
  return e;
}

class ProfileBgActionService final
    : public rpc_port::implprofile::stub::TizenActionProfile::ServiceBase {
 public:
  ProfileBgActionService(std::string sender, std::string instance,
                         ProfileModel& model,
                         std::function<void(const std::string&)> on_change = {})
      : rpc_port::implprofile::stub::TizenActionProfile::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implprofile::TizenEntityStatus GetCurrentProfile(
      std::optional<rpc_port::implprofile::TizenEntityProfile>& result)
      override {
    const auto cur = model_.GetCurrentProfile();
    if (!cur.has_value()) {
      result.reset();
      return {false, "unavailable: no active profile"};
    }
    result = ToEntityProfile(*cur);
    model_.RecordAction("BG.GetCurrentProfile", cur->name);
    if (on_change_) on_change_("GetCurrentProfile");
    return {true, ""};
  }

  rpc_port::implprofile::TizenEntityStatus GetProfiles(
      std::vector<rpc_port::implprofile::TizenEntityProfile>& result) override {
    result.clear();
    for (const auto& p : model_.GetProfiles()) {
      result.push_back(ToEntityProfile(p));
    }
    model_.RecordAction("BG.GetProfiles", std::to_string(result.size()));
    if (on_change_) on_change_("GetProfiles");
    return {true, ""};
  }

  rpc_port::implprofile::TizenEntityStatus GoToScreen(
      rpc_port::implprofile::TizenEntityProfileScreen /*profileScreen*/)
      override {
    return {false, "Handled by org.tizen.dali.profile"};
  }

  rpc_port::implprofile::TizenEntityStatus SwitchProfile(
      rpc_port::implprofile::TizenEntityProfile profile,
      std::optional<rpc_port::implprofile::TizenEntityProfile>& result)
      override {
    const std::string name = profile.GetName().value_or("");
    const auto r = model_.SwitchProfile(name);
    if (!r.success) return {false, r.reason};
    if (r.profile.has_value()) result = ToEntityProfile(*r.profile);
    model_.RecordAction("BG.SwitchProfile", r.profile ? r.profile->name : name);
    if (on_change_) on_change_("SwitchProfile");
    return {true, r.reason};
  }

 private:
  ProfileModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ProfileBgFactory final : public rpc_port::implprofile::stub::
                                   TizenActionProfile::ServiceBase::Factory {
 public:
  explicit ProfileBgFactory(
      ProfileModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implprofile::stub::TizenActionProfile::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ProfileBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ProfileModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace profile_domain
