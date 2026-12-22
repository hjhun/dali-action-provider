#include "action_common/oneui_app_base.h"

#include <dali-ui-components/public-api/components-ui-config.h>
#include <dali-ui-foundation/public-api/focus-manager/focus-manager.h>
#include <dlog.h>
#include <glib.h>

#include <utility>

#include "action_common/app_data_path.h"
#include "action_common/focus_path.h"
#include "action_common/state_db_path.h"
#include "action_common/trace_log.h"
#include "action_common/view_state_reader.h"
#include "dali_focus_tree.h"
#include "oneui_dali/style_sheet.h"
#include "oneui_dali/trace_hook.h"

namespace action_common {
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
      alive_(std::make_shared<std::atomic<bool>>(true)),
      state_sync_([this](std::function<void()> fn) { PostToUi(std::move(fn)); },
                  [this] { OnStateFileChanged(); }),
      refresh_([this](std::function<void()> fn) { PostToUi(std::move(fn)); },
               [this] { RefreshKeepingFocus(); }) {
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
  StopBackgroundWork();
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
  const std::string db_path = SharedStateDbPath(AppDataPath());
  if (!state_store_.Open(db_path)) {
    TraceErr("state_reload_err", "state.db", state_store_.LastError());
    dlog_print(DLOG_ERROR, kLogTag, "Failed to open StateStore at %s: %s",
               db_path.c_str(), state_store_.LastError().c_str());
    return false;
  }
  external_changes_.Reset();
  TraceOk("state_reload_ok", "state.db",
          "gen=" + std::to_string(external_changes_.Generation()));

  StartStateWatcher(db_path);
  view_registry_.AttachUiThread(
      [this](std::function<void()> fn) { PostToUi(std::move(fn)); });

  if (!tidl_host_.Start(db_path)) {
    TraceErr("ui_created", package_id_, "tidl_worker_start_failed");
    StopBackgroundWork();
    return false;
  }

  if (!OnUiCreate()) {
    TraceErr("ui_created", package_id_, "OnUiCreate_failed");
    StopBackgroundWork();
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
          "gen=" + std::to_string(external_changes_.Generation()));
  return true;
}

void OneUiAppBase::StartStateWatcher(const std::string& db_path) {
  const bool started =
      state_watcher_.Start(db_path, [this] { state_sync_.Schedule(); });
  if (started) return;
  // The app stays usable, but shows external changes only on its next refresh.
  TraceErr("state_watch_err", "state.db", "start_failed");
  dlog_print(DLOG_ERROR, kLogTag, "Failed to watch StateStore at %s",
             db_path.c_str());
}

void OneUiAppBase::OnStateFileChanged() {
  if (!external_changes_.Poll()) return;
  TraceOk("ui_state_synced", "state.db",
          "gen=" + std::to_string(external_changes_.Generation()));
  OnExternalStateChanged();
}

void OneUiAppBase::RefreshKeepingFocus() {
  DaliFocusTree views(GetDefaultWindow(), annotated_actors_);
  const FocusPath focus = CaptureFocus(views);
  // RefreshContent() annotates the views it shows again.
  annotated_actors_.clear();
  RefreshContent();
  RestoreFocus(views, focus);
}

void OneUiAppBase::StopBackgroundWork() {
  alive_->store(false);
  // A worker waiting for this thread must be released before it is joined.
  view_registry_.DetachUiThread();
  // Join the TIDL worker before UI objects that its handlers reference die.
  tidl_host_.Stop();
  state_watcher_.Stop();
}

bool OneUiAppBase::AnnotateView(Dali::Actor actor, ViewAnnotation annotation) {
  if (actor && !annotation.id.empty()) {
    annotated_actors_.insert_or_assign(annotation.id, actor);
  }
  AnnotatedViewEntry entry;
  entry.id = std::move(annotation.id);
  entry.type = std::move(annotation.type);
  entry.description = std::move(annotation.description);
  entry.annotation_name = std::move(annotation.name);
  entry.annotation_role = std::move(annotation.role);
  entry.annotation_value = std::move(annotation.value);
  entry.is_enabled = annotation.is_enabled;
  return view_registry_.Register(std::move(entry), MakeViewStateReader(actor));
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
  StopBackgroundWork();
  annotated_actors_.clear();
  state_store_.Close();
  TraceOk("ui_terminated", package_id_, "");
  oneui_dali::SetUiTraceCallback(nullptr);
  tizen_appfw::DaliApplication::OnTerminate();
}

void OneUiAppBase::OnLanguageChanged(const Dali::String& language) {
  strings_.SetLocaleFromTag(language.CStr());
  OnLocaleUpdated();
}

}  // namespace action_common
