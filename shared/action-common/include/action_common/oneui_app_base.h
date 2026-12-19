#pragma once

#include <functional>
#include <memory>
#include <string>

#include "action_common/annotated_view_registry.h"
#include "action_common/state_store.h"
#include "action_common/tidl_worker_host.h"
#include "oneui_dali/tokens.h"

#ifdef ACTION_COMMON_WITH_DALI
#include <appfw/dali_application.h>
#include <dali/public-api/adaptor-framework/window.h>
#include <dali/public-api/signals/connection-tracker.h>
#endif

namespace action_common {

// Helper to resolve the shared TPK data directory path for SQLite WAL storage.
std::string ResolveSharedStateDbPath(
    const std::string& package_id, const std::string& db_filename = "state.db");

#ifdef ACTION_COMMON_WITH_DALI
// Base class for all DALi One UI Action Provider UI applications.
// Owns AnnotatedViewRegistry (for Common_Tizen.Action.View_*), SQLite WAL
// StateStore + StateWatcher (marshaled onto GLib main loop), and One UI theme
// / localization helpers.
class OneUiAppBase : public tizen_appfw::DaliApplication {
 public:
  OneUiAppBase(int argc, char** argv, std::string package_id,
               oneui_dali::OneUiTheme theme = oneui_dali::OneUiTheme::kLight);
  ~OneUiAppBase() override;

  AnnotatedViewRegistry& ViewRegistry() { return view_registry_; }
  const AnnotatedViewRegistry& ViewRegistry() const { return view_registry_; }

  StateStore& Store() { return state_store_; }
  const StateStore& Store() const { return state_store_; }

  const oneui_dali::OneUiTokens& Tokens() const { return tokens_; }
  oneui_dali::OneUiStrings& Strings() { return strings_; }
  const oneui_dali::OneUiStrings& Strings() const { return strings_; }
  const std::string& PackageId() const { return package_id_; }

 protected:
  // Calls OnUiCreate() after opening StateStore, initializing OneUiStrings from
  // the process locale, starting StateWatcher and the TIDL worker thread.
  bool OnCreate() override;
  void OnTerminate() override;
  void OnLanguageChanged(const Dali::String& language) override;

  virtual bool OnUiCreate() = 0;
  // Invoked on the main thread when another process (Service/Plugin) updates
  // StateStore WAL.
  virtual void OnExternalStateChanged() {}
  virtual void OnLocaleUpdated() {}

  // Helper to configure dali-ui-components style sheet with One UI tokens.
  // Call before Run().
  void ConfigureOneUi();

  // Creates TIDL stubs (and their worker-side models) on the tizen-core TIDL
  // worker thread so rpc-port requests never run on the DALi main loop. The
  // installer receives the worker-owned StateStore. Stub handlers must not
  // touch DALi objects; use PostToUi() for UI effects.
  bool InstallTidlBindings(const TidlWorkerHost::Installer& installer);

  // Marshals fn onto the DALi/GLib main loop. Dropped after OnTerminate().
  void PostToUi(std::function<void()> fn);

 private:
  std::string package_id_;
  oneui_dali::OneUiTokens tokens_;
  oneui_dali::OneUiStrings strings_;
  AnnotatedViewRegistry view_registry_;
  StateStore state_store_;
  StateWatcher state_watcher_;
  uint64_t last_seen_generation_ = 0;
  std::shared_ptr<std::atomic<bool>> alive_;
  std::atomic<bool> state_sync_pending_{false};
  Dali::ConnectionTracker focus_tracker_;
  // Declared last: stopped before the registry/store it serves are destroyed.
  TidlWorkerHost tidl_host_{"tidl-worker"};
};
#endif

}  // namespace action_common
