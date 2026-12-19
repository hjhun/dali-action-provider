#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/broadcast_model.h"
#include "oneui_dali/components.h"
#include "provider/broadcast_view_provider.h"
#include "provider/broadcast_fg_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.broadcast";
constexpr const char* kLogTag = "DALI_BROADCAST_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"Tizen.Action.Broadcast_ControlPvr", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_GetCurrentChannel", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_GetCurrentProgram", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_LowerChannel", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_PlayPvrRecording", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_RaiseChannel", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_SetSource", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_StartPvrRecording", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_StartPvrTimeshift", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_StopPvrRecording", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_StopPvrTimeshift", "FG TIDL (UI)"},
    {"Tizen.Action.Broadcast_TuneChannel", "FG TIDL (UI)"},
};

class BroadcastUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  BroadcastUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<broadcast_domain::BroadcastModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Broadcast", "Live TV, Channels & PVR");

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
    view_stub_->Listen(std::make_shared<broadcast_domain::BroadcastViewFactory>(ViewRegistry()));

    tidl_stub_ = std::make_unique<rpc_port::implbroadcast::stub::TizenActionBroadcast>();
    tidl_stub_->Listen(std::make_shared<broadcast_domain::BroadcastFgFactory>(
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
    scaffold_->SetSubtitle("Live TV, Channels & PVR  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.broadcast",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "broadcast.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("broadcast.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"broadcast.header",
                             "",
                             "Header",
                             "Broadcast One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "Broadcast",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"broadcast.status.summary",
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

  std::unique_ptr<broadcast_domain::BroadcastModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
  std::unique_ptr<rpc_port::implbroadcast::stub::TizenActionBroadcast> tidl_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  BroadcastUiApp app(argc, argv);
  return app.Run();
}
