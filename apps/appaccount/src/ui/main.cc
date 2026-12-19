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
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/appaccount_model.h"
#include "oneui_dali/components.h"
#include "provider/appaccount_fg_provider.h"
#include "provider/appaccount_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.appaccount";
constexpr const char* kLogTag = "DALI_APPACCOUNT_UI";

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

std::string FormatPrice(double price, const std::string& currency,
                        const std::string& period) {
  char buf[48] = {};
  std::snprintf(buf, sizeof(buf), "%s %.2f / %s",
                currency == "USD" ? "$" : currency.c_str(), price,
                period == "yearly" ? "yr" : "mo");
  return buf;
}

unsigned int AvatarColor(const std::string& name) {
  if (name == "Alex") return 0x2563EB;
  if (name == "Sarah") return 0xDB2777;
  if (name == "Kids") return 0x16A34A;
  return 0x64748B;
}

class AppaccountUiApp final : public action_common::OneUiAppBase,
                              public Dali::ConnectionTracker {
 public:
  AppaccountUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~AppaccountUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<appaccount_domain::AppaccountModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed AppaccountModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Account", "Account Profiles & Subscription Plans");

    header_slot_ = StackLayout::New();
    header_slot_.SetOrientation(StackOrientation::VERTICAL);
    header_slot_.SetRequestedWidth(MATCH_PARENT);
    header_slot_.SetRequestedHeight(WRAP_CONTENT);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    profiles_col_ = StackLayout::New();
    profiles_col_.SetOrientation(StackOrientation::VERTICAL);
    profiles_col_.SetSpacing(10.0f);
    profiles_col_.SetRequestedWidth(MATCH_PARENT);
    profiles_col_.SetRequestedHeight(WRAP_CONTENT);
    profiles_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    plans_col_ = StackLayout::New();
    plans_col_.SetOrientation(StackOrientation::VERTICAL);
    plans_col_.SetSpacing(10.0f);
    plans_col_.SetRequestedWidth(MATCH_PARENT);
    plans_col_.SetRequestedHeight(WRAP_CONTENT);
    plans_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.2f));

    split_row_.Add(profiles_col_);
    split_row_.Add(plans_col_);
    scaffold_->Content().Add(header_slot_);
    scaffold_->Content().Add(split_row_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          const bool compact =
              (m.breakpoint == oneui_dali::Breakpoint::kCompact);
          split_row_.SetOrientation(compact ? StackOrientation::VERTICAL
                                            : StackOrientation::HORIZONTAL);
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model = set->Keep(
          std::make_unique<appaccount_domain::AppaccountModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<appaccount_domain::AppaccountViewFactory>(
              ViewRegistry()));
      set->Keep(std::make_unique<
                    rpc_port::implappaccount::stub::TizenActionAppAccount>())
          .Listen(std::make_shared<appaccount_domain::AppaccountFgFactory>(
              model, [this](const std::string& act) {
                PostToUi([this, act] {
                  action_common::TraceOk("action_out", act, "source=fg_tidl");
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

  void OnExternalStateChanged() override { ScheduleRefresh(); }
  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    AppaccountUiApp* self;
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
    btn.SetFontSize(Tokens().typography.caption_sp);
    btn.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(Col(active ? Tokens().colors.primary
                                      : Tokens().colors.surface_variant));
    btn.SetTextColor(
        Col(active ? Tokens().colors.on_primary : Tokens().colors.on_surface));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) on_click();
        });
    return btn;
  }

  void RefreshContent() {
    if (!model_ || !header_slot_ || !profiles_col_ || !plans_col_) return;
    const auto acct = model_->GetAccount();
    const auto profiles = model_->GetProfiles();
    const auto plans = model_->GetSubscriptionPlans();

    ClearChildren(header_slot_);
    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::HORIZONTAL);
    hero.SetSpacing(18.0f);
    hero.SetPadding(22.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(WRAP_CONTENT);
    hero.SetCornerRadius(24.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(Hex(0x1E3A8A));

    auto avatar = StackLayout::New();
    avatar.SetRequestedWidth(64.0f);
    avatar.SetRequestedHeight(64.0f);
    avatar.SetCornerRadius(32.0f);
    avatar.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    avatar.SetBackgroundColor(Hex(acct.current_profile
                                      ? AvatarColor(acct.current_profile->name)
                                      : 0x3B82F6));
    auto init_lbl = Dali::Ui::Label::New(
        acct.current_profile && !acct.current_profile->name.empty()
            ? acct.current_profile->name.substr(0, 1).c_str()
            : "S");
    init_lbl.SetFontSize(26.0f);
    init_lbl.SetTextColor(Hex(0xFFFFFF));
    avatar.SetPadding(20.0f, 16.0f, 16.0f, 16.0f);
    avatar.Add(init_lbl);
    hero.Add(avatar);

    auto hinfo = StackLayout::New();
    hinfo.SetOrientation(StackOrientation::VERTICAL);
    hinfo.SetSpacing(4.0f);
    hinfo.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto st = Dali::Ui::Label::New(
        acct.signed_in ? "SIGNED IN  ·  SAMSUNG ACCOUNT" : "SIGNED OUT");
    st.SetFontSize(11.0f);
    st.SetTextColor(Hex(0x93C5FD));
    hinfo.Add(st);
    auto htitle = Dali::Ui::Label::New(
        acct.current_profile
            ? ("Active Profile: " + acct.current_profile->name).c_str()
            : "No Profile");
    htitle.SetFontSize(Tokens().typography.title_sp);
    htitle.SetTextColor(Hex(0xFFFFFF));
    hinfo.Add(htitle);
    if (acct.subscription) {
      auto sub = Dali::Ui::Label::New(
          (acct.subscription->plan_name + "  ·  " +
           FormatPrice(acct.subscription->price, acct.subscription->currency,
                       acct.subscription->billing_period) +
           "  ·  Renews " + acct.subscription->expires_on)
              .c_str());
      sub.SetFontSize(Tokens().typography.body_sp);
      sub.SetTextColor(Hex(0xE0E7FF));
      hinfo.Add(sub);
    }
    hero.Add(hinfo);
    header_slot_.Add(hero);

    // Profiles 2x2 Grid
    ClearChildren(profiles_col_);
    auto phdr = Dali::Ui::Label::New("Account Profiles");
    phdr.SetFontSize(Tokens().typography.headline_sp);
    phdr.SetTextColor(Col(Tokens().colors.on_surface));
    profiles_col_.Add(phdr);

    auto pgrid = GridLayout::New();
    pgrid.SetRequestedWidth(MATCH_PARENT);
    pgrid.SetRequestedHeight(WRAP_CONTENT);
    pgrid.SetColumnSpacing(10.0f);
    pgrid.SetRowSpacing(10.0f);
    pgrid.AddColumnDefinition(GridLength::Star(1.0f));
    pgrid.AddColumnDefinition(GridLength::Star(1.0f));
    const int prows = std::max(1, static_cast<int>((profiles.size() + 1) / 2));
    for (int r = 0; r < prows; ++r) {
      pgrid.AddRowDefinition(GridLength::Absolute(146.0f));
    }

    for (size_t i = 0; i < profiles.size(); ++i) {
      const auto& p = profiles[i];
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(6.0f);
      card.SetPadding(14.0f);
      card.SetBackgroundColor(p.is_current
                                  ? Col(Tokens().colors.primary_container)
                                  : Col(Tokens().colors.surface));
      card.SetCornerRadius(20.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / 2))
                               .SetColumn(static_cast<uint32_t>(i % 2)));

      auto badge =
          Dali::Ui::Label::New(p.is_current ? "CURRENT PROFILE" : "PROFILE");
      badge.SetFontSize(10.0f);
      badge.SetTextColor(Hex(AvatarColor(p.name)));
      card.Add(badge);

      auto nm = Dali::Ui::Label::New(p.name.c_str());
      nm.SetFontSize(Tokens().typography.headline_sp);
      nm.SetTextColor(Col(Tokens().colors.on_surface));
      card.Add(nm);

      auto rt = Dali::Ui::Label::New(
          ("Rating: " + p.rating_system + " · Max " + p.max_rating).c_str());
      rt.SetFontSize(11.0f);
      rt.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      card.Add(rt);

      card.Add(MakePill(p.is_current ? "Active" : "Switch", p.is_current,
                        [this, name = p.name]() {
                          model_->SwitchProfile(name);
                          ScheduleRefresh();
                        }));
      pgrid.Add(card);
    }
    profiles_col_.Add(pgrid);

    // Subscription Plans
    ClearChildren(plans_col_);
    auto shdr = Dali::Ui::Label::New("Subscription Plans");
    shdr.SetFontSize(Tokens().typography.headline_sp);
    shdr.SetTextColor(Col(Tokens().colors.on_surface));
    plans_col_.Add(shdr);

    const std::string active_plan =
        acct.subscription ? acct.subscription->plan_id : "";
    for (const auto& pl : plans) {
      const bool is_cur = (pl.id == active_plan);
      auto pcard = StackLayout::New();
      pcard.SetOrientation(StackOrientation::HORIZONTAL);
      pcard.SetSpacing(10.0f);
      pcard.SetPadding(14.0f);
      pcard.SetRequestedWidth(MATCH_PARENT);
      pcard.SetRequestedHeight(WRAP_CONTENT);
      pcard.SetCornerRadius(18.0f);
      pcard.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      pcard.SetBackgroundColor(is_cur ? Col(Tokens().colors.primary_container)
                                      : Col(Tokens().colors.surface));

      auto pinfo = StackLayout::New();
      pinfo.SetOrientation(StackOrientation::VERTICAL);
      pinfo.SetSpacing(3.0f);
      pinfo.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

      auto ptitle = Dali::Ui::Label::New(
          (pl.name + (pl.has_ads ? " · Ads" : " · Ad-free")).c_str());
      ptitle.SetFontSize(Tokens().typography.body_sp + 1.0f);
      ptitle.SetTextColor(Col(Tokens().colors.on_surface));
      pinfo.Add(ptitle);

      std::string meta = FormatPrice(pl.price, pl.currency, pl.billing_period) +
                         "  ·  " + pl.trial_period + " trial";
      if (pl.promotion) {
        meta += "  ·  Promo: " + FormatPrice(pl.promotion->price, pl.currency,
                                             pl.billing_period);
      }
      auto pmeta = Dali::Ui::Label::New(meta.c_str());
      pmeta.SetFontSize(11.0f);
      pmeta.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      pinfo.Add(pmeta);
      pcard.Add(pinfo);

      pcard.Add(
          MakePill(is_cur ? "Current" : "Select", is_cur, [this, id = pl.id]() {
            model_->SelectPlan(id);
            ScheduleRefresh();
          }));
      plans_col_.Add(pcard);
    }

    scaffold_->SetSubtitle(
        "Profile: " +
        (acct.current_profile ? acct.current_profile->name : "None") +
        "  |  Plan: " +
        (acct.subscription ? acct.subscription->plan_name : "None") +
        "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register(
        {"appaccount.header",
         "",
         "Card",
         "Samsung Account profile and subscription header",
         {24, 96, 976, 120},
         {24, 96, 976, 120},
         true,
         true,
         acct.current_profile ? acct.current_profile->name : "Account",
         "banner",
         acct.subscription ? acct.subscription->plan_name : "",
         ""});
    ViewRegistry().Register({"appaccount.profiles.grid",
                             "",
                             "Grid",
                             "AppAccount profiles switcher cards",
                             {24, 232, 430, 320},
                             {24, 232, 430, 320},
                             false,
                             true,
                             "Profiles",
                             "grid",
                             std::to_string(profiles.size()),
                             ""});
    ViewRegistry().Register({"appaccount.plans.list",
                             "",
                             "List",
                             "Subscription plans list",
                             {470, 232, 530, 360},
                             {470, 232, 530, 360},
                             false,
                             true,
                             "Plans",
                             "list",
                             std::to_string(plans.size()),
                             ""});
  }

  std::unique_ptr<appaccount_domain::AppaccountModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout header_slot_;
  StackLayout split_row_;
  StackLayout profiles_col_;
  StackLayout plans_col_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  AppaccountUiApp app(argc, argv);
  return app.Run();
}
