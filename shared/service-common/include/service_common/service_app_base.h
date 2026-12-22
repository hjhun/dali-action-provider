#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include "action_common/state_store.h"
#include "action_common/tidl_worker_host.h"
#include "service_common/idle_timer.h"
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

// How long a service stays without a request before it exits.
constexpr std::chrono::milliseconds kDefaultServiceIdleTimeout{60000};
// Overrides the timeout of every service: milliseconds, 0 to never exit.
constexpr const char* kServiceIdleTimeoutEnv = "ACTION_SERVICE_IDLE_TIMEOUT_MS";

// Pure C++ base class wrapping Tizen service_app_main() lifecycle for
// allowedBackground: true TIDL action providers inside Dual-App or Service
// TPKs.
//
// TIDL stubs and the plugin bridge run on two separate tizen-core worker
// threads, each with its own StateStore connection, so a slow bridge caller
// cannot delay TIDL actions. Store() belongs to the main thread.
//
// The service exits when neither worker has handled anything for the idle
// timeout. The next request starts it again: connecting to an rpc-port of an
// app that is not running launches it. A request counts as handled when its
// callback returns; work that a handler leaves to another thread is not seen.
class ServiceAppBase {
 public:
  // Builds the plugin dispatch handler on the bridge worker thread. The handler
  // may capture models created over worker_store.
  using PluginHandlerFactory = std::function<plugin_common::PluginDispatchFn(
      action_common::StateStore& worker_store)>;

  explicit ServiceAppBase(
      std::string package_id,
      std::chrono::milliseconds idle_timeout = kDefaultServiceIdleTimeout);
  virtual ~ServiceAppBase();

  ServiceAppBase(const ServiceAppBase&) = delete;
  ServiceAppBase& operator=(const ServiceAppBase&) = delete;

  const std::string& PackageId() const { return package_id_; }
  ServiceLifecycleState State() const { return state_; }

  action_common::StateStore& Store() { return state_store_; }
  const action_common::StateStore& Store() const { return state_store_; }

  bool IsIpcWorkerRunning() const { return ipc_host_.IsRunning(); }
  bool IsPluginBridgeEnabled() const { return plugin_bridge_enabled_; }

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
  // Creates TIDL stubs on the IPC worker thread (see TidlWorkerHost).
  bool InstallTidlBindings(
      const action_common::TidlWorkerHost::Installer& installer);

  // Starts the package-owned rpc-port plugin bridge on its own worker.
  bool EnablePluginBridge(PluginHandlerFactory factory,
                          std::string port_name = kDefaultPluginBridgePort);

  virtual bool OnServiceCreate() = 0;
  virtual void OnServiceTerminate() {}
  virtual void OnLocaleChanged(const std::string& /*language*/) {}
  // Runs on the main thread after the idle timeout. Exits the service.
  virtual void OnIdle();
#ifdef SERVICE_COMMON_WITH_TIZEN
  virtual void OnAppControl(app_control_h /*app_control*/) {}
#endif

 private:
  // Starts host with its thread observed by the idle timer.
  bool StartWorker(action_common::TidlWorkerHost& host,
                   const std::string& db_path);
  void ReleaseResources();

  std::string package_id_;
  ServiceLifecycleState state_ = ServiceLifecycleState::kIdle;
  action_common::StateStore state_store_;
  bool plugin_bridge_enabled_ = false;
  IdleTimer idle_timer_;
  // Declared last: joined before the main-thread store and the idle timer,
  // which the workers use, are destroyed.
  action_common::TidlWorkerHost bridge_host_{"bridge-worker"};
  action_common::TidlWorkerHost ipc_host_{"ipc-worker"};
};

}  // namespace service_common
