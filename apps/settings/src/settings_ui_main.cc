#include <app_control.h>
#include <dali-ui-components/public-api/text-button.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "ImplSettings.h"
#include "ImplView.h"
#include "action_common/oneui_app_base.h"
#include "oneui_dali/components.h"
#include "settings_store.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.settings";
constexpr const char* kLogTag = "DALI_SETTINGS_UI";

using ViewStub = rpc_port::implview::stub::TizenActionView;
using SettingsStub = rpc_port::implsettings::stub::TizenActionSettings;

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

class SettingsUiApp;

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
      navigate_cb_("bluetooth_speakers");
    }
    return {true, ""};
  }

  rpc_port::implsettings::TizenEntityStatus OpenBluetoothDeviceList() override {
    domain_.SetActivePage("bluetooth_devices");
    if (navigate_cb_) {
      navigate_cb_("bluetooth_devices");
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
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    domain_ = std::make_unique<settings_domain::SettingsDomainStore>(Store());
    if (!domain_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed SettingsDomainStore");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Settings", "One UI Device & Sound Control");

    auto search = std::make_unique<oneui_dali::OneUiSearchBar>(
        Tokens(), std::string(Strings().SearchPlaceholder()));
    scaffold_->Content().Add(search->Root());
    search_bar_ = std::move(search);

    auto scan_btn =
        Dali::Ui::TextButton::New(std::string(Strings().Scan()).c_str());
    scan_btn.ClickedSignal().Connect(
        this, [this](Dali::Ui::View, Dali::Ui::InputEvent) {
          domain_->ScanDevices();
          RefreshContent();
        });
    scaffold_->AddActionControl(scan_btn);

    sound_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Sound & Output");
    bt_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Bluetooth Devices");
    display_card_ = std::make_unique<oneui_dali::OneUiCard>(
        Tokens(), "Display & Accessibility");

    scaffold_->Content().Add(sound_card_->Root());
    scaffold_->Content().Add(bt_card_->Root());
    scaffold_->Content().Add(display_card_->Root());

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

    RegisterInitialAnnotations();
    RefreshContent();

    view_stub_ = std::make_unique<ViewStub>();
    view_stub_->Listen(std::make_shared<SettingsViewFactory>(ViewRegistry()));

    settings_stub_ = std::make_unique<SettingsStub>();
    settings_stub_->Listen(std::make_shared<SettingsFgFactory>(
        *domain_, [this](const std::string& page) {
          scaffold_->SetStatusText("Opened: " + page);
          RefreshContent();
        }));

    dlog_print(DLOG_INFO, kLogTag, "org.tizen.dali.settings UI ready");
    return true;
  }

  void OnExternalStateChanged() override {
    if (domain_ && scaffold_) {
      dlog_print(DLOG_INFO, kLogTag,
                 "External StateStore update detected; refreshing UI");
      RefreshContent();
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
      RefreshContent();
    }
  }

  void OnLocaleUpdated() override { RefreshContent(); }

 private:
  void RegisterInitialAnnotations() {
    ViewRegistry().Clear();
    ViewRegistry().Register({"settings.search",
                             "",
                             "SearchBar",
                             "Search settings items",
                             {32, 88, 960, 44},
                             {32, 88, 960, 44},
                             false,
                             true,
                             "Search",
                             "searchbox",
                             "",
                             ""});
    ViewRegistry().Register({"settings.sound.output",
                             "",
                             "ListItem",
                             "Current audio output device",
                             {32, 160, 960, 64},
                             {32, 160, 960, 64},
                             true,
                             true,
                             "Sound Output",
                             "listitem",
                             domain_->ActiveSoundOutput(),
                             ""});
    ViewRegistry().Register({"settings.bt.list",
                             "",
                             "Card",
                             "Paired Bluetooth devices and speakers",
                             {32, 240, 960, 220},
                             {32, 240, 960, 220},
                             false,
                             true,
                             "Bluetooth Devices",
                             "list",
                             "",
                             ""});
    ViewRegistry().Register(
        {"settings.a11y.zoom",
         "",
         "ListItem",
         "Screen magnification zoom percentage",
         {32, 480, 960, 64},
         {32, 480, 960, 64},
         false,
         true,
         "Magnification Zoom",
         "listitem",
         std::to_string(domain_->GetMagnificationZoom()) + "%",
         ""});
  }

  void RefreshContent() {
    if (!domain_ || !sound_card_ || !bt_card_ || !display_card_) {
      return;
    }

    const std::string page = domain_->ActivePage();
    scaffold_->SetSubtitle("Page: " + page +
                           "  |  Output: " + domain_->ActiveSoundOutput());

    sound_card_->ClearItems();
    oneui_dali::OneUiListItem sound_item(
        Tokens(), {"Active Sound Output", "Synced across UI, Service & Plugins",
                   domain_->ActiveSoundOutput(), false, false, true,
                   "settings.sound.output"});
    sound_card_->AddChild(sound_item.Root());

    bt_card_->ClearItems();
    for (const auto& dev : domain_->GetPairedDevices(false)) {
      const std::string status = dev.connected
                                     ? std::string(Strings().Connected())
                                     : std::string(Strings().Disconnected());
      oneui_dali::OneUiListItem row(
          Tokens(), {dev.name, dev.address + " (" + dev.kind + ")", status,
                     true, dev.connected, false, "settings.bt." + dev.id});
      const std::string addr = dev.address;
      row.Toggle().SelectionChangedSignal().Connect(
          this,
          [this, addr](Dali::Ui::View, bool selected, Dali::Ui::InputEvent) {
            if (selected) {
              domain_->ConnectDevice(addr, "multi");
            } else {
              domain_->DisconnectDevice(addr);
            }
            RefreshContent();
          });
      bt_card_->AddChild(row.Root());
    }

    display_card_->ClearItems();
    for (const auto& item : domain_->SearchItems("")) {
      oneui_dali::OneUiListItem row(
          Tokens(), {item.display_name, item.help_text, item.value_name, false,
                     false, true, "settings.item." + item.menu_id});
      display_card_->AddChild(row.Root());
    }

    RegisterInitialAnnotations();
  }

  std::unique_ptr<settings_domain::SettingsDomainStore> domain_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiSearchBar> search_bar_;
  std::unique_ptr<oneui_dali::OneUiCard> sound_card_;
  std::unique_ptr<oneui_dali::OneUiCard> bt_card_;
  std::unique_ptr<oneui_dali::OneUiCard> display_card_;
  std::unique_ptr<ViewStub> view_stub_;
  std::unique_ptr<SettingsStub> settings_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  SettingsUiApp app(argc, argv);
  return app.Run();
}
