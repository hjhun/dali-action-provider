#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace securitycenter_domain {

struct AppPermission {
  std::string app_name;
  bool camera_allowed = false;
  bool mic_allowed = false;
};

struct OpResult {
  bool success = false;
  std::string reason;
  std::string panel;
  std::string selected_app;
};

// Upper bound in bytes for the AppName argument of an AppControl action.
constexpr std::size_t kMaxAppNameBytes = 128;

// Builds the __K_ACTION_RESULT JSON sent back to the Action framework.
std::string SerializeAppControlResult(const OpResult& result);

class SecuritycenterModel {
 public:
  explicit SecuritycenterModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::string ActivePanel() const;
  std::string SelectedApp() const;
  OpResult SetActivePanel(const std::string& panel);

  std::vector<AppPermission> ListPermissions() const;
  OpResult SetCameraPermission(const std::string& app_name, bool allowed);
  OpResult SetMicPermission(const std::string& app_name, bool allowed);
  OpResult HandleAppControl(const std::string& action_name,
                            const std::string& app_name);

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  bool UpsertPermission(const AppPermission& p);

  action_common::StateStore& store_;
};

}  // namespace securitycenter_domain
