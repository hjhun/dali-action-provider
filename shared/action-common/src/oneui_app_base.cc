#include "action_common/oneui_app_base.h"

#ifdef ACTION_COMMON_WITH_DALI
#include <app_common.h>
#include <dali-ui-components/public-api/components-ui-config.h>
#include <dlog.h>
#include <glib.h>

#include <cstdlib>

#include "oneui_dali/style_sheet.h"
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
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

OneUiAppBase::~OneUiAppBase() {
  alive_->store(false);
  state_watcher_.Stop();
}

void OneUiAppBase::ConfigureOneUi() {
  auto config = Dali::Ui::Components::UiConfig::New();
  oneui_dali::ApplyOneUiStyleSheet(config, tokens_.theme);
  config.Apply();
}

bool OneUiAppBase::OnCreate() {
  const std::string db_path = ResolveSharedStateDbPath(package_id_);
  if (!state_store_.Open(db_path)) {
    dlog_print(DLOG_ERROR, kLogTag, "Failed to open StateStore at %s: %s",
               db_path.c_str(), state_store_.LastError().c_str());
    return false;
  }
  last_seen_generation_ = state_store_.Generation();

  const std::string db_copy = db_path;
  auto alive = alive_;
  state_watcher_.Start(db_copy, [this, alive]() {
    if (!alive->load()) {
      return;
    }
    auto* ctx = new IdleNotifyCtx{
        alive,
        [this]() {
          const uint64_t current = state_store_.Generation();
          if (current != last_seen_generation_) {
            last_seen_generation_ = current;
            OnExternalStateChanged();
          }
        },
    };
    g_idle_add(&DispatchIdleNotify, ctx);
  });

  if (!OnUiCreate()) {
    state_watcher_.Stop();
    return false;
  }
  return true;
}

void OneUiAppBase::OnTerminate() {
  alive_->store(false);
  state_watcher_.Stop();
  state_store_.Close();
  tizen_appfw::DaliApplication::OnTerminate();
}

void OneUiAppBase::OnLanguageChanged(const Dali::String& language) {
  strings_.SetLocaleFromTag(language.CStr());
  OnLocaleUpdated();
}
#endif

}  // namespace action_common
