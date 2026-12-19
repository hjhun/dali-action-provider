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
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/photo_model.h"
#include "oneui_dali/components.h"
#include "provider/photo_fg_provider.h"
#include "provider/photo_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.photo";
constexpr const char* kLogTag = "DALI_PHOTO_UI";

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

std::string JoinTags(const std::vector<std::string>& items) {
  std::ostringstream oss;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) oss << ", ";
    oss << items[i];
  }
  return oss.str();
}

class PhotoUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  PhotoUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~PhotoUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<photo_domain::PhotoModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed PhotoModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Gallery", "Photos, Albums & Memories");

    // Top tab strip inside header action bar.
    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(tab_bar_);

    search_bar_ = std::make_unique<oneui_dali::OneUiSearchBar>(
        Tokens(), "Search photos, places, people...");
    search_bar_->Field().TextChangedSignal().Connect(
        this, [this](Dali::Ui::View) {
          if (search_bar_) {
            search_query_ = search_bar_->Text();
            ScheduleRefresh();
          }
        });
    scaffold_->Content().Add(search_bar_->Root());

    // Split view: Grid/Tab pane (left) | Photo detail/viewer pane (right).
    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(Tokens().spacing.md_dp);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    main_pane_ = StackLayout::New();
    main_pane_.SetOrientation(StackOrientation::VERTICAL);
    main_pane_.SetSpacing(Tokens().spacing.sm_dp);
    main_pane_.SetRequestedWidth(MATCH_PARENT);
    main_pane_.SetRequestedHeight(WRAP_CONTENT);
    main_pane_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.4f));

    detail_pane_ = StackLayout::New();
    detail_pane_.SetOrientation(StackOrientation::VERTICAL);
    detail_pane_.SetSpacing(Tokens().spacing.sm_dp);
    detail_pane_.SetBackgroundColor(Col(Tokens().colors.surface));
    detail_pane_.SetCornerRadius(Tokens().radii.card_dp);
    detail_pane_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    detail_pane_.SetPadding(Tokens().spacing.md_dp);
    detail_pane_.SetRequestedWidth(MATCH_PARENT);
    detail_pane_.SetRequestedHeight(WRAP_CONTENT);
    detail_pane_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(main_pane_);
    split_row_.Add(detail_pane_);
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
      auto& model =
          set->Keep(std::make_unique<photo_domain::PhotoModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(
              std::make_shared<photo_domain::PhotoViewFactory>(ViewRegistry()));
      set->Keep(std::make_unique<rpc_port::implphoto::stub::TizenActionPhoto>())
          .Listen(std::make_shared<photo_domain::PhotoFgFactory>(
              model, [this](const std::string& act) {
                PostToUi([this, act] {
                  action_common::TraceOk("action_out", act, "source=fg_tidl");
                  scaffold_->SetStatusText("Action: " + act);
                  if (act == "PlayMemory") {
                    active_tab_ = "memories";
                  } else if (act == "Open") {
                    const std::string src = model_->ActiveSource();
                    if (src == "quick_share")
                      active_tab_ = "devices";
                    else
                      active_tab_ = "photos";
                  }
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
               "External StateStore update detected; refreshing Gallery UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    PhotoUiApp* self;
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

  Dali::Ui::TextButton MakePillButton(const std::string& label, bool active,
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
          if (on_click) on_click();
        });
    return btn;
  }

  void RebuildTabs() {
    ClearChildren(tab_bar_);
    const std::vector<std::pair<std::string, std::string>> tabs = {
        {"photos", "Photos"},
        {"albums", "Albums"},
        {"memories", "Memories"},
        {"devices", "Phone Share"},
    };
    for (const auto& [id, label] : tabs) {
      tab_bar_.Add(MakePillButton(label, active_tab_ == id, [this, id]() {
        active_tab_ = id;
        ScheduleRefresh();
      }));
    }
  }

  void BuildPhotoGrid(const std::vector<photo_domain::PhotoItem>& photos,
                      const std::string& current_id) {
    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(10.0f);
    grid.SetRowSpacing(10.0f);
    constexpr int kCols = 3;
    for (int c = 0; c < kCols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((photos.size() + kCols - 1) / kCols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(146.0f));
    }

    for (size_t i = 0; i < photos.size(); ++i) {
      const auto& p = photos[i];
      const bool selected = (p.id == current_id);
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(6.0f);
      card.SetPadding(8.0f);
      card.SetBackgroundColor(selected ? Col(Tokens().colors.primary_container)
                                       : Col(Tokens().colors.surface));
      card.SetCornerRadius(18.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / kCols))
                               .SetColumn(static_cast<uint32_t>(i % kCols)));
      card.SetProperty(Dali::Actor::Property::NAME,
                       ("photo.card." + p.id).c_str());

      // Thumbnail placeholder panel with rich accent color + media badge.
      auto thumb = StackLayout::New();
      thumb.SetOrientation(StackOrientation::VERTICAL);
      thumb.SetPadding(8.0f);
      thumb.SetRequestedWidth(MATCH_PARENT);
      thumb.SetRequestedHeight(74.0f);
      thumb.SetCornerRadius(12.0f);
      thumb.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      thumb.SetBackgroundColor(Hex(p.accent_hex));

      auto badge = Dali::Ui::Label::New(
          (p.media_type == "video" ? "VIDEO" : p.album).c_str());
      badge.SetFontSize(10.0f);
      badge.SetTextColor(Hex(0xFFFFFF));
      thumb.Add(badge);

      auto src_lbl = Dali::Ui::Label::New(p.source.c_str());
      src_lbl.SetFontSize(10.0f);
      src_lbl.SetTextColor(Hex(0xFFFFFF, 0.85f));
      thumb.Add(src_lbl);
      card.Add(thumb);

      auto title_btn = Dali::Ui::TextButton::New(
          (p.location.empty() ? p.id : p.location).c_str());
      title_btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      title_btn.SetPadding(0.0f);
      title_btn.SetHorizontalAlignment(LayoutAlignment::START);
      title_btn.SetRequestedWidth(MATCH_PARENT);
      title_btn.SetRequestedHeight(22.0f);
      title_btn.SetBackgroundColor(UiColor(0.0f, 0.0f, 0.0f, 0.0f));
      title_btn.SetTextColor(Col(Tokens().colors.on_surface));
      const std::string pid = p.id;
      title_btn.ClickedSignal().Connect(
          this, [this, pid](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiClick("photo." + pid);
            model_->ShowPhoto(pid);
            ScheduleRefresh();
          });
      card.Add(title_btn);

      auto date_lbl = Dali::Ui::Label::New(
          p.date.size() >= 10 ? p.date.substr(0, 10).c_str() : p.date.c_str());
      date_lbl.SetFontSize(11.0f);
      date_lbl.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      card.Add(date_lbl);

      grid.Add(card);
    }
    main_pane_.Add(grid);
  }

  void BuildMainPane(const std::string& current_id) {
    ClearChildren(main_pane_);
    if (active_tab_ == "memories") {
      const auto feed = model_->GetMemories();
      const std::string active_mem = model_->ActiveMemoryId();
      oneui_dali::OneUiCard mem_card(Tokens(), "Curated Memories");
      for (const auto& m : feed.memories) {
        const bool playing =
            (active_mem == m.id) && model_->IsSlideshowRunning();
        auto row = StackLayout::New();
        row.SetOrientation(StackOrientation::HORIZONTAL);
        row.SetSpacing(10.0f);
        row.SetPadding(10.0f);
        row.SetRequestedWidth(MATCH_PARENT);
        row.SetBackgroundColor(playing ? Col(Tokens().colors.primary_container)
                                       : Col(Tokens().colors.surface_variant));
        row.SetCornerRadius(16.0f);
        row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);

        auto tcol = StackLayout::New();
        tcol.SetOrientation(StackOrientation::VERTICAL);
        tcol.SetSpacing(2.0f);
        tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        auto t = Dali::Ui::Label::New(m.title.c_str());
        t.SetFontSize(Tokens().typography.body_sp + 1.0f);
        t.SetTextColor(Col(Tokens().colors.on_surface));
        tcol.Add(t);
        auto s = Dali::Ui::Label::New(m.subtitle.c_str());
        s.SetFontSize(Tokens().typography.caption_sp);
        s.SetTextColor(Col(Tokens().colors.on_surface_secondary));
        tcol.Add(s);
        row.Add(tcol);

        row.Add(MakePillButton(playing ? "Playing" : "Play", playing,
                               [this, mid = m.id]() {
                                 model_->PlayMemory(mid);
                                 ScheduleRefresh();
                               }));
        mem_card.AddChild(row);
      }
      main_pane_.Add(mem_card.Root());
      return;
    }

    if (active_tab_ == "devices") {
      oneui_dali::OneUiCard dev_card(Tokens(), "Storage Share Phones (IPC)");
      for (const auto& d : model_->ListPhoneDevices()) {
        auto row = StackLayout::New();
        row.SetOrientation(StackOrientation::HORIZONTAL);
        row.SetSpacing(10.0f);
        row.SetPadding(10.0f);
        row.SetRequestedWidth(MATCH_PARENT);
        row.SetBackgroundColor(d.connected
                                   ? Col(Tokens().colors.primary_container)
                                   : Col(Tokens().colors.surface_variant));
        row.SetCornerRadius(16.0f);
        row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);

        auto tcol = StackLayout::New();
        tcol.SetOrientation(StackOrientation::VERTICAL);
        tcol.SetSpacing(2.0f);
        tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        auto t = Dali::Ui::Label::New(d.device_name.c_str());
        t.SetFontSize(Tokens().typography.body_sp + 1.0f);
        t.SetTextColor(Col(Tokens().colors.on_surface));
        tcol.Add(t);
        std::string sub = d.device_mac;
        if (d.connected && !d.mount_path.empty()) {
          sub += "  ·  Mounted: " + d.mount_path;
        }
        auto s = Dali::Ui::Label::New(sub.c_str());
        s.SetFontSize(Tokens().typography.caption_sp);
        s.SetTextColor(Col(Tokens().colors.on_surface_secondary));
        tcol.Add(s);
        row.Add(tcol);

        row.Add(
            MakePillButton(d.connected ? "Connected" : "Connect", d.connected,
                           [this, name = d.device_name, mac = d.device_mac]() {
                             model_->OpenPhoneStorage(name, mac);
                             ScheduleRefresh();
                           }));
        dev_card.AddChild(row);
      }
      main_pane_.Add(dev_card.Root());
      return;
    }

    // Photos or Albums tab: show album chips when on Albums tab.
    if (active_tab_ == "albums") {
      auto chips = StackLayout::New();
      chips.SetOrientation(StackOrientation::HORIZONTAL);
      chips.SetSpacing(6.0f);
      chips.Add(MakePillButton("All", selected_album_ == "All", [this]() {
        selected_album_ = "All";
        ScheduleRefresh();
      }));
      for (const auto& alb : model_->Albums()) {
        chips.Add(MakePillButton(alb, selected_album_ == alb, [this, alb]() {
          selected_album_ = alb;
          ScheduleRefresh();
        }));
      }
      main_pane_.Add(chips);
    }

    photo_domain::PhotoQuery q;
    if (!search_query_.empty()) q.keyword = search_query_;
    auto items = model_->Search(q);
    if (active_tab_ == "albums" && selected_album_ != "All") {
      std::vector<photo_domain::PhotoItem> filtered;
      for (auto& p : items) {
        if (p.album == selected_album_) filtered.push_back(std::move(p));
      }
      items = std::move(filtered);
    }
    if (items.empty()) {
      oneui_dali::OneUiEmptyState empty(Tokens(), "No photos",
                                        "Try clearing your search filter.");
      main_pane_.Add(empty.Root());
    } else {
      BuildPhotoGrid(items, current_id);
    }
  }

  void BuildDetailPane(const std::optional<photo_domain::PhotoItem>& cur) {
    ClearChildren(detail_pane_);
    auto hdr = Dali::Ui::Label::New("Viewer & Controls");
    hdr.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    hdr.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    detail_pane_.Add(hdr);

    if (!cur.has_value()) {
      oneui_dali::OneUiEmptyState empty(Tokens(), "No photo selected",
                                        "Select a photo card to inspect.");
      detail_pane_.Add(empty.Root());
      return;
    }

    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::VERTICAL);
    hero.SetSpacing(6.0f);
    hero.SetPadding(16.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(150.0f);
    hero.SetCornerRadius(20.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(Hex(cur->accent_hex));

    auto hero_title = Dali::Ui::Label::New(
        (cur->location.empty() ? cur->id : cur->location).c_str());
    hero_title.SetFontSize(Tokens().typography.title_sp - 2.0f);
    hero_title.SetTextColor(Hex(0xFFFFFF));
    hero.Add(hero_title);

    auto hero_note = Dali::Ui::Label::New(cur->note.c_str());
    hero_note.SetFontSize(Tokens().typography.body_sp);
    hero_note.SetTextColor(Hex(0xFFFFFF, 0.9f));
    hero.Add(hero_note);

    const bool ss = model_->IsSlideshowRunning();
    auto state_lbl = Dali::Ui::Label::New(
        ss ? "SLIDESHOW ACTIVE"
           : (cur->media_type == "video" ? "VIDEO CLIP" : "VIEWER READY"));
    state_lbl.SetFontSize(Tokens().typography.caption_sp);
    state_lbl.SetTextColor(Hex(0xFFFFFF, 0.9f));
    hero.Add(state_lbl);
    detail_pane_.Add(hero);

    auto meta =
        Dali::Ui::Label::New(("ID: " + cur->id + "  ·  Album: " + cur->album +
                              "  ·  Source: " + cur->source)
                                 .c_str());
    meta.SetFontSize(Tokens().typography.caption_sp);
    meta.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    detail_pane_.Add(meta);

    if (!cur->people.empty() || !cur->objects.empty()) {
      auto tags = Dali::Ui::Label::New(
          ("People: " + (cur->people.empty() ? "-" : JoinTags(cur->people)) +
           "  |  Objects: " +
           (cur->objects.empty() ? "-" : JoinTags(cur->objects)))
              .c_str());
      tags.SetFontSize(Tokens().typography.caption_sp);
      tags.SetTextColor(Col(Tokens().colors.on_surface));
      detail_pane_.Add(tags);
    }

    if (const auto sp = model_->LastSpecialMode(); !sp.empty()) {
      auto sp_lbl = Dali::Ui::Label::New(("Mode: " + sp).c_str());
      sp_lbl.SetFontSize(Tokens().typography.caption_sp);
      sp_lbl.SetTextColor(Col(Tokens().colors.primary));
      detail_pane_.Add(sp_lbl);
    }

    // Action buttons row.
    auto actions = StackLayout::New();
    actions.SetOrientation(StackOrientation::HORIZONTAL);
    actions.SetSpacing(6.0f);
    actions.Add(MakePillButton(ss ? "Stop Slide" : "Slideshow", ss, [this]() {
      if (model_->IsSlideshowRunning()) {
        model_->StopSlideshow();
      } else {
        std::vector<photo_domain::PhotoItem> playing;
        model_->StartSlideshow({}, playing);
      }
      ScheduleRefresh();
    }));
    actions.Add(MakePillButton("Art Mode", false, [this, id = cur->id]() {
      model_->ShowInArtMode(id);
      ScheduleRefresh();
    }));
    actions.Add(MakePillButton("AI Edit", false, [this, id = cur->id]() {
      model_->OpenInGenerativePhoto(id);
      ScheduleRefresh();
    }));
    detail_pane_.Add(actions);

    auto actions2 = StackLayout::New();
    actions2.SetOrientation(StackOrientation::HORIZONTAL);
    actions2.SetSpacing(6.0f);
    actions2.Add(MakePillButton("Delete Photo", false, [this, id = cur->id]() {
      model_->DeletePhotos({id});
      ScheduleRefresh();
    }));
    detail_pane_.Add(actions2);
  }

  void RefreshContent() {
    if (!model_ || !main_pane_ || !detail_pane_) return;
    RebuildTabs();
    const auto cur = model_->GetCurrentPhoto();
    const std::string cur_id = cur ? cur->id : "";

    BuildMainPane(cur_id);
    BuildDetailPane(cur);

    scaffold_->SetSubtitle("Source: " + model_->ActiveSource() + "  |  " +
                           std::to_string(model_->PhotoCount()) +
                           " items  |  Slideshow: " +
                           (model_->IsSlideshowRunning() ? "ON" : "OFF") +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"photo.grid",
                             "",
                             "Grid",
                             "Gallery photo thumbnail grid",
                             {24, 150, 560, 520},
                             {24, 150, 560, 520},
                             false,
                             true,
                             "Gallery",
                             "grid",
                             active_tab_,
                             ""});
    ViewRegistry().Register({"photo.viewer",
                             "",
                             "Viewer",
                             "Current photo detail viewer",
                             {600, 150, 400, 480},
                             {600, 150, 400, 480},
                             true,
                             true,
                             cur ? cur->location : "None",
                             "image",
                             cur_id,
                             ""});
    ViewRegistry().Register({"photo.search",
                             "",
                             "SearchBar",
                             "Search gallery photos",
                             {24, 96, 976, 44},
                             {24, 96, 976, 44},
                             false,
                             true,
                             "Search",
                             "searchbox",
                             search_query_,
                             ""});
  }

  std::unique_ptr<photo_domain::PhotoModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiSearchBar> search_bar_;
  StackLayout tab_bar_;
  StackLayout split_row_;
  StackLayout main_pane_;
  StackLayout detail_pane_;

  std::string active_tab_ = "photos";
  std::string selected_album_ = "All";
  std::string search_query_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  PhotoUiApp app(argc, argv);
  return app.Run();
}
