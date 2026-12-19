#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>
#include <glib.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/profile_model.h"
#include "oneui_dali/components.h"
#include "provider/profile_fg_provider.h"
#include "provider/profile_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.profile";
constexpr const char* kLogTag = "DALI_PROFILE_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::GridLayout;
using Dali::Ui::GridLayoutParams;
using Dali::Ui::GridLength;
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

class ProfileUiApp final : public action_common::OneUiAppBase,
                           public Dali::ConnectionTracker {
 public:
  ProfileUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~ProfileUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<profile_domain::ProfileModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed ProfileModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "User Profiles", "Multi-Profile Switcher & Screen Routing");

    nav_bar_ = StackLayout::New();
    nav_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    nav_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(nav_bar_);

    hero_slot_ = StackLayout::New();
    hero_slot_.SetOrientation(StackOrientation::VERTICAL);
    hero_slot_.SetRequestedWidth(MATCH_PARENT);
    hero_slot_.SetRequestedHeight(WRAP_CONTENT);

    grid_slot_ = StackLayout::New();
    grid_slot_.SetOrientation(StackOrientation::VERTICAL);
    grid_slot_.SetSpacing(10.0f);
    grid_slot_.SetRequestedWidth(MATCH_PARENT);
    grid_slot_.SetRequestedHeight(WRAP_CONTENT);

    scaffold_->Content().Add(hero_slot_);
    scaffold_->Content().Add(grid_slot_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          compact_ = (m.breakpoint == oneui_dali::Breakpoint::kCompact);
          ScheduleRefresh();
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<profile_domain::ProfileModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<profile_domain::ProfileViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implprofile::stub::TizenActionProfile>())
              .Listen(std::make_shared<profile_domain::ProfileFgFactory>(
                  model, [this](const std::string& act) {
                    PostToUi([this, act] {
                      action_common::TraceOk("action_out", act,
                                             "source=fg_tidl");
                      scaffold_->SetStatusText("Action: " + act);
                      ScheduleRefresh();
                    });
                  }));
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

  void OnExternalStateChanged() override {
    dlog_print(DLOG_INFO, kLogTag,
               "External StateStore update detected; refreshing Profile UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    ProfileUiApp* self;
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
                                unsigned int accent,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? Hex(accent)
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

  void RefreshContent() {
    if (!model_ || !nav_bar_ || !hero_slot_ || !grid_slot_) return;
    const std::string screen = model_->ActiveScreen();
    const auto cur = model_->GetCurrentProfile();
    const auto profiles = model_->GetProfiles();

    ClearChildren(nav_bar_);
    const std::vector<std::pair<std::string, std::string>> screens = {
        {"list", "Profiles"},
        {"manage", "Manage"},
        {"info", "Info"},
    };
    for (const auto& [id, label] : screens) {
      nav_bar_.Add(MakePill(label, screen == id, 0x2563EB, [this, id]() {
        model_->GoToScreen(id);
        ScheduleRefresh();
      }));
    }

    ClearChildren(hero_slot_);
    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::HORIZONTAL);
    hero.SetSpacing(20.0f);
    hero.SetPadding(24.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(WRAP_CONTENT);
    hero.SetCornerRadius(24.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(Hex(cur ? cur->color_hex : 0x2563EB));

    auto av = StackLayout::New();
    av.SetRequestedWidth(72.0f);
    av.SetRequestedHeight(72.0f);
    av.SetCornerRadius(36.0f);
    av.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    av.SetBackgroundColor(Hex(0xFFFFFF, 0.22f));
    av.SetPadding(24.0f, 18.0f, 18.0f, 18.0f);
    auto initial = Dali::Ui::Label::New(
        cur && !cur->name.empty() ? cur->name.substr(0, 1).c_str() : "U");
    initial.SetFontSize(28.0f);
    initial.SetTextColor(Hex(0xFFFFFF));
    av.Add(initial);
    hero.Add(av);

    auto hinfo = StackLayout::New();
    hinfo.SetOrientation(StackOrientation::VERTICAL);
    hinfo.SetSpacing(4.0f);
    hinfo.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto tag =
        Dali::Ui::Label::New(("ACTIVE PROFILE  ·  SCREEN: " + screen).c_str());
    tag.SetFontSize(11.0f);
    tag.SetTextColor(Hex(0xFFFFFF, 0.85f));
    hinfo.Add(tag);
    auto nm = Dali::Ui::Label::New(cur ? cur->name.c_str() : "No profile");
    nm.SetFontSize(Tokens().typography.display_sp);
    nm.SetTextColor(Hex(0xFFFFFF));
    hinfo.Add(nm);
    auto rl = Dali::Ui::Label::New(cur ? cur->role.c_str() : "");
    rl.SetFontSize(Tokens().typography.body_sp);
    rl.SetTextColor(Hex(0xFFFFFF, 0.90f));
    hinfo.Add(rl);
    hero.Add(hinfo);
    hero_slot_.Add(hero);

    ClearChildren(grid_slot_);
    auto hdr = Dali::Ui::Label::New(
        ("Who's Watching? (" + std::to_string(profiles.size()) + " Profiles)")
            .c_str());
    hdr.SetFontSize(Tokens().typography.headline_sp);
    hdr.SetTextColor(Col(Tokens().colors.on_surface));
    grid_slot_.Add(hdr);

    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(14.0f);
    grid.SetRowSpacing(14.0f);
    const int cols = compact_ ? 2 : 4;
    for (int c = 0; c < cols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((profiles.size() + cols - 1) / cols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(196.0f));
    }

    for (size_t i = 0; i < profiles.size(); ++i) {
      const auto& p = profiles[i];
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(10.0f);
      card.SetPadding(16.0f);
      card.SetBackgroundColor(p.is_current
                                  ? Col(Tokens().colors.primary_container)
                                  : Col(Tokens().colors.surface));
      card.SetCornerRadius(22.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / cols))
                               .SetColumn(static_cast<uint32_t>(i % cols)));

      auto disc = StackLayout::New();
      disc.SetRequestedWidth(52.0f);
      disc.SetRequestedHeight(52.0f);
      disc.SetCornerRadius(26.0f);
      disc.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      disc.SetBackgroundColor(Hex(p.color_hex));
      disc.SetPadding(18.0f, 12.0f, 12.0f, 12.0f);
      auto ch = Dali::Ui::Label::New(p.name.substr(0, 1).c_str());
      ch.SetFontSize(22.0f);
      ch.SetTextColor(Hex(0xFFFFFF));
      disc.Add(ch);
      card.Add(disc);

      auto pn = Dali::Ui::Label::New(p.name.c_str());
      pn.SetFontSize(Tokens().typography.headline_sp);
      pn.SetTextColor(Col(Tokens().colors.on_surface));
      card.Add(pn);

      auto pr = Dali::Ui::Label::New(p.role.c_str());
      pr.SetFontSize(11.0f);
      pr.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      card.Add(pr);

      card.Add(MakePill(p.is_current ? "Active" : "Switch", p.is_current,
                        p.color_hex, [this, name = p.name]() {
                          model_->SwitchProfile(name);
                          ScheduleRefresh();
                        }));
      grid.Add(card);
    }
    grid_slot_.Add(grid);

    scaffold_->SetSubtitle("Current: " + (cur ? cur->name : "None") +
                           "  |  Screen: " + screen +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"profile.hero.card",
                             "",
                             "Card",
                             "Active user profile hero card",
                             {24, 96, 976, 140},
                             {24, 96, 976, 140},
                             true,
                             true,
                             cur ? cur->name : "None",
                             "region",
                             screen,
                             ""});
    ViewRegistry().Register({"profile.cards.grid",
                             "",
                             "Grid",
                             "Family, Kids, and Guest profile cards",
                             {24, 260, 976, 220},
                             {24, 260, 976, 220},
                             false,
                             true,
                             "Profiles",
                             "grid",
                             std::to_string(profiles.size()),
                             ""});
  }

  std::unique_ptr<profile_domain::ProfileModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout nav_bar_;
  StackLayout hero_slot_;
  StackLayout grid_slot_;
  bool compact_ = false;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  ProfileUiApp app(argc, argv);
  return app.Run();
}
