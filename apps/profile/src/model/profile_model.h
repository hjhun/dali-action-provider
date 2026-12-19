#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace profile_domain {

struct UserProfile {
  std::string name;
  std::string role;  // Family, Kids, Guest, Owner
  std::string image_url;
  bool is_current = false;
  unsigned int color_hex = 0x2563EB;
};

struct OpResult {
  bool success = false;
  std::string reason;
  std::optional<UserProfile> profile;
};

class ProfileModel {
 public:
  explicit ProfileModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::vector<UserProfile> GetProfiles() const;
  std::optional<UserProfile> GetCurrentProfile() const;
  OpResult SwitchProfile(const std::string& name);

  std::string ActiveScreen() const;
  OpResult GoToScreen(const std::string& screen_name);

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  bool InsertProfile(const UserProfile& p);

  action_common::StateStore& store_;
};

}  // namespace profile_domain
