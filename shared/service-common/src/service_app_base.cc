#include "service_common/service_app_base.h"

#include <charconv>
#include <cstdlib>
#include <cstring>

#include "action_common/state_db_path.h"
#include "action_common/trace_log.h"
#include "service_common/context_activity.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <dlog.h>

#include "action_common/app_data_path.h"
#endif

namespace service_common {
namespace {

std::chrono::milliseconds IdleTimeout(std::chrono::milliseconds fallback) {
  const char* text = std::getenv(kServiceIdleTimeoutEnv);
  if (text == nullptr) return fallback;
  int value = 0;
  const char* end = text + std::strlen(text);
  const auto parsed = std::from_chars(text, end, value);
  if (parsed.ec != std::errc() || parsed.ptr != end || value < 0) {
    action_common::TraceWarnErr("svc_idle_err", kServiceIdleTimeoutEnv,
                                "invalid_timeout");
    return fallback;
  }
  return std::chrono::milliseconds(value);
}

// Host builds have no application data directory.
std::string DataPath() {
#ifdef SERVICE_COMMON_WITH_TIZEN
  return action_common::AppDataPath();
#else
  return {};
#endif
}

#ifdef SERVICE_COMMON_WITH_TIZEN
constexpr const char* kLogTag = "ONEUI_SVC_BASE";

bool CbCreate(void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  return self && self->HandleCreate();
}

void CbTerminate(void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleTerminate();
  }
}

void CbAppControl(app_control_h app_control, void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleAppControl(app_control);
  }
}

void CbLowMemory(app_event_info_h info, void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleLowMemory(info);
  }
}

void CbLowBattery(app_event_info_h info, void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleLowBattery(info);
  }
}

void CbLangChanged(app_event_info_h info, void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleLanguageChanged(info);
  }
}

void CbRegionChanged(app_event_info_h info, void* user_data) {
  auto* self = static_cast<ServiceAppBase*>(user_data);
  if (self) {
    self->HandleRegionFormatChanged(info);
  }
}
#endif

}  // namespace

ServiceAppBase::ServiceAppBase(std::string package_id,
                               std::chrono::milliseconds idle_timeout)
    : package_id_(std::move(package_id)),
      idle_timer_(IdleTimeout(idle_timeout), [this] {
        action_common::TraceOk("svc_idle_exit", package_id_, "");
        OnIdle();
      }) {
  action_common::SetTraceAppId(package_id_);
}

ServiceAppBase::~ServiceAppBase() {
  if (state_ == ServiceLifecycleState::kCreated) {
    HandleTerminate();
  }
  ReleaseResources();
}

bool ServiceAppBase::HandleCreate(const std::string& db_path_override) {
  if (state_ == ServiceLifecycleState::kCreated) {
    return true;
  }
  const std::string db_path = db_path_override.empty()
                                  ? action_common::SharedStateDbPath(DataPath())
                                  : db_path_override;
  if (!state_store_.Open(db_path)) {
    action_common::TraceErr("state_reload_err", "state.db",
                            state_store_.LastError());
#ifdef SERVICE_COMMON_WITH_TIZEN
    dlog_print(DLOG_ERROR, kLogTag, "Failed to open StateStore at %s: %s",
               db_path.c_str(), state_store_.LastError().c_str());
#endif
    action_common::TraceErr("svc_created", package_id_, "state_open_failed");
    state_ = ServiceLifecycleState::kFailed;
    return false;
  }
  action_common::TraceOk("state_reload_ok", "state.db",
                         "gen=" + std::to_string(state_store_.Generation()));
  if (!StartWorker(ipc_host_, db_path)) {
    ReleaseResources();
    action_common::TraceErr("svc_created", package_id_,
                            "ipc_worker_start_failed");
    state_ = ServiceLifecycleState::kFailed;
    return false;
  }
  if (!OnServiceCreate()) {
    // Release stubs/bridge started before the failure, not only the store.
    ReleaseResources();
    action_common::TraceErr("svc_created", package_id_,
                            "OnServiceCreate_failed");
    state_ = ServiceLifecycleState::kFailed;
    return false;
  }
  state_ = ServiceLifecycleState::kCreated;
  action_common::TraceOk("svc_created", package_id_,
                         "gen=" + std::to_string(state_store_.Generation()));
  idle_timer_.Start();
  return true;
}

bool ServiceAppBase::StartWorker(action_common::TidlWorkerHost& host,
                                 const std::string& db_path) {
  if (host.IsRunning()) return true;
  return host.Start(db_path) &&
         host.Install([this](action_common::StateStore&) {
           return std::make_shared<ContextActivity>(idle_timer_);
         });
}

bool ServiceAppBase::InstallTidlBindings(
    const action_common::TidlWorkerHost::Installer& installer) {
  return ipc_host_.Install(installer);
}

bool ServiceAppBase::EnablePluginBridge(PluginHandlerFactory factory,
                                        std::string port_name) {
  if (!factory) {
    return false;
  }
  // The bridge does blocking reads; its own worker keeps them off the stubs.
  if (!StartWorker(bridge_host_, state_store_.Path())) {
    action_common::TraceErr("plugin_ipc_err", "bridge",
                            "bridge_worker_start_failed");
    return false;
  }
  const bool ok =
      bridge_host_.Install([&](action_common::StateStore& worker_store)
                               -> action_common::TidlWorkerHost::Bindings {
        auto server = std::make_shared<PluginBridgeServer>(
            factory(worker_store), std::move(port_name));
        if (!server->Start()) {
          return nullptr;
        }
        return server;
      });
  plugin_bridge_enabled_ = plugin_bridge_enabled_ || ok;
  return ok;
}

void ServiceAppBase::OnIdle() {
#ifdef SERVICE_COMMON_WITH_TIZEN
  dlog_print(DLOG_INFO, kLogTag, "%s: no request, exiting",
             package_id_.c_str());
  service_app_exit();
#endif
}

void ServiceAppBase::ReleaseResources() {
  idle_timer_.Stop();
  bridge_host_.Stop();
  ipc_host_.Stop();
  plugin_bridge_enabled_ = false;
  state_store_.Close();
}

void ServiceAppBase::HandleTerminate() {
  if (state_ != ServiceLifecycleState::kCreated) {
    return;
  }
  // Join the workers first so no stub handler runs during teardown.
  bridge_host_.Stop();
  ipc_host_.Stop();
  plugin_bridge_enabled_ = false;
  OnServiceTerminate();
  ReleaseResources();
  state_ = ServiceLifecycleState::kTerminated;
}

int ServiceAppBase::Run(int argc, char** argv) {
#ifdef SERVICE_COMMON_WITH_TIZEN
  service_app_lifecycle_callback_s cb{};
  cb.create = CbCreate;
  cb.terminate = CbTerminate;
  cb.app_control = CbAppControl;

  app_event_handler_h handlers[5] = {};
  service_app_add_event_handler(&handlers[0], APP_EVENT_LOW_BATTERY,
                                CbLowBattery, this);
  service_app_add_event_handler(&handlers[1], APP_EVENT_LOW_MEMORY, CbLowMemory,
                                this);
  service_app_add_event_handler(&handlers[2], APP_EVENT_LANGUAGE_CHANGED,
                                CbLangChanged, this);
  service_app_add_event_handler(&handlers[3], APP_EVENT_REGION_FORMAT_CHANGED,
                                CbRegionChanged, this);
  const int rc = service_app_main(argc, argv, &cb, this);
  for (auto* h : handlers) {
    if (h != nullptr) {
      service_app_remove_event_handler(h);
    }
  }
  return rc;
#else
  (void)argc;
  (void)argv;
  return HandleCreate() ? 0 : -1;
#endif
}

#ifdef SERVICE_COMMON_WITH_TIZEN
void ServiceAppBase::HandleAppControl(app_control_h app_control) {
  const IdleTimer::Activity request(idle_timer_);
  OnAppControl(app_control);
}

void ServiceAppBase::HandleLowMemory(app_event_info_h /*event_info*/) {}
void ServiceAppBase::HandleLowBattery(app_event_info_h /*event_info*/) {}

void ServiceAppBase::HandleLanguageChanged(app_event_info_h event_info) {
  char* lang = nullptr;
  if (app_event_get_language(event_info, &lang) == APP_ERROR_NONE && lang) {
    OnLocaleChanged(lang);
    free(lang);
  }
}

void ServiceAppBase::HandleRegionFormatChanged(app_event_info_h /*info*/) {}
#endif

}  // namespace service_common
