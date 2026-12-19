#include <app_control.h>
#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>
#include <glib.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "ImplSettings.h"
#include "ImplView.h"
#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "oneui_dali/components.h"
#include "settings_store.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.settings";
constexpr const char* kLogTag = "DALI_SETTINGS_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::LayoutAlignment;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::StackLayout;
using Dali::Ui::StackLayoutParams;
using Dali::Ui::StackOrientation;
using Dali::Ui::UiColor;
using Dali::Ui::WRAP_CONTENT;

using ViewStub = rpc_port::implview::stub::TizenActionView;
using SettingsStub = rpc_port::implsettings::stub::TizenActionSettings;

UiColor Col(const oneui_dali::RgbaColor& c) {
  return UiColor(c.r, c.g, c.b, c.a);
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

bool ContainsCaseInsensitive(const std::string& hay,
                             const std::string& needle) {
  if (needle.empty()) {
    return true;
  }
  return ToLower(hay).find(ToLower(needle)) != std::string::npos;
}

rpc_port::implview::TizenEntityView ToEntityView(
    const action_common::AnnotatedViewEntry& e) {
  rpc_port::implview::TizenEntityView v;
  v.SetId(e.id);
  if (!e.extra.empty()) {
    v.SetExtra(e.extra);
  }
  v.SetType(e.type);
  v.SetDescription(e.description);
  v.SetScreenBounds(rpc_port::implview::ScreenBounds(
      e.screen_bounds.x, e.screen_bounds.y, e.screen_bounds.width,
      e.screen_bounds.height));
  v.SetWindowBounds(rpc_port::implview::WindowBounds(
      e.window_bounds.x, e.window_bounds.y, e.window_bounds.width,
      e.window_bounds.height));
  v.SetIsFocused(e.is_focused);
  v.SetIsEnabled(e.is_enabled);
  v.SetAnnotation(rpc_port::implview::Annotation(
      e.annotation_name, e.annotation_role, e.annotation_value));
  return v;
}

class SettingsViewService final : public ViewStub::ServiceBase {
 public:
  SettingsViewService(std::string sender, std::string instance,
                      action_common::AnnotatedViewRegistry& registry)
      : ViewStub::ServiceBase(std::move(sender), std::move(instance)),
        registry_(registry) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implview::TizenEntityStatus FindById(
      std::string id, rpc_port::implview::TizenEntityView& view) override {
    const auto res = registry_.FindById(id);
    if (!res.success || !res.view.has_value()) {
      return {false, res.reason};
    }
    view = ToEntityView(*res.view);
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetAnnotatedViews(
      std::vector<rpc_port::implview::TizenEntityView>& views) override {
    views.clear();
    for (const auto& e : registry_.GetAnnotatedViews()) {
      views.push_back(ToEntityView(e));
    }
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetFocusedView(
      rpc_port::implview::TizenEntityView& view) override {
    const auto res = registry_.GetFocusedView();
    if (!res.success || !res.view.has_value()) {
      return {false, res.reason};
    }
    view = ToEntityView(*res.view);
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetScreenSummary(
      std::optional<rpc_port::implview::TizenEntityScreenSummary>& screen)
      override {
    screen.reset();
    return {false, "GetScreenSummary is not enabled"};
  }

 private:
  action_common::AnnotatedViewRegistry& registry_;
};

class SettingsViewFactory final : public ViewStub::ServiceBase::Factory {
 public:
  explicit SettingsViewFactory(action_common::AnnotatedViewRegistry& registry)
      : registry_(registry) {}

  std::unique_ptr<ViewStub::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<SettingsViewService>(
        std::move(sender), std::move(instance), registry_);
  }

 private:
  action_common::AnnotatedViewRegistry& registry_;
};

// FG-only TIDL handler inside <ui-application>. BG actions are routed to
// <service-application> (org.tizen.dali.settings.service) via manifest
// metadata.
class SettingsFgActionService final : public SettingsStub::ServiceBase {
 public:
  SettingsFgActionService(std::string sender, std::string instance,
                          settings_domain::SettingsDomainStore& domain,
                          std::function<void(const std::string&)> navigate_cb)
      : SettingsStub::ServiceBase(std::move(sender), std::move(instance)),
        domain_(domain),
        navigate_cb_(std::move(navigate_cb)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implsettings::TizenEntityStatus GetPairedBluetoothDevices(
      std::vector<
          std::unique_ptr<rpc_port::implsettings::TizenEntityBluetoothDevice>>&
      /*result*/) override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }
  rpc_port::implsettings::TizenEntityStatus ScanBluetoothDevices(
      std::unique_ptr<SettingsStub::ScanBluetoothDevicesEvent> /*event*/)
      override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }
  rpc_port::implsettings::TizenEntityStatus ConnectBluetoothDevice(
      std::unique_ptr<
          rpc_port::implsettings::TizenEntityBluetoothDevice> /*device*/,
      std::optional<std::string> /*mode*/,
      std::unique_ptr<SettingsStub::ConnectBluetoothDeviceEvent> /*event*/)
      override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }
  rpc_port::implsettings::TizenEntityStatus ConnectLastBluetoothSpeakers(
      std::unique_ptr<
          SettingsStub::ConnectLastBluetoothSpeakersEvent> /*event*/) override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }
  rpc_port::implsettings::TizenEntityStatus DisconnectBluetoothDevice(
      std::optional<std::unique_ptr<
          rpc_port::implsettings::TizenEntityBluetoothDevice>> /*device*/,
      std::unique_ptr<SettingsStub::DisconnectBluetoothDeviceEvent> /*event*/)
      override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }
  rpc_port::implsettings::TizenEntityStatus UnpairBluetoothDevice(
      std::unique_ptr<
          rpc_port::implsettings::TizenEntityBluetoothDevice> /*device*/,
      std::unique_ptr<SettingsStub::UnpairBluetoothDeviceEvent> /*event*/)
      override {
    return {false,
            "Background action handled by org.tizen.dali.settings.service"};
  }

  rpc_port::implsettings::TizenEntityStatus OpenBluetoothSpeakerList()
      override {
    domain_.SetActivePage("bluetooth_speakers");
    if (navigate_cb_) {
      navigate_cb_("bluetooth");
    }
    return {true, ""};
  }

  rpc_port::implsettings::TizenEntityStatus OpenBluetoothDeviceList() override {
    domain_.SetActivePage("bluetooth_devices");
    if (navigate_cb_) {
      navigate_cb_("bluetooth");
    }
    return {true, ""};
  }

 private:
  settings_domain::SettingsDomainStore& domain_;
  std::function<void(const std::string&)> navigate_cb_;
};

class SettingsFgFactory final : public SettingsStub::ServiceBase::Factory {
 public:
  SettingsFgFactory(settings_domain::SettingsDomainStore& domain,
                    std::function<void(const std::string&)> navigate_cb)
      : domain_(domain), navigate_cb_(std::move(navigate_cb)) {}

  std::unique_ptr<SettingsStub::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<SettingsFgActionService>(
        std::move(sender), std::move(instance), domain_, navigate_cb_);
  }

 private:
  settings_domain::SettingsDomainStore& domain_;
  std::function<void(const std::string&)> navigate_cb_;
};

class SettingsUiApp final : public action_common::OneUiAppBase,
                            public Dali::ConnectionTracker {
 public:
  SettingsUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~SettingsUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    domain_ = std::make_unique<settings_domain::SettingsDomainStore>(Store());
    if (!domain_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed SettingsDomainStore");
      return false;
    }
    if (const auto lang = domain_->GetItem("general.language");
        lang.has_value()) {
      Strings().SetLocaleFromTag(lang->value);
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), L("settings.title", "Settings", "설정"),
        L("settings.subtitle", "One UI Device & Sound Control",
          "One UI 기기 및 사운드 제어"));

    // Populate Left Navigation Rail before BindWindowResize so ApplyMetrics
    // reveals the side navigation panel in Expanded/Medium layouts.
    BuildNavRail();

    auto search = std::make_unique<oneui_dali::OneUiSearchBar>(
        Tokens(), std::string(Strings().SearchPlaceholder()));
    search->Field().TextChangedSignal().Connect(this, [this](Dali::Ui::View) {
      if (search_bar_) {
        search_query_ = search_bar_->Text();
        ScheduleRefresh();
      }
    });
    scaffold_->Content().Add(search->Root());
    search_bar_ = std::move(search);

    auto scan_btn =
        Dali::Ui::TextButton::New(std::string(Strings().Scan()).c_str());
    scan_btn.SetProperty(Dali::Actor::Property::NAME, "settings.scan");
    scan_btn.ClickedSignal().Connect(
        this, [this](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick("settings.scan");
          domain_->ScanDevices();
          scaffold_->SetStatusText(L("settings.scan_done",
                                     "Bluetooth scan complete",
                                     "블루투스 검색 완료"));
          ScheduleRefresh();
        });
    scaffold_->AddActionControl(scan_btn);
    scan_btn_ = scan_btn;

    sound_card_ = std::make_unique<oneui_dali::OneUiCard>(
        Tokens(), L("cat.sound", "Sound Output", "사운드 출력"));
    bt_card_ = std::make_unique<oneui_dali::OneUiCard>(
        Tokens(), L("cat.bt", "Bluetooth Devices", "블루투스 기기"));
    display_card_ = std::make_unique<oneui_dali::OneUiCard>(
        Tokens(),
        L("cat.display", "Display & Accessibility", "디스플레이 및 접근성"));
    general_card_ = std::make_unique<oneui_dali::OneUiCard>(
        Tokens(), L("cat.general", "General", "일반"));

    scaffold_->Content().Add(bt_card_->Root());
    scaffold_->Content().Add(sound_card_->Root());
    scaffold_->Content().Add(display_card_->Root());
    scaffold_->Content().Add(general_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          const std::string mode =
              m.breakpoint == oneui_dali::Breakpoint::kCompact
                  ? "Compact"
                  : (m.breakpoint == oneui_dali::Breakpoint::kMedium
                         ? "Medium"
                         : "Expanded");
          dlog_print(DLOG_INFO, kLogTag,
                     "Layout breakpoint=%s %dx%d dp=%.0fx%.0f", mode.c_str(),
                     m.width_px, m.height_px, m.width_dp, m.height_dp);
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& domain =
              set->Keep(std::make_unique<settings_domain::SettingsDomainStore>(
                  worker_store));
          set->Keep(std::make_unique<ViewStub>())
              .Listen(std::make_shared<SettingsViewFactory>(ViewRegistry()));
          set->Keep(std::make_unique<SettingsStub>())
              .Listen(std::make_shared<SettingsFgFactory>(
                  domain, [this](const std::string& category) {
                    PostToUi([this, category] {
                      active_category_ = category;
                      scaffold_->SetStatusText("Opened: " +
                                               domain_->ActivePage());
                      ScheduleRefresh();
                    });
                  }));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stubs");
      return false;
    }

    dlog_print(DLOG_INFO, kLogTag, "org.tizen.dali.settings UI ready");
    return true;
  }

  void OnTerminate() override {
    alive_->store(false);
    action_common::OneUiAppBase::OnTerminate();
  }

  void OnExternalStateChanged() override {
    if (domain_ && scaffold_) {
      dlog_print(DLOG_INFO, kLogTag,
                 "External StateStore update detected; refreshing UI");
      const std::string page = domain_->ActivePage();
      if (page == "all" || page == "home") {
        active_category_ = "all";
      } else if (page.find("bluetooth") != std::string::npos) {
        active_category_ = "bluetooth";
      } else if (page == "sound") {
        active_category_ = "sound";
      } else if (page == "display") {
        active_category_ = "display";
      } else if (page == "general") {
        active_category_ = "general";
      }
      if (const auto lang = domain_->GetItem("general.language");
          lang.has_value()) {
        Strings().SetLocaleFromTag(lang->value);
      }
      ScheduleRefresh();
    }
  }

  void OnControl(app_control_h control) override {
    action_common::OneUiAppBase::OnControl(control);
    if (!control || !domain_) {
      return;
    }
    char* action_name = nullptr;
    if (app_control_get_extra_data(control, "action", &action_name) ==
            APP_CONTROL_ERROR_NONE &&
        action_name != nullptr) {
      dlog_print(DLOG_INFO, kLogTag, "AppControl action=%s", action_name);
      std::free(action_name);
    }
    char* pct_str = nullptr;
    if (app_control_get_extra_data(control, "percentage", &pct_str) ==
            APP_CONTROL_ERROR_NONE &&
        pct_str != nullptr) {
      const int pct = std::atoi(pct_str);
      const auto r = domain_->SetMagnificationZoom(pct);
      dlog_print(DLOG_INFO, kLogTag,
                 "AppControl SetMagnificationZoom(%d) -> ok=%d (%s)", pct,
                 r.success ? 1 : 0, r.reason.c_str());

      app_control_h reply = nullptr;
      if (app_control_create(&reply) == APP_CONTROL_ERROR_NONE && reply) {
        const std::string zoom_str =
            std::to_string(domain_->GetMagnificationZoom());
        const std::string result_json =
            std::string("{\"return\":{\"Success\":") +
            (r.success ? "true" : "false") + ",\"Reason\":\"" + r.reason +
            "\"},\"CurrentZoomLevel\":\"" + zoom_str + "\"}";
        app_control_add_extra_data(reply, "__K_ACTION_RESULT",
                                   result_json.c_str());
        app_control_reply_to_launch_request(reply, control,
                                            APP_CONTROL_RESULT_SUCCEEDED);
        app_control_destroy(reply);
      }

      if (scaffold_) {
        scaffold_->SetStatusText(r.success
                                     ? ("Zoom: " + std::to_string(pct) + "%")
                                     : ("Zoom error: " + r.reason));
      }
      std::free(pct_str);
      ScheduleRefresh();
    }
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    SettingsUiApp* self;
  };

  std::string L(const char* key, const char* en, const char* ko) const {
    return std::string(Strings().Lookup(key, en, ko));
  }

  void ScheduleRefresh() {
    if (refresh_pending_.exchange(true)) {
      return;
    }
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

  void BuildNavRail() {
    auto nav = scaffold_->NavContainer();
    while (nav.GetChildCount() > 0) {
      nav.Remove(nav.GetChildAt(0));
    }

    auto header = Dali::Ui::Label::New(
        L("settings.categories", "Categories", "카테고리").c_str());
    header.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    header.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    header.SetMargin(Tokens().spacing.sm_dp, 0.0f, Tokens().spacing.sm_dp,
                     Tokens().spacing.xs_dp);
    nav.Add(header);

    struct CatEntry {
      std::string id;
      std::string label;
    };
    const std::vector<CatEntry> cats = {
        {"all", L("cat.all", "All Settings", "전체 설정")},
        {"bluetooth", L("cat.bt", "Bluetooth", "블루투스")},
        {"sound", L("cat.sound", "Sound Output", "사운드 출력")},
        {"display", L("cat.display", "Display & A11y", "디스플레이·접근성")},
        {"general", L("cat.general", "General", "일반")},
    };

    for (const auto& cat : cats) {
      const bool active = (active_category_ == cat.id);
      auto btn = Dali::Ui::TextButton::New(cat.label.c_str());
      btn.SetRequestedWidth(MATCH_PARENT);
      btn.SetRequestedHeight(46.0f);
      btn.SetFontSize(Tokens().typography.body_sp);
      btn.SetPadding(14.0f, 14.0f, 8.0f, 8.0f);
      btn.SetHorizontalAlignment(LayoutAlignment::START);
      btn.SetVerticalAlignment(LayoutAlignment::CENTER);
      btn.SetCornerRadius(Tokens().radii.button_dp);
      btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      btn.SetTextColor(
          Col(active ? Tokens().colors.primary : Tokens().colors.on_surface));
      btn.SetBackgroundColor(Col(active ? Tokens().colors.primary_container
                                        : Tokens().colors.surface));
      btn.SetProperty(Dali::Actor::Property::NAME,
                      ("settings.nav." + cat.id).c_str());
      const std::string cat_id = cat.id;
      btn.ClickedSignal().Connect(
          this, [this, cat_id](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiNav("settings.nav." + cat_id);
            active_category_ = cat_id;
            domain_->SetActivePage(cat_id == "all" ? "home" : cat_id);
            ScheduleRefresh();
          });
      nav.Add(btn);
    }
  }

  Dali::Ui::View MakePillButton(const std::string& label, bool active,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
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
          if (on_click) {
            on_click();
          }
        });
    return btn;
  }

  void AddActionRow(oneui_dali::OneUiCard& card, const std::string& title,
                    const std::string& subtitle,
                    const std::vector<Dali::Ui::View>& controls,
                    const std::string& acc_id) {
    auto row = StackLayout::New();
    row.SetOrientation(StackOrientation::HORIZONTAL);
    row.SetSpacing(Tokens().spacing.sm_dp);
    row.SetPadding(Tokens().spacing.sm_dp);
    row.SetRequestedWidth(MATCH_PARENT);
    row.SetRequestedHeight(WRAP_CONTENT);
    row.SetMinimumHeight(Tokens().spacing.list_item_min_height_dp);
    if (!acc_id.empty()) {
      row.SetProperty(Dali::Actor::Property::NAME, acc_id.c_str());
    }

    auto text_col = StackLayout::New();
    text_col.SetOrientation(StackOrientation::VERTICAL);
    text_col.SetSpacing(2.0f);
    text_col.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto t = Dali::Ui::Label::New(title.c_str());
    t.SetFontSize(Tokens().typography.body_sp + 1.0f);
    t.SetTextColor(Col(Tokens().colors.on_surface));
    text_col.Add(t);
    auto s = Dali::Ui::Label::New(subtitle.c_str());
    s.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    s.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    text_col.Add(s);
    row.Add(text_col);

    auto ctrl_row = StackLayout::New();
    ctrl_row.SetOrientation(StackOrientation::HORIZONTAL);
    ctrl_row.SetSpacing(6.0f);
    ctrl_row.SetLayoutParams(
        StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
    for (const auto& c : controls) {
      ctrl_row.Add(c);
    }
    row.Add(ctrl_row);
    card.AddChild(row);
  }

  void RegisterInitialAnnotations() {
    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"settings.nav.rail",
                             "",
                             "NavigationRail",
                             "Settings category navigation rail",
                             {24, 96, 220, 620},
                             {24, 96, 220, 620},
                             false,
                             true,
                             "Categories",
                             "navigation",
                             active_category_,
                             ""});
    ViewRegistry().Register({"settings.search",
                             "",
                             "SearchBar",
                             "Search settings items",
                             {268, 96, 720, 44},
                             {268, 96, 720, 44},
                             false,
                             true,
                             "Search",
                             "searchbox",
                             search_query_,
                             ""});
    ViewRegistry().Register({"settings.sound.output",
                             "",
                             "ListItem",
                             "Current audio output device",
                             {268, 160, 720, 64},
                             {268, 160, 720, 64},
                             true,
                             true,
                             "Sound Output",
                             "listitem",
                             domain_->ActiveSoundOutput(),
                             ""});
    ViewRegistry().Register(
        {"settings.bt.list",
         "",
         "Card",
         "Paired Bluetooth devices and speakers",
         {268, 240, 720, 220},
         {268, 240, 720, 220},
         false,
         true,
         "Bluetooth Devices",
         "list",
         std::to_string(domain_->GetPairedDevices(false).size()),
         ""});
    ViewRegistry().Register(
        {"settings.a11y.zoom",
         "",
         "ListItem",
         "Screen magnification zoom percentage",
         {268, 480, 720, 64},
         {268, 480, 720, 64},
         false,
         true,
         "Magnification Zoom",
         "listitem",
         std::to_string(domain_->GetMagnificationZoom()) + "%",
         ""});
    ViewRegistry().Register(
        {"settings.general.language",
         "",
         "ListItem",
         "Display language selection",
         {268, 560, 720, 64},
         {268, 560, 720, 64},
         false,
         true,
         "Language",
         "listitem",
         domain_->GetItem("general.language")
             ? domain_->GetItem("general.language")->value_name
             : "English",
         ""});
  }

  void RefreshContent() {
    if (!domain_ || !sound_card_ || !bt_card_ || !display_card_ ||
        !general_card_) {
      return;
    }
    in_refresh_ = true;

    scaffold_->SetTitle(L("settings.title", "Settings", "설정"));
    scaffold_->SetSubtitle(
        L("settings.page", "Page", "페이지") + ": " + domain_->ActivePage() +
        "  |  " + L("settings.output", "Output", "출력") + ": " +
        domain_->ActiveSoundOutput() + "  |  " +
        L("settings.zoom", "Zoom", "확대") + ": " +
        std::to_string(domain_->GetMagnificationZoom()) + "%");
    if (scan_btn_) {
      scan_btn_.SetText(std::string(Strings().Scan()).c_str());
    }
    BuildNavRail();

    const bool show_all = (active_category_ == "all") || !search_query_.empty();
    const bool show_bt = show_all || active_category_ == "bluetooth";
    const bool show_sound = show_all || active_category_ == "sound";
    const bool show_display = show_all || active_category_ == "display";
    const bool show_general = show_all || active_category_ == "general";

    // --- Bluetooth Devices card ---
    bt_card_->ClearItems();
    int bt_shown = 0;
    if (show_bt) {
      for (const auto& dev : domain_->GetPairedDevices(false)) {
        if (!ContainsCaseInsensitive(
                dev.name + " " + dev.kind + " " + dev.address, search_query_)) {
          continue;
        }
        const std::string status = dev.connected
                                       ? std::string(Strings().Connected())
                                       : std::string(Strings().Disconnected());
        oneui_dali::OneUiListItem row(
            Tokens(), {dev.name, dev.address + " (" + dev.kind + ")", status,
                       true, dev.connected, false, "settings.bt." + dev.id});
        const std::string addr = dev.address;
        const bool expected = dev.connected;
        row.Toggle().SelectionChangedSignal().Connect(
            this, [this, addr, expected](Dali::Ui::View, bool selected,
                                         Dali::Ui::InputEvent) {
              if (in_refresh_ || selected == expected) {
                return;
              }
              action_common::TraceUiSwitch("settings.bt." + addr, selected);
              if (selected) {
                domain_->ConnectDevice(addr, "multi");
              } else {
                domain_->DisconnectDevice(addr);
              }
              ScheduleRefresh();
            });
        bt_card_->AddChild(row.Root());
        ++bt_shown;
      }
    }
    bt_card_->Root().SetVisible(show_bt && bt_shown > 0);

    // --- Sound Output card ---
    sound_card_->ClearItems();
    int sound_shown = 0;
    const std::string active_out = domain_->ActiveSoundOutput();
    if (show_sound &&
        ContainsCaseInsensitive(
            "sound output speaker q-symphony wifi tv " + active_out,
            search_query_)) {
      oneui_dali::OneUiListItem sound_item(
          Tokens(),
          {L("sound.active", "Active Sound Output", "현재 사운드 출력"),
           L("sound.synced", "Synced across UI, Service & Plugins",
             "UI, 서비스, 플러그인 간 실시간 동기화"),
           active_out, false, false, false, "settings.sound.output"});
      sound_card_->AddChild(sound_item.Root());

      std::vector<Dali::Ui::View> out_btns;
      out_btns.push_back(
          MakePillButton(L("sound.tv", "TV Speaker", "TV 스피커"),
                         active_out == "TV Speaker", [this]() {
                           std::string out;
                           domain_->DisconnectWifiSpeaker(out);
                           domain_->DisconnectQSymphony(out);
                           domain_->DisconnectDevice("");
                           ScheduleRefresh();
                         }));
      out_btns.push_back(
          MakePillButton(L("sound.wifi", "Wi-Fi Living", "Wi-Fi 거실"),
                         active_out == "Living Room Wi-Fi Speaker", [this]() {
                           std::string out;
                           domain_->ConnectWifiSpeaker(1, out);
                           ScheduleRefresh();
                         }));
      out_btns.push_back(
          MakePillButton("Q-Symphony", active_out == "Q-Symphony", [this]() {
            domain_->ConnectQSymphony();
            ScheduleRefresh();
          }));
      AddActionRow(*sound_card_,
                   L("sound.quick", "Quick Output Switch", "빠른 출력 전환"),
                   L("sound.quick_sub", "Select audio destination",
                     "오디오 출력 대상을 선택하세요"),
                   out_btns, "settings.sound.quick");
      sound_shown = 2;
    }
    sound_card_->Root().SetVisible(show_sound && sound_shown > 0);

    // --- Display & Accessibility card ---
    display_card_->ClearItems();
    int display_shown = 0;
    if (show_display) {
      if (const auto item = domain_->GetItem("picture.mode");
          item && ContainsCaseInsensitive(item->display_name + " picture mode",
                                          search_query_)) {
        std::vector<Dali::Ui::View> btns;
        const std::vector<std::pair<std::string, std::string>> modes = {
            {"0", "Standard"}, {"1", "Dynamic"}, {"2", "Movie"}};
        for (const auto& [val, label] : modes) {
          btns.push_back(
              MakePillButton(label, item->value == val, [this, val]() {
                domain_->SetItemValue("picture.mode", val);
                ScheduleRefresh();
              }));
        }
        AddActionRow(*display_card_, item->display_name, item->help_text, btns,
                     "settings.item.picture.mode");
        ++display_shown;
      }

      if (const auto item = domain_->GetItem("picture.brightness");
          item && ContainsCaseInsensitive(item->display_name + " brightness",
                                          search_query_)) {
        const int cur = std::atoi(item->value.c_str());
        std::vector<Dali::Ui::View> btns;
        btns.push_back(MakePillButton("-10", false, [this, cur]() {
          domain_->SetItemValue("picture.brightness",
                                std::to_string(std::max(0, cur - 10)));
          ScheduleRefresh();
        }));
        auto val_lbl = Dali::Ui::Label::New(item->value_name.c_str());
        val_lbl.SetTextColor(Col(Tokens().colors.primary));
        btns.push_back(val_lbl);
        btns.push_back(MakePillButton("+10", false, [this, cur]() {
          domain_->SetItemValue("picture.brightness",
                                std::to_string(std::min(100, cur + 10)));
          ScheduleRefresh();
        }));
        AddActionRow(*display_card_, item->display_name, item->help_text, btns,
                     "settings.item.picture.brightness");
        ++display_shown;
      }

      if (const auto item =
              domain_->GetItem("accessibility.magnification_enabled");
          item && ContainsCaseInsensitive(item->display_name + " zoom a11y",
                                          search_query_)) {
        const bool enabled = (item->value == "true");
        oneui_dali::OneUiListItem row(
            Tokens(), {item->display_name, item->help_text, item->value_name,
                       true, enabled, false, "settings.item.mag_enabled"});
        row.Toggle().SelectionChangedSignal().Connect(
            this, [this, enabled](Dali::Ui::View, bool selected,
                                  Dali::Ui::InputEvent) {
              if (in_refresh_ || selected == enabled) {
                return;
              }
              action_common::TraceUiSwitch("settings.a11y.zoom", selected);
              domain_->SetMagnificationZoom(selected ? 150 : 100);
              ScheduleRefresh();
            });
        display_card_->AddChild(row.Root());
        ++display_shown;
      }

      if (ContainsCaseInsensitive("magnification zoom percentage a11y",
                                  search_query_)) {
        const int z = domain_->GetMagnificationZoom();
        std::vector<Dali::Ui::View> btns;
        btns.push_back(MakePillButton("-50%", false, [this, z]() {
          domain_->SetMagnificationZoom(std::max(100, z - 50));
          ScheduleRefresh();
        }));
        auto z_lbl = Dali::Ui::Label::New((std::to_string(z) + "%").c_str());
        z_lbl.SetTextColor(Col(Tokens().colors.primary));
        btns.push_back(z_lbl);
        btns.push_back(MakePillButton("+50%", false, [this, z]() {
          domain_->SetMagnificationZoom(std::min(500, z + 50));
          ScheduleRefresh();
        }));
        AddActionRow(*display_card_,
                     L("a11y.zoom", "Magnification Zoom", "화면 확대 배율"),
                     L("a11y.zoom_sub", "Adjust zoom level (100-500%)",
                       "화면 확대 비율 조정 (100-500%)"),
                     btns, "settings.a11y.zoom");
        ++display_shown;
      }

      if (const auto item = domain_->GetItem("display.theme");
          item &&
          ContainsCaseInsensitive(item->display_name + " theme dark light",
                                  search_query_)) {
        std::vector<Dali::Ui::View> btns;
        btns.push_back(
            MakePillButton("Light", item->value == "light", [this]() {
              domain_->SetItemValue("display.theme", "light");
              ScheduleRefresh();
            }));
        btns.push_back(MakePillButton("Dark", item->value == "dark", [this]() {
          domain_->SetItemValue("display.theme", "dark");
          ScheduleRefresh();
        }));
        AddActionRow(*display_card_, item->display_name, item->help_text, btns,
                     "settings.item.display.theme");
        ++display_shown;
      }
    }
    display_card_->Root().SetVisible(show_display && display_shown > 0);

    // --- General card ---
    general_card_->ClearItems();
    int general_shown = 0;
    if (show_general) {
      if (const auto item = domain_->GetItem("general.auto_update");
          item && ContainsCaseInsensitive(
                      item->display_name + " general update", search_query_)) {
        const bool enabled = (item->value == "true");
        oneui_dali::OneUiListItem row(
            Tokens(), {item->display_name, item->help_text, item->value_name,
                       true, enabled, false, "settings.general.auto_update"});
        row.Toggle().SelectionChangedSignal().Connect(
            this, [this, enabled](Dali::Ui::View, bool selected,
                                  Dali::Ui::InputEvent) {
              if (in_refresh_ || selected == enabled) {
                return;
              }
              action_common::TraceUiSwitch("settings.general.auto_update", selected);
              domain_->SetItemValue("general.auto_update",
                                    selected ? "true" : "false");
              ScheduleRefresh();
            });
        general_card_->AddChild(row.Root());
        ++general_shown;
      }
      if (const auto item = domain_->GetItem("general.language");
          item && ContainsCaseInsensitive(
                      item->display_name + " language ko en", search_query_)) {
        std::vector<Dali::Ui::View> btns;
        btns.push_back(
            MakePillButton("English", item->value == "en_US", [this]() {
              domain_->SetItemValue("general.language", "en_US");
              Strings().SetLocaleFromTag("en_US");
              ScheduleRefresh();
            }));
        btns.push_back(
            MakePillButton("한국어", item->value == "ko_KR", [this]() {
              domain_->SetItemValue("general.language", "ko_KR");
              Strings().SetLocaleFromTag("ko_KR");
              ScheduleRefresh();
            }));
        AddActionRow(*general_card_, L("general.language", "Language", "언어"),
                     item->help_text, btns, "settings.general.language");
        ++general_shown;
      }
    }
    general_card_->Root().SetVisible(show_general && general_shown > 0);

    RegisterInitialAnnotations();
    in_refresh_ = false;
  }

  std::unique_ptr<settings_domain::SettingsDomainStore> domain_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiSearchBar> search_bar_;
  Dali::Ui::TextButton scan_btn_;
  std::unique_ptr<oneui_dali::OneUiCard> sound_card_;
  std::unique_ptr<oneui_dali::OneUiCard> bt_card_;
  std::unique_ptr<oneui_dali::OneUiCard> display_card_;
  std::unique_ptr<oneui_dali::OneUiCard> general_card_;
  std::string active_category_ = "all";
  std::string search_query_;
  bool in_refresh_ = false;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  SettingsUiApp app(argc, argv);
  return app.Run();
}
