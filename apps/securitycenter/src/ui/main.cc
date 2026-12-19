#include <app_control.h>
#include <dali-ui-components/public-api/switch.h>
#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>
#include <glib.h>

#include <atomic>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/securitycenter_model.h"
#include "oneui_dali/components.h"
#include "provider/securitycenter_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.securitycenter";
constexpr const char* kLogTag = "DALI_SECURITYCENTER_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::StackLayout;
using Dali::Ui::StackLayoutParams;
using Dali::Ui::StackOrientation;
using Dali::Ui::UiColor;
using Dali::Ui::WRAP_CONTENT;

UiColor Col(const oneui_dali::RgbaColor& c) {
  return UiColor(c.r, c.g, c.b, c.a);
}

UiColor Hex(unsigned int rgb, float a = 1.0f) {
  return UiColor(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(rgb & 0xFF) / 255.0f, a);
}

class SecuritycenterUiApp final : public action_common::OneUiAppBase,
                                  public Dali::ConnectionTracker {
 public:
  SecuritycenterUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~SecuritycenterUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ =
        std::make_unique<securitycenter_domain::SecuritycenterModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed SecuritycenterModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Knox Security",
        "Device Protection, Privacy Permissions & Trust Reports");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(tab_bar_);

    hero_slot_ = StackLayout::New();
    hero_slot_.SetOrientation(StackOrientation::VERTICAL);
    hero_slot_.SetRequestedWidth(MATCH_PARENT);
    hero_slot_.SetRequestedHeight(WRAP_CONTENT);

    panel_slot_ = StackLayout::New();
    panel_slot_.SetOrientation(StackOrientation::VERTICAL);
    panel_slot_.SetSpacing(10.0f);
    panel_slot_.SetRequestedWidth(MATCH_PARENT);
    panel_slot_.SetRequestedHeight(WRAP_CONTENT);

    scaffold_->Content().Add(hero_slot_);
    scaffold_->Content().Add(panel_slot_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window, nullptr);

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok = InstallTidlBindings(
        [this](action_common::StateStore& /*worker_store*/) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<
                      securitycenter_domain::SecuritycenterViewFactory>(
                  ViewRegistry()));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stubs");
      return false;
    }

    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }

  void OnTerminate() override {
    alive_->store(false);
    action_common::OneUiAppBase::OnTerminate();
  }

  void OnExternalStateChanged() override { ScheduleRefresh(); }
  void OnLocaleUpdated() override { ScheduleRefresh(); }

  void OnControl(app_control_h control) override {
    action_common::OneUiAppBase::OnControl(control);
    if (!control || !model_) return;

    std::string act;
    std::string app_name;
    char* raw = nullptr;
    if (app_control_get_extra_data(control, "action", &raw) ==
            APP_CONTROL_ERROR_NONE &&
        raw != nullptr) {
      act = raw;
      std::free(raw);
    }
    raw = nullptr;
    if (app_control_get_extra_data(control, "AppName", &raw) ==
            APP_CONTROL_ERROR_NONE &&
        raw != nullptr) {
      app_name = raw;
      std::free(raw);
    }
    if (act.empty()) return;

    const auto r = model_->HandleAppControl(act, app_name);
    dlog_print(DLOG_INFO, kLogTag,
               "AppControl %s (AppName=%s) -> ok=%d panel=%s", act.c_str(),
               app_name.c_str(), r.success ? 1 : 0, r.panel.c_str());

    app_control_h reply = nullptr;
    if (app_control_create(&reply) == APP_CONTROL_ERROR_NONE && reply) {
      const std::string json =
          r.success ? (R"({"return":{"Success":true,"Reason":""},"panel":")" +
                       r.panel + R"("})")
                    : (R"({"return":{"Success":false,"Reason":")" + r.reason +
                       R"("}})");
      app_control_add_extra_data(reply, "__K_ACTION_RESULT", json.c_str());
      app_control_reply_to_launch_request(reply, control,
                                          APP_CONTROL_RESULT_SUCCEEDED);
      app_control_destroy(reply);
    }
    ScheduleRefresh();
  }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    SecuritycenterUiApp* self;
  };

  void ScheduleRefresh() {
    if (refresh_pending_.exchange(true)) return;
    auto* ctx = new IdleRefreshCtx{alive_, this};
    g_idle_add(
        [](gpointer data) -> gboolean {
          std::unique_ptr<IdleRefreshCtx> c(static_cast<IdleRefreshCtx*>(data));
          if (c->alive && c->alive->load() && c->self) {
            c->self->refresh_pending_.store(false);
            c->self->RefreshContent();
          }
          return G_SOURCE_REMOVE;
        },
        ctx);
  }

  void ClearChildren(StackLayout layout) {
    while (layout.GetChildCount() > 0) {
      layout.Remove(layout.GetChildAt(0));
    }
  }

  Dali::Ui::TextButton MakePill(const std::string& label, bool active,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? Hex(0x15803D)
                                  : Col(Tokens().colors.surface_variant));
    btn.SetTextColor(active ? Hex(0xFFFFFF) : Col(Tokens().colors.on_surface));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) on_click();
        });
    return btn;
  }

  void BuildInfoCard(
      const std::string& badge_txt, const std::string& title,
      const std::vector<std::pair<std::string, std::string>>& items) {
    oneui_dali::OneUiCard card(Tokens(), title);
    auto b = Dali::Ui::Label::New(badge_txt.c_str());
    b.SetFontSize(11.0f);
    b.SetTextColor(Hex(0x15803D));
    card.AddChild(b);
    for (const auto& [k, v] : items) {
      oneui_dali::OneUiListItem row(
          Tokens(),
          {k, v, "Verified", false, false, false, "securitycenter.info." + k});
      card.AddChild(row.Root());
    }
    panel_slot_.Add(card.Root());
  }

  void RefreshContent() {
    if (!model_ || !tab_bar_ || !hero_slot_ || !panel_slot_) return;
    const std::string panel = model_->ActivePanel();
    const std::string selected = model_->SelectedApp();
    const auto perms = model_->ListPermissions();

    ClearChildren(tab_bar_);
    const std::vector<std::pair<std::string, std::string>> tabs = {
        {"status", "Status"},         {"camera", "Camera"},
        {"microphone", "Microphone"}, {"edp", "EDP"},
        {"whitepaper", "Whitepaper"}, {"bugbounty", "Bug Bounty"},
    };
    for (const auto& [id, label] : tabs) {
      tab_bar_.Add(MakePill(label, panel == id, [this, id]() {
        model_->SetActivePanel(id);
        ScheduleRefresh();
      }));
    }

    ClearChildren(hero_slot_);
    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::HORIZONTAL);
    hero.SetSpacing(18.0f);
    hero.SetPadding(22.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(WRAP_CONTENT);
    hero.SetCornerRadius(24.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(Hex(0x14532D));

    auto hinfo = StackLayout::New();
    hinfo.SetOrientation(StackOrientation::VERTICAL);
    hinfo.SetSpacing(4.0f);
    hinfo.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto hbadge = Dali::Ui::Label::New(
        "KNOX MATRIX  ·  DEVICE SECURITY STATUS: PROTECTED");
    hbadge.SetFontSize(11.0f);
    hbadge.SetTextColor(Hex(0x86EFAC));
    hinfo.Add(hbadge);
    auto htitle = Dali::Ui::Label::New("All Devices Secured");
    htitle.SetFontSize(Tokens().typography.title_sp);
    htitle.SetTextColor(Hex(0xFFFFFF));
    hinfo.Add(htitle);
    auto hsub = Dali::Ui::Label::New(
        "Hardware Root of Trust ON  ·  0 Threats Found  ·  SMACK Enforcing");
    hsub.SetFontSize(Tokens().typography.body_sp);
    hsub.SetTextColor(Hex(0xDCFCE7));
    hinfo.Add(hsub);
    hero.Add(hinfo);

    auto score = Dali::Ui::Label::New("100%");
    score.SetFontSize(34.0f);
    score.SetTextColor(Hex(0x4ADE80));
    hero.Add(score);
    hero_slot_.Add(hero);

    ClearChildren(panel_slot_);
    if (panel == "camera" || panel == "microphone" || panel == "permissions") {
      const bool is_cam = (panel != "microphone");
      oneui_dali::OneUiCard pcard(
          Tokens(), is_cam ? "Camera Permissions" : "Microphone Permissions");
      for (const auto& p : perms) {
        const bool is_sel = (!selected.empty() && p.app_name == selected);
        const bool allowed = is_cam ? p.camera_allowed : p.mic_allowed;
        oneui_dali::OneUiListItem row(
            Tokens(),
            {p.app_name + (is_sel ? "  ★ Selected" : ""),
             is_cam ? "Camera access control" : "Microphone access control",
             allowed ? "Allowed" : "Blocked", true, allowed, false,
             "securitycenter.perm." + p.app_name});
        row.Toggle().SelectionChangedSignal().Connect(
            this, [this, name = p.app_name, is_cam](Dali::Ui::View, bool sel,
                                                    Dali::Ui::InputEvent) {
              action_common::TraceUiSwitch("securitycenter." + std::string(is_cam ? "camera." : "mic.") + name, sel);
              if (is_cam) {
                model_->SetCameraPermission(name, sel);
              } else {
                model_->SetMicPermission(name, sel);
              }
              ScheduleRefresh();
            });
        pcard.AddChild(row.Root());
      }
      panel_slot_.Add(pcard.Root());
    } else if (panel == "edp") {
      BuildInfoCard(
          "ENHANCED DEVICE PROTECTION · KNOX MATRIX",
          "Enhanced Device Protection (EDP)",
          {{"Recovery Key", "End-to-end encrypted cloud backup enabled"},
           {"Trust Chain", "3 Samsung devices mutually authenticated"},
           {"Status", "Active and monitoring firmware integrity"}});
    } else if (panel == "whitepaper") {
      BuildInfoCard(
          "SAMSUNG KNOX SECURITY WHITEPAPER", "Security Architecture Overview",
          {{"Verified Boot", "Cryptographic chain from BootROM to Tizen OS"},
           {"Sandboxing", "Per-package SMACK labels & RPC IPC bridges"},
           {"Data Protection", "Encrypted credential storage & SQLite WAL"}});
    } else if (panel == "bugbounty") {
      BuildInfoCard(
          "SECURITY REWARDS PROGRAM", "Samsung TV Bug Bounty",
          {{"Scope", "Tizen OS, Action Framework, Knox Vault & Web Engine"},
           {"Process",
            "Coordinated responsible disclosure via security portal"},
           {"Response SLA", "Initial triage within 5 business days"}});
    } else {
      BuildInfoCard(
          "DEVICE OVERVIEW", "Protected Ecosystem Status",
          {{"Living Room TV", "Knox Vault Verified · Up to date"},
           {"Camera Privacy", "Hardware kill-switch ready · 2 apps allowed"},
           {"Microphone Privacy", "Indicator LED active · 2 apps allowed"},
           {"Security Actions", std::to_string(model_->ActionCount()) +
                                    " AppControl calls logged"}});
    }

    scaffold_->SetSubtitle("Panel: " + panel +
                           (selected.empty() ? "" : "  |  App: " + selected) +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"securitycenter.status.hero",
                             "",
                             "Card",
                             "Samsung Knox device security status overview",
                             {24, 96, 976, 128},
                             {24, 96, 976, 128},
                             true,
                             true,
                             "All Devices Secured",
                             "status",
                             "100%",
                             ""});
    ViewRegistry().Register({"securitycenter.active.panel",
                             "",
                             "Panel",
                             "Active security center detail panel",
                             {24, 244, 976, 360},
                             {24, 244, 976, 360},
                             false,
                             true,
                             panel,
                             "region",
                             selected,
                             ""});
  }

  std::unique_ptr<securitycenter_domain::SecuritycenterModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout hero_slot_;
  StackLayout panel_slot_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  SecuritycenterUiApp app(argc, argv);
  return app.Run();
}
