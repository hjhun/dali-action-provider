#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplProfile.h"
#include "model/profile_model.h"

namespace profile_domain {

class ProfileFgActionService final
    : public rpc_port::implprofile::stub::TizenActionProfile::ServiceBase {
 public:
  ProfileFgActionService(std::string sender, std::string instance,
                         ProfileModel& model,
                         std::function<void(const std::string&)> on_change = {})
      : rpc_port::implprofile::stub::TizenActionProfile::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implprofile::TizenEntityStatus GetCurrentProfile(
      std::optional<rpc_port::implprofile::TizenEntityProfile>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.profile.service"};
  }
  rpc_port::implprofile::TizenEntityStatus GetProfiles(
      std::vector<rpc_port::implprofile::TizenEntityProfile>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.profile.service"};
  }

  rpc_port::implprofile::TizenEntityStatus GoToScreen(
      rpc_port::implprofile::TizenEntityProfileScreen profileScreen) override {
    const std::string screen = profileScreen.GetName();
    const auto r = model_.GoToScreen(screen);
    if (!r.success) return {false, r.reason};
    model_.RecordAction("FG.GoToScreen", screen);
    if (on_change_) on_change_("GoToScreen");
    return {true, r.reason};
  }

  rpc_port::implprofile::TizenEntityStatus SwitchProfile(
      rpc_port::implprofile::TizenEntityProfile /*profile*/,
      std::optional<rpc_port::implprofile::TizenEntityProfile>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.profile.service"};
  }

 private:
  ProfileModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ProfileFgFactory final : public rpc_port::implprofile::stub::
                                   TizenActionProfile::ServiceBase::Factory {
 public:
  explicit ProfileFgFactory(
      ProfileModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implprofile::stub::TizenActionProfile::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ProfileFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ProfileModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace profile_domain
