#pragma once

#include <memory>
#include <string>

#include "action_common/state_store.h"
#include "service_common/plugin_bridge_server.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <service_app.h>
#endif

namespace service_common {

enum class ServiceLifecycleState {
  kIdle,
  kCreated,
  kTerminated,
  kFailed,
};

// Pure C++ base class wrapping Tizen service_app_main() lifecycle for
// allowedBackground: true TIDL action providers inside Dual-App or Service
// TPKs.
class ServiceAppBase {
 public:
  explicit ServiceAppBase(std::string package_id);
  virtual ~ServiceAppBase();

  ServiceAppBase(const ServiceAppBase&) = delete;
  ServiceAppBase& operator=(const ServiceAppBase&) = delete;

  const std::string& PackageId() const { return package_id_; }
  ServiceLifecycleState State() const { return state_; }

  action_common::StateStore& Store() { return state_store_; }
  const action_common::StateStore& Store() const { return state_store_; }

  // Invokes service_app_main() on Tizen target builds.
  int Run(int argc, char** argv);

  // Lifecycle entry points (exposed for unit tests and C callbacks).
  bool HandleCreate(const std::string& db_path_override = {});
  void HandleTerminate();

#ifdef SERVICE_COMMON_WITH_TIZEN
  void HandleAppControl(app_control_h app_control);
  void HandleLowMemory(app_event_info_h event_info);
  void HandleLowBattery(app_event_info_h event_info);
  void HandleLanguageChanged(app_event_info_h event_info);
  void HandleRegionFormatChanged(app_event_info_h event_info);
#endif

 protected:
  bool EnablePluginBridge(plugin_common::PluginDispatchFn handler,
                          std::string port_name = kDefaultPluginBridgePort);
  void DisablePluginBridge();

  virtual bool OnServiceCreate() = 0;
  virtual void OnServiceTerminate() {}
  virtual void OnLocaleChanged(const std::string& /*language*/) {}
#ifdef SERVICE_COMMON_WITH_TIZEN
  virtual void OnAppControl(app_control_h /*app_control*/) {}
#endif

 private:
  std::string package_id_;
  ServiceLifecycleState state_ = ServiceLifecycleState::kIdle;
  action_common::StateStore state_store_;
  std::unique_ptr<PluginBridgeServer> plugin_bridge_;
};

}  // namespace service_common
