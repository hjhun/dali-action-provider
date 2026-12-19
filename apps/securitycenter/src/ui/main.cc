#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/securitycenter_model.h"
#include "oneui_dali/components.h"
#include "provider/securitycenter_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.securitycenter";
constexpr const char* kLogTag = "DALI_SECURITYCENTER_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"SecurityCenter.Action.Security_ChangeCameraPermission", "appControl"},
    {"SecurityCenter.Action.Security_ChangeMicrophonePermission", "appControl"},
    {"SecurityCenter.Action.Security_ShowBugBounty", "appControl"},
    {"SecurityCenter.Action.Security_ShowEDP", "appControl"},
    {"SecurityCenter.Action.Security_ShowSecurityStatusOfDevices", "appControl"},
    {"SecurityCenter.Action.Security_ShowWhitepaper", "appControl"},
};

class SecuritycenterUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  SecuritycenterUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<securitycenter_domain::SecuritycenterModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "SecurityCenter", "Privacy & Security Status");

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
    view_stub_->Listen(std::make_shared<securitycenter_domain::SecuritycenterViewFactory>(ViewRegistry()));



    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }

  void OnExternalStateChanged() override { RefreshContent(); }
  void OnLocaleUpdated() override { RefreshContent(); }

  void OnControl(app_control_h control) override {
    action_common::OneUiAppBase::OnControl(control);
    if (!control || !model_) {
      return;
    }
    char* action_name = nullptr;
    if (app_control_get_extra_data(control, "action", &action_name) ==
            APP_CONTROL_ERROR_NONE &&
        action_name != nullptr) {
      const std::string act(action_name);
      std::free(action_name);
      model_->RecordAction(act, "AppControl handled");
      app_control_h reply = nullptr;
      if (app_control_create(&reply) == APP_CONTROL_ERROR_NONE && reply) {
        const std::string json =
            R"({"return":{"Success":true,"Reason":""},"status":"OK"})";
        app_control_add_extra_data(reply, "__K_ACTION_RESULT", json.c_str());
        app_control_reply_to_launch_request(reply, control,
                                            APP_CONTROL_RESULT_SUCCEEDED);
        app_control_destroy(reply);
      }
      RefreshContent();
    }
  }


 private:
  void RefreshContent() {
    if (!model_ || !status_card_ || !actions_card_) {
      return;
    }
    scaffold_->SetSubtitle("Privacy & Security Status  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.securitycenter",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "securitycenter.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("securitycenter.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"securitycenter.header",
                             "",
                             "Header",
                             "SecurityCenter One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "SecurityCenter",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"securitycenter.status.summary",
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

  std::unique_ptr<securitycenter_domain::SecuritycenterModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;

};

}  // namespace

int main(int argc, char** argv) {
  SecuritycenterUiApp app(argc, argv);
  return app.Run();
}
