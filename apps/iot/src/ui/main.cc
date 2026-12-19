#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/iot_model.h"
#include "oneui_dali/components.h"
#include "provider/iot_view_provider.h"
#include "provider/iot_fg_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.iot";
constexpr const char* kLogTag = "DALI_IOT_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"Tizen.Action.IoT_ShowCamera", "FG TIDL (UI)"},
    {"Tizen.Action.IoT_ShowMapView", "FG TIDL (UI)"},
    {"Tizen.Action.IoT_ShowDevices", "FG TIDL (UI)"},
    {"Tizen.Action.IoT_ShowFavorites", "FG TIDL (UI)"},
    {"Tizen.Action.IoT_ShowRoutines", "FG TIDL (UI)"},
    {"Tizen.Action.IoT_ControlDevice", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetDeviceCapabilityStatuses", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetDevices", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetLocations", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetRooms", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetScenes", "BG TIDL (Service)"},
    {"Tizen.Action.IoT_GetSupportedCommands", "BG TIDL (Service)"},
};

class IotUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  IotUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<iot_domain::IotModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "IoT", "Smart Home Devices");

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
    view_stub_->Listen(std::make_shared<iot_domain::IotViewFactory>(ViewRegistry()));

    tidl_stub_ = std::make_unique<rpc_port::impliot::stub::TizenActionIoT>();
    tidl_stub_->Listen(std::make_shared<iot_domain::IotFgFactory>(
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
    scaffold_->SetSubtitle("Smart Home Devices  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.iot",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "iot.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("iot.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"iot.header",
                             "",
                             "Header",
                             "IoT One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "IoT",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"iot.status.summary",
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

  std::unique_ptr<iot_domain::IotModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
  std::unique_ptr<rpc_port::impliot::stub::TizenActionIoT> tidl_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  IotUiApp app(argc, argv);
  return app.Run();
}
