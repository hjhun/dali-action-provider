#include "action_common/oneui_app_base.h"

#ifdef ACTION_COMMON_WITH_DALI
#include <app_common.h>
#include <dali-ui-components/public-api/components-ui-config.h>
#include <dali-ui-foundation/public-api/focus-manager/focus-manager.h>
#include <dlog.h>
#include <glib.h>

#include <cstdlib>

#include "action_common/trace_log.h"
#include "oneui_dali/style_sheet.h"
#include "oneui_dali/trace_hook.h"
#endif

namespace action_common {

std::string ResolveSharedStateDbPath(const std::string& package_id,
                                     const std::string& db_filename) {
#ifdef ACTION_COMMON_WITH_DALI
  char* data_path = app_get_data_path();
  if (data_path != nullptr && data_path[0] != '\0') {
    std::string full(data_path);
    std::free(data_path);
    if (!full.empty() && full.back() != '/') {
      full.push_back('/');
    }
    return full + db_filename;
  }
  std::free(data_path);
#endif
  return "/opt/usr/home/owner/apps_rw/" + package_id + "/data/" + db_filename;
}

#ifdef ACTION_COMMON_WITH_DALI
namespace {
constexpr const char* kLogTag = "ONEUI_APP_BASE";

struct IdleNotifyCtx {
  std::shared_ptr<std::atomic<bool>> alive;
  std::function<void()> fn;
};

gboolean DispatchIdleNotify(gpointer data) {
  std::unique_ptr<IdleNotifyCtx> ctx(static_cast<IdleNotifyCtx*>(data));
  if (ctx->alive && ctx->alive->load() && ctx->fn) {
    ctx->fn();
  }
  return G_SOURCE_REMOVE;
}
}  // namespace

OneUiAppBase::OneUiAppBase(int argc, char** argv, std::string package_id,
                           oneui_dali::OneUiTheme theme)
    : tizen_appfw::DaliApplication(argc, argv),
      package_id_(std::move(package_id)),
      tokens_(oneui_dali::OneUiTokens::ForTheme(theme)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {
  SetTraceAppId(package_id_);
  oneui_dali::SetUiTraceCallback(
      [](const std::string& event, const std::string& target,
         const std::string& status, const std::string& detail) {
        if (status == "err") {
          TraceErr(event, target, detail);
        } else {
          TraceOk(event, target, detail);
        }
      });
}

OneUiAppBase::~OneUiAppBase() {
  alive_->store(false);
  tidl_host_.Stop();
  state_watcher_.Stop();
  oneui_dali::SetUiTraceCallback(nullptr);
}

void OneUiAppBase::ConfigureOneUi() {
  auto config = Dali::Ui::Components::UiConfig::New();
  oneui_dali::ApplyOneUiStyleSheet(config, tokens_.theme);
  config.Apply();
}

bool OneUiAppBase::OnCreate() {
  SetTraceAppId(package_id_);
  strings_.SetLocaleFromEnvironment();
  const std::string db_path = ResolveSharedStateDbPath(package_id_);
  if (!state_store_.Open(db_path)) {
    TraceErr("state_reload_err", "state.db", state_store_.LastError());
    dlog_print(DLOG_ERROR, kLogTag, "Failed to open StateStore at %s: %s",
               db_path.c_str(), state_store_.LastError().c_str());
    return false;
  }
  last_seen_generation_ = state_store_.Generation();
  TraceOk("state_reload_ok", "state.db",
          "gen=" + std::to_string(last_seen_generation_));

  state_watcher_.Start(db_path, [this]() {
    // Coalesce inotify bursts (db + -wal writes) into one generation check.
    if (state_sync_pending_.exchange(true)) {
      return;
    }
    PostToUi([this]() {
      state_sync_pending_.store(false);
      const uint64_t current = state_store_.Generation();
      if (current != last_seen_generation_) {
        last_seen_generation_ = current;
        TraceOk("ui_state_synced", "state.db",
                "gen=" + std::to_string(current));
        OnExternalStateChanged();
      }
    });
  });

  if (!tidl_host_.Start(db_path)) {
    TraceErr("ui_created", package_id_, "tidl_worker_start_failed");
    state_watcher_.Stop();
    return false;
  }

  if (!OnUiCreate()) {
    TraceErr("ui_created", package_id_, "OnUiCreate_failed");
    tidl_host_.Stop();
    state_watcher_.Stop();
    return false;
  }

  auto focus_mgr = Dali::Ui::FocusManager::Get();
  if (focus_mgr) {
    focus_mgr.FocusChangedSignal().Connect(
        &focus_tracker_, [](Dali::Ui::View /*prev*/, Dali::Ui::View current) {
          std::string target = "none";
          if (current) {
            Dali::String name =
                current.GetProperty<Dali::String>(Dali::Actor::Property::NAME);
            if (!name.Empty()) {
              target = name.CStr();
            } else {
              target = "view";
            }
          }
          TraceOk("ui_focus_changed", target, "");
        });
  }

  TraceOk("ui_created", package_id_,
          "gen=" + std::to_string(last_seen_generation_));
  return true;
}

bool OneUiAppBase::InstallTidlBindings(
    const TidlWorkerHost::Installer& installer) {
  return tidl_host_.Install(installer);
}

void OneUiAppBase::PostToUi(std::function<void()> fn) {
  if (!fn || !alive_->load()) {
    return;
  }
  g_idle_add(&DispatchIdleNotify, new IdleNotifyCtx{alive_, std::move(fn)});
}

void OneUiAppBase::OnTerminate() {
  alive_->store(false);
  // Join the TIDL worker before UI objects that its handlers reference die.
  tidl_host_.Stop();
  state_watcher_.Stop();
  state_store_.Close();
  TraceOk("ui_terminated", package_id_, "");
  oneui_dali::SetUiTraceCallback(nullptr);
  tizen_appfw::DaliApplication::OnTerminate();
}

void OneUiAppBase::OnLanguageChanged(const Dali::String& language) {
  strings_.SetLocaleFromTag(language.CStr());
  OnLocaleUpdated();
}
#endif

}  // namespace action_common
