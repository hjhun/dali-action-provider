#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/system_model.h"
#include "oneui_dali/components.h"
#include "provider/system_view_provider.h"
#include "provider/system_fg_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.system";
constexpr const char* kLogTag = "DALI_SYSTEM_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"Tizen.Action.System_LowerVolume", "FG TIDL (UI)"},
    {"Tizen.Action.System_MuteVolume", "FG TIDL (UI)"},
    {"Tizen.Action.System_RaiseVolume", "FG TIDL (UI)"},
    {"Tizen.Action.System_SetVolume", "FG TIDL (UI)"},
    {"Tizen.Action.System_UnmuteVolume", "FG TIDL (UI)"},
    {"Tizen.Action.System_GetVolume", "BG TIDL (Service)"},
    {"Tizen.Action.Plugin.System_GetBtSpeakerVolume", "plugin"},
    {"Tizen.Action.Plugin.System_GetWifiSpeakerVolume", "plugin"},
    {"Tizen.Action.Plugin.System_LowerBtSpeakerVolume", "plugin"},
    {"Tizen.Action.Plugin.System_LowerWifiSpeakerVolume", "plugin"},
    {"Tizen.Action.Plugin.System_MuteBtSpeakerVolume", "plugin"},
    {"Tizen.Action.Plugin.System_MuteWifiSpeakerVolume", "plugin"},
};

class SystemUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  SystemUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<system_domain::SystemModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "System", "Volume & Speaker Control");

    status_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Provider Status");
    actions_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Registered Actions");
    scaffold_->Content().Add(status_card_->Root());
    scaffold_->Content().Add(actions_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window, nullptr);

    RefreshContent();

    view_stub_ = std::make_unique<rpc_port::implview::stub::TizenActionView>();
    view_stub_->Listen(std::make_shared<system_domain::SystemViewFactory>(ViewRegistry()));

    tidl_stub_ = std::make_unique<rpc_port::implsystem::stub::TizenActionSystem>();
    tidl_stub_->Listen(std::make_shared<system_domain::SystemFgFactory>(
        *model_, [this](const std::string& act) {
          scaffold_->SetStatusText("Action: " + act);
          RefreshContent();
        }));

    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }

  void OnExternalStateChanged() override { RefreshContent(); }
  void OnLocaleUpdated() override { RefreshContent(); }



 private:
  void RefreshContent() {
    if (!model_ || !status_card_ || !actions_card_) {
      return;
    }
    scaffold_->SetSubtitle("Volume & Speaker Control  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.system",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "system.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("system.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"system.header",
                             "",
                             "Header",
                             "System One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "System",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"system.status.summary",
                             "",
                             "ListItem",
                             "Synced package status summary",
                             {24, 100, 976, 64},
                             {24, 100, 976, 64},
                             true,
                             true,
                             "Package Status",
                             "listitem",
                             model_->LastAction(),
                             ""});
  }

  std::unique_ptr<system_domain::SystemModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
  std::unique_ptr<rpc_port::implsystem::stub::TizenActionSystem> tidl_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  SystemUiApp app(argc, argv);
  return app.Run();
}
