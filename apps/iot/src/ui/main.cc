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
#include <functional>
#include <memory>
#include <string>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/iot_model.h"
#include "oneui_dali/components.h"
#include "provider/iot_fg_provider.h"
#include "provider/iot_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.iot";
constexpr const char* kLogTag = "DALI_IOT_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::StackLayout;
using Dali::Ui::StackLayoutParams;
using Dali::Ui::StackOrientation;
using Dali::Ui::UiColor;
using Dali::Ui::WRAP_CONTENT;

UiColor Hex(unsigned int rgb, float a = 1.0f) {
  return UiColor(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(rgb & 0xFF) / 255.0f, a);
}

class IotUiApp final : public action_common::OneUiAppBase,
                       public Dali::ConnectionTracker {
 public:
  IotUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~IotUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<iot_domain::IotModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed IotModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "SmartThings", "My Home · Connected Devices & Routines");

    // Scenes quick-run bar
    scenes_bar_ = StackLayout::New();
    scenes_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    scenes_bar_.SetSpacing(8.0f);
    scenes_bar_.SetRequestedWidth(MATCH_PARENT);
    scenes_bar_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(scenes_bar_);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    sidebar_col_ = StackLayout::New();
    sidebar_col_.SetOrientation(StackOrientation::VERTICAL);
    sidebar_col_.SetSpacing(10.0f);
    sidebar_col_.SetRequestedWidth(210.0f);
    sidebar_col_.SetRequestedHeight(WRAP_CONTENT);

    grid_col_ = StackLayout::New();
    grid_col_.SetOrientation(StackOrientation::VERTICAL);
    grid_col_.SetSpacing(12.0f);
    grid_col_.SetRequestedWidth(MATCH_PARENT);
    grid_col_.SetRequestedHeight(WRAP_CONTENT);
    grid_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(sidebar_col_);
    split_row_.Add(grid_col_);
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
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model =
              set->Keep(std::make_unique<iot_domain::IotModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(
                  std::make_shared<iot_domain::IotViewFactory>(ViewRegistry()));
          set->Keep(std::make_unique<rpc_port::impliot::stub::TizenActionIoT>())
              .Listen(std::make_shared<iot_domain::IotFgFactory>(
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

  void OnExternalStateChanged() override { ScheduleRefresh(); }
  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    IotUiApp* self;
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
    while (layout.GetChildCount() > 0) layout.Remove(layout.GetChildAt(0));
  }

  Dali::Ui::TextButton MakePill(const std::string& label, bool active,
                                UiColor active_bg,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(11.0f, 11.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(16.0f);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? active_bg : Hex(0xE8EEF5));
    btn.SetTextColor(active ? Hex(0xFFFFFF) : Hex(0x1E293B));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) on_click();
        });
    return btn;
  }

  Dali::Ui::View MakeBadge(const std::string& text, UiColor bg, UiColor fg) {
    auto pill = StackLayout::New();
    pill.SetOrientation(StackOrientation::HORIZONTAL);
    pill.SetPadding(9.0f, 9.0f, 3.0f, 3.0f);
    pill.SetBackgroundColor(bg);
    pill.SetCornerRadius(12.0f);
    pill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    auto lbl = Dali::Ui::Label::New(text.c_str());
    lbl.SetFontSize(11.0f);
    lbl.SetTextColor(fg);
    pill.Add(lbl);
    return pill;
  }

  void RefreshContent() {
    if (!model_ || !scenes_bar_ || !sidebar_col_ || !grid_col_) return;
    const std::string screen = model_->CurrentScreen();
    const std::string room_filter = model_->ActiveRoomFilter();
    const std::string last_scene = model_->LastSceneRun();
    const auto scenes = model_->GetScenes("loc-home");
    const auto rooms = model_->GetRooms("loc-home");
    auto devices = model_->GetDevices("loc-home", "",
                                      room_filter == "all" ? "" : room_filter);

    ClearChildren(scenes_bar_);
    ClearChildren(sidebar_col_);
    ClearChildren(grid_col_);

    // 1. Scenes Quick-Run Bar
    scenes_bar_.Add(MakeBadge("SCENES", Hex(0x0381FE), Hex(0xFFFFFF)));
    for (const auto& sc : scenes) {
      const bool ran = (last_scene == sc.name);
      const std::string sid = sc.id;
      scenes_bar_.Add(
          MakePill("▶ " + sc.name, ran, Hex(0x0D9488), [this, sid]() {
            model_->RunScene(sid);
            ScheduleRefresh();
          }));
    }

    // 2. Location / Room Sidebar Navigation
    oneui_dali::OneUiCard nav_card(Tokens(), "My Home · Rooms");
    nav_card.AddChild(MakePill(
        "All Rooms (" + std::to_string(model_->GetSelfDevices().size()) + ")",
        room_filter == "all", Hex(0x0381FE), [this]() {
          model_->SetActiveRoomFilter("all");
          ScheduleRefresh();
        }));
    for (const auto& r : rooms) {
      const std::string rid = r.id;
      nav_card.AddChild(
          MakePill(r.name, room_filter == rid, Hex(0x0381FE), [this, rid]() {
            model_->SetActiveRoomFilter(rid);
            ScheduleRefresh();
          }));
    }
    sidebar_col_.Add(nav_card.Root());

    oneui_dali::OneUiCard view_card(Tokens(), "Screen");
    view_card.AddChild(
        MakeBadge("View: " + screen, Hex(0xDBEAFE), Hex(0x1D4ED8)));
    view_card.AddChild(
        MakeBadge("Routine: " + last_scene, Hex(0xCCFBF1), Hex(0x0F766E)));
    sidebar_col_.Add(view_card.Root());

    // 3. Device Capability Cards (2 columns)
    auto hdr = StackLayout::New();
    hdr.SetOrientation(StackOrientation::HORIZONTAL);
    hdr.SetSpacing(8.0f);
    auto h_lbl = Dali::Ui::Label::New(
        ("Connected Devices (" + std::to_string(devices.size()) + ")").c_str());
    h_lbl.SetFontSize(Tokens().typography.title_sp - 2.0f);
    h_lbl.SetTextColor(Hex(0x0F172A));
    hdr.Add(h_lbl);
    grid_col_.Add(hdr);

    for (size_t i = 0; i < devices.size(); i += 2) {
      auto row = StackLayout::New();
      row.SetOrientation(StackOrientation::HORIZONTAL);
      row.SetSpacing(12.0f);
      row.SetRequestedWidth(MATCH_PARENT);
      for (size_t j = i; j < std::min(i + 2, devices.size()); ++j) {
        const auto& d = devices[j];
        auto card = StackLayout::New();
        card.SetOrientation(StackOrientation::VERTICAL);
        card.SetSpacing(8.0f);
        card.SetPadding(16.0f);
        card.SetCornerRadius(22.0f);
        card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        card.SetBackgroundColor(d.switch_on ? Hex(0xFFFFFF) : Hex(0xE2E8F0));
        card.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

        auto top = StackLayout::New();
        top.SetOrientation(StackOrientation::HORIZONTAL);
        top.SetSpacing(6.0f);
        top.Add(MakeBadge(d.switch_on ? "ON" : "OFF",
                          d.switch_on ? Hex(0x1D9A55) : Hex(0x64748B),
                          Hex(0xFFFFFF)));
        top.Add(MakeBadge(d.room_name, Hex(0xF1F5F9), Hex(0x334155)));
        if (d.favorite) {
          top.Add(MakeBadge("★", Hex(0xFEF3C7), Hex(0xB45309)));
        }
        card.Add(top);

        auto name = Dali::Ui::Label::New(d.name.c_str());
        name.SetFontSize(Tokens().typography.body_sp + 1.0f);
        name.SetTextColor(Hex(0x0F172A));
        card.Add(name);

        auto status = Dali::Ui::Label::New(d.status_summary.c_str());
        status.SetFontSize(Tokens().typography.caption_sp + 1.0f);
        status.SetTextColor(d.switch_on ? Hex(0x0381FE) : Hex(0x64748B));
        card.Add(status);

        const std::string did = d.id;
        const bool is_on = d.switch_on;
        card.Add(MakePill(is_on ? "Turn Off" : "Turn On", is_on, Hex(0x0381FE),
                          [this, did, is_on]() {
                            model_->ControlDevice(did, "main", "switch",
                                                  is_on ? "off" : "on", "[]");
                            ScheduleRefresh();
                          }));
        row.Add(card);
      }
      grid_col_.Add(row);
    }

    scaffold_->SetSubtitle("Screen: " + screen +
                           "  |  Devices: " + std::to_string(devices.size()) +
                           "  |  Last Scene: " + last_scene +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"iot.devices.grid",
                             "",
                             "Grid",
                             "SmartThings device capability cards",
                             {250, 150, 750, 420},
                             {250, 150, 750, 420},
                             true,
                             true,
                             screen,
                             "grid",
                             std::to_string(devices.size()),
                             ""});
    ViewRegistry().Register({"iot.scenes.bar",
                             "",
                             "Bar",
                             "Quick-run SmartThings routines bar",
                             {24, 96, 976, 44},
                             {24, 96, 976, 44},
                             false,
                             true,
                             last_scene,
                             "toolbar",
                             std::to_string(scenes.size()),
                             ""});
    ViewRegistry().Register({"iot.rooms.sidebar",
                             "",
                             "Sidebar",
                             "Location and room navigation rail",
                             {24, 150, 210, 320},
                             {24, 150, 210, 320},
                             false,
                             true,
                             room_filter,
                             "navigation",
                             std::to_string(rooms.size()),
                             ""});
  }

  std::unique_ptr<iot_domain::IotModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout scenes_bar_;
  StackLayout split_row_;
  StackLayout sidebar_col_;
  StackLayout grid_col_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  IotUiApp app(argc, argv);
  return app.Run();
}
