#pragma once

#include <appfw/dali_application.h>
#include <dali/public-api/actors/actor.h>
#include <dali/public-api/adaptor-framework/window.h>
#include <dali/public-api/signals/connection-tracker.h>

#include <atomic>
#include <functional>
#include <memory>
#include <map>
#include <string>

#include "action_common/annotated_view_registry.h"
#include "action_common/coalesced_task.h"
#include "action_common/state_store.h"
#include "action_common/tidl_worker_host.h"
#include "oneui_dali/tokens.h"

namespace action_common {

// What an app tells about one of its views. Bounds and focus are not part of
// it: they are read from the actor when an agent asks.
struct ViewAnnotation {
  std::string id;
  std::string type;
  std::string description;
  std::string name;
  std::string role;  // See IsCanonicalViewRole().
  std::string value;
  bool is_enabled = true;
};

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
  // StateStore WAL. Not invoked for writes through Store(): the app refreshes
  // itself after its own writes.
  virtual void OnExternalStateChanged() {}
  virtual void OnLocaleUpdated() {}
  // Shows the current state. May destroy and rebuild any of its views.
  virtual void RefreshContent() = 0;

  // Calls RefreshContent() from the main loop, once for all requests made
  // until then, and gives the focus back to the view that had it. May be
  // called from any thread. Does nothing after OnTerminate().
  void ScheduleRefresh() { refresh_.Schedule(); }

  // Helper to configure dali-ui-components style sheet with One UI tokens.
  // Call before Run().
  void ConfigureOneUi();

  // Annotates the view shown by actor for the Common_View actions. An empty
  // actor means the view is currently not shown.
  bool AnnotateView(Dali::Actor actor, ViewAnnotation annotation);

  // Creates TIDL stubs (and their worker-side models) on the tizen-core TIDL
  // worker thread so rpc-port requests never run on the DALi main loop. The
  // installer receives the worker-owned StateStore. Stub handlers must not
  // touch DALi objects; use PostToUi() for UI effects.
  bool InstallTidlBindings(const TidlWorkerHost::Installer& installer);

  // Marshals fn onto the DALi/GLib main loop. Dropped after OnTerminate().
  void PostToUi(std::function<void()> fn);

 private:
  void StartStateWatcher(const std::string& db_path);
  void OnStateFileChanged();
  void RefreshKeepingFocus();
  // Ends worker access to the UI thread, then the worker and the watcher.
  void StopBackgroundWork();

  std::string package_id_;
  oneui_dali::OneUiTokens tokens_;
  oneui_dali::OneUiStrings strings_;
  AnnotatedViewRegistry view_registry_;
  StateStore state_store_;
  StateWatcher state_watcher_;
  ExternalChangeDetector external_changes_{state_store_};
  std::shared_ptr<std::atomic<bool>> alive_;
  // Coalesces inotify bursts (db + -wal writes) into one generation check.
  CoalescedTask state_sync_;
  CoalescedTask refresh_;
  std::map<std::string, Dali::Actor> annotated_actors_;
  Dali::ConnectionTracker focus_tracker_;
  // Declared last: stopped before the registry/store it serves are destroyed.
  TidlWorkerHost tidl_host_{"tidl-worker"};
};

}  // namespace action_common
