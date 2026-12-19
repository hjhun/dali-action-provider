#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/appaccount_model.h"
#include "oneui_dali/components.h"
#include "provider/appaccount_view_provider.h"
#include "provider/appaccount_fg_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.appaccount";
constexpr const char* kLogTag = "DALI_APPACCOUNT_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"Tizen.Action.AppAccount_SwitchProfile", "FG TIDL (UI)"},
    {"Tizen.Action.AppAccount_Get", "BG TIDL (Service)"},
    {"Tizen.Action.AppAccount_GetProfiles", "BG TIDL (Service)"},
    {"Tizen.Action.AppAccount_GetSubscriptionPlans", "BG TIDL (Service)"},
};

class AppaccountUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  AppaccountUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<appaccount_domain::AppaccountModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "AppAccount", "Linked App Accounts");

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
    view_stub_->Listen(std::make_shared<appaccount_domain::AppaccountViewFactory>(ViewRegistry()));

    tidl_stub_ = std::make_unique<rpc_port::implappaccount::stub::TizenActionAppAccount>();
    tidl_stub_->Listen(std::make_shared<appaccount_domain::AppaccountFgFactory>(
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
    scaffold_->SetSubtitle("Linked App Accounts  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.appaccount",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "appaccount.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("appaccount.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"appaccount.header",
                             "",
                             "Header",
                             "AppAccount One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "AppAccount",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"appaccount.status.summary",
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

  std::unique_ptr<appaccount_domain::AppaccountModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
  std::unique_ptr<rpc_port::implappaccount::stub::TizenActionAppAccount> tidl_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  AppaccountUiApp app(argc, argv);
  return app.Run();
}
