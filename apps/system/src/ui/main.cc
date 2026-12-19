#include <dali-ui-components/public-api/switch.h>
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

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/system_model.h"
#include "oneui_dali/components.h"
#include "provider/system_fg_provider.h"
#include "provider/system_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.system";
constexpr const char* kLogTag = "DALI_SYSTEM_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::GridLayout;
using Dali::Ui::GridLayoutParams;
using Dali::Ui::GridLength;
using Dali::Ui::LayoutAlignment;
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

unsigned int AccentForKind(const std::string& kind) {
  if (kind == "bt") return 0x2563EB;
  if (kind == "wifi") return 0x0D9488;
  if (kind == "receiver") return 0x7C3AED;
  if (kind == "usb") return 0xD97706;
  return 0x1D4ED8;
}

class SystemUiApp final : public action_common::OneUiAppBase,
                          public Dali::ConnectionTracker {
 public:
  SystemUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~SystemUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<system_domain::SystemModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed SystemModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Sound & Volume Mixer",
        "Master, Bluetooth, Wi-Fi, AV Receiver & USB Outputs");

    hero_slot_ = StackLayout::New();
    hero_slot_.SetOrientation(StackOrientation::VERTICAL);
    hero_slot_.SetRequestedWidth(MATCH_PARENT);
    hero_slot_.SetRequestedHeight(WRAP_CONTENT);

    mixer_slot_ = StackLayout::New();
    mixer_slot_.SetOrientation(StackOrientation::VERTICAL);
    mixer_slot_.SetSpacing(12.0f);
    mixer_slot_.SetRequestedWidth(MATCH_PARENT);
    mixer_slot_.SetRequestedHeight(WRAP_CONTENT);

    scaffold_->Content().Add(hero_slot_);
    scaffold_->Content().Add(mixer_slot_);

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
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<system_domain::SystemModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<system_domain::SystemViewFactory>(
              ViewRegistry()));
      set->Keep(
             std::make_unique<rpc_port::implsystem::stub::TizenActionSystem>())
          .Listen(std::make_shared<system_domain::SystemFgFactory>(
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

  void OnExternalStateChanged() override {
    dlog_print(DLOG_INFO, kLogTag,
               "External StateStore update detected; refreshing System UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    SystemUiApp* self;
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

  // High-contrast nested StackLayout bar meter for crisp 1024x768 rendering.
  StackLayout BuildMeter(int level, bool muted, unsigned int accent,
                         float width_px, float height_px) {
    auto track = StackLayout::New();
    track.SetOrientation(StackOrientation::HORIZONTAL);
    track.SetRequestedWidth(width_px);
    track.SetRequestedHeight(height_px);
    track.SetCornerRadius(height_px / 2.0f);
    track.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    track.SetBackgroundColor(Hex(0xE2E8F0));

    const float ratio = muted ? 0.0f : (std::clamp(level, 0, 100) / 100.0f);
    const float fill_w = std::max(muted ? 0.0f : 6.0f, width_px * ratio);
    if (fill_w > 0.0f) {
      auto fill = StackLayout::New();
      fill.SetRequestedWidth(fill_w);
      fill.SetRequestedHeight(height_px);
      fill.SetCornerRadius(height_px / 2.0f);
      fill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      fill.SetBackgroundColor(muted ? Hex(0x94A3B8) : Hex(accent));
      track.Add(fill);
    }
    return track;
  }

  void BuildMasterCard(const system_domain::VolumeOutput& master) {
    ClearChildren(hero_slot_);
    auto card = StackLayout::New();
    card.SetOrientation(StackOrientation::VERTICAL);
    card.SetSpacing(12.0f);
    card.SetPadding(22.0f);
    card.SetRequestedWidth(MATCH_PARENT);
    card.SetRequestedHeight(WRAP_CONTENT);
    card.SetCornerRadius(24.0f);
    card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    card.SetBackgroundColor(Hex(0x0F172A));
    card.SetProperty(Dali::Actor::Property::NAME, "system.master.card");

    auto top = StackLayout::New();
    top.SetOrientation(StackOrientation::HORIZONTAL);
    top.SetRequestedWidth(MATCH_PARENT);
    top.SetRequestedHeight(WRAP_CONTENT);

    auto info = StackLayout::New();
    info.SetOrientation(StackOrientation::VERTICAL);
    info.SetSpacing(4.0f);
    info.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    auto badge = Dali::Ui::Label::New(
        master.muted ? "MASTER OUTPUT  ·  MUTED" : "MASTER OUTPUT  ·  ACTIVE");
    badge.SetFontSize(11.0f);
    badge.SetTextColor(master.muted ? Hex(0xFCA5A5) : Hex(0x60A5FA));
    info.Add(badge);

    auto title = Dali::Ui::Label::New(master.name.c_str());
    title.SetFontSize(Tokens().typography.title_sp);
    title.SetTextColor(Hex(0xFFFFFF));
    info.Add(title);
    top.Add(info);

    auto readout =
        Dali::Ui::Label::New((std::to_string(master.level) + "%").c_str());
    readout.SetFontSize(34.0f);
    readout.SetTextColor(master.muted ? Hex(0x94A3B8) : Hex(0xFFFFFF));
    top.Add(readout);
    card.Add(top);

    card.Add(BuildMeter(master.level, master.muted, 0x3B82F6, 900.0f, 16.0f));

    auto controls = StackLayout::New();
    controls.SetOrientation(StackOrientation::HORIZONTAL);
    controls.SetSpacing(10.0f);
    controls.Add(MakePill("- 5", false, 0x334155, [this]() {
      model_->LowerVolume("master", 5);
      ScheduleRefresh();
    }));
    controls.Add(MakePill("+ 5", false, 0x334155, [this]() {
      model_->RaiseVolume("master", 5);
      ScheduleRefresh();
    }));
    controls.Add(MakePill(master.muted ? "Unmute" : "Mute", master.muted,
                          0xEF4444, [this, muted = master.muted]() {
                            if (muted) {
                              model_->Unmute("master");
                            } else {
                              model_->Mute("master");
                            }
                            ScheduleRefresh();
                          }));
    controls.Add(MakePill("Preset 50%", false, 0x2563EB, [this]() {
      model_->SetVolume("master", 50);
      ScheduleRefresh();
    }));
    card.Add(controls);

    hero_slot_.Add(card);
  }

  void BuildOutputGrid(
      const std::vector<system_domain::VolumeOutput>& outputs) {
    ClearChildren(mixer_slot_);
    auto hdr = Dali::Ui::Label::New("Connected Audio Outputs");
    hdr.SetFontSize(Tokens().typography.headline_sp);
    hdr.SetTextColor(Col(Tokens().colors.on_surface));
    mixer_slot_.Add(hdr);

    std::vector<system_domain::VolumeOutput> devices;
    for (const auto& o : outputs) {
      if (o.id != "master") devices.push_back(o);
    }

    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(12.0f);
    grid.SetRowSpacing(12.0f);
    const int cols = compact_ ? 1 : 2;
    for (int c = 0; c < cols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((devices.size() + cols - 1) / cols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(172.0f));
    }

    for (size_t i = 0; i < devices.size(); ++i) {
      const auto& d = devices[i];
      const unsigned int accent = AccentForKind(d.kind);
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(10.0f);
      card.SetPadding(16.0f);
      card.SetBackgroundColor(Col(Tokens().colors.surface));
      card.SetCornerRadius(22.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetProperty(Dali::Actor::Property::NAME,
                       ("system.output." + d.id).c_str());
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / cols))
                               .SetColumn(static_cast<uint32_t>(i % cols)));

      auto head = StackLayout::New();
      head.SetOrientation(StackOrientation::HORIZONTAL);
      head.SetRequestedWidth(MATCH_PARENT);
      head.SetRequestedHeight(WRAP_CONTENT);

      auto name_col = StackLayout::New();
      name_col.SetOrientation(StackOrientation::VERTICAL);
      name_col.SetSpacing(2.0f);
      name_col.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

      auto tag = Dali::Ui::Label::New(
          (d.kind == "bt" || d.kind == "wifi")
              ? (d.active ? "PLUGIN SYNCED · ONLINE" : "OFFLINE")
              : (d.active ? "LOCAL MIXER · ONLINE" : "OFFLINE"));
      tag.SetFontSize(10.0f);
      tag.SetTextColor(Hex(accent));
      name_col.Add(tag);

      auto nm = Dali::Ui::Label::New(d.name.c_str());
      nm.SetFontSize(Tokens().typography.body_sp + 1.0f);
      nm.SetTextColor(Col(Tokens().colors.on_surface));
      name_col.Add(nm);
      head.Add(name_col);

      auto lv = Dali::Ui::Label::New(
          (d.muted ? "MUTE" : (std::to_string(d.level) + "%")).c_str());
      lv.SetFontSize(22.0f);
      lv.SetTextColor(d.muted ? Hex(0xEF4444) : Hex(accent));
      head.Add(lv);
      card.Add(head);

      card.Add(BuildMeter(d.level, d.muted, accent, 410.0f, 12.0f));

      auto row = StackLayout::New();
      row.SetOrientation(StackOrientation::HORIZONTAL);
      row.SetSpacing(8.0f);
      row.Add(MakePill("-5", false, accent, [this, id = d.id]() {
        model_->LowerVolume(id, 5);
        ScheduleRefresh();
      }));
      row.Add(MakePill("+5", false, accent, [this, id = d.id]() {
        model_->RaiseVolume(id, 5);
        ScheduleRefresh();
      }));
      auto sw = Dali::Ui::Switch::New();
      sw.SetSelected(!d.muted);
      sw.SelectionChangedSignal().Connect(
          this, [this, id = d.id](Dali::Ui::View, bool selected,
                                  Dali::Ui::InputEvent) {
            action_common::TraceUiSwitch("system.output." + id, selected);
            if (selected) {
              model_->Unmute(id);
            } else {
              model_->Mute(id);
            }
            ScheduleRefresh();
          });
      auto mute_lbl = Dali::Ui::Label::New(d.muted ? "Muted" : "On");
      mute_lbl.SetFontSize(Tokens().typography.caption_sp);
      mute_lbl.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      mute_lbl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      row.Add(mute_lbl);
      row.Add(sw);
      card.Add(row);

      grid.Add(card);
    }
    mixer_slot_.Add(grid);
  }

  void RefreshContent() {
    if (!model_ || !hero_slot_ || !mixer_slot_) return;
    const auto outputs = model_->ListOutputs();
    const auto master = model_->GetOutput("master");
    if (master) {
      BuildMasterCard(*master);
      scaffold_->SetSubtitle("Master: " + std::to_string(master->level) + "%" +
                             (master->muted ? " (Muted)" : "") +
                             "  |  Outputs: " + std::to_string(outputs.size()) +
                             "  |  Last: " + model_->LastAction());
    }
    BuildOutputGrid(outputs);

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    if (master) {
      ViewRegistry().Register(
          {"system.master.card",
           "",
           "Card",
           "Master TV volume level and mute controls",
           {24, 96, 976, 170},
           {24, 96, 976, 170},
           true,
           true,
           "Master TV",
           "slider",
           std::to_string(master->level) + (master->muted ? " muted" : ""),
           ""});
    }
    int idx = 0;
    for (const auto& o : outputs) {
      if (o.id == "master") continue;
      const int col = idx % 2;
      const int row = idx / 2;
      ViewRegistry().Register(
          {"system.output." + o.id,
           "",
           "Card",
           o.name + " volume meter and mute toggle",
           {24 + col * 492, 290 + row * 184, 476, 172},
           {24 + col * 492, 290 + row * 184, 476, 172},
           false,
           o.active,
           o.name,
           "slider",
           std::to_string(o.level) + (o.muted ? " muted" : ""),
           ""});
      ++idx;
    }
  }

  std::unique_ptr<system_domain::SystemModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout hero_slot_;
  StackLayout mixer_slot_;
  bool compact_ = false;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  SystemUiApp app(argc, argv);
  return app.Run();
}
