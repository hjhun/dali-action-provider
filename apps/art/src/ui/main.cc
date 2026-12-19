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
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/art_model.h"
#include "oneui_dali/components.h"
#include "provider/art_fg_provider.h"
#include "provider/art_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.art";
constexpr const char* kLogTag = "DALI_ART_UI";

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

class ArtUiApp final : public action_common::OneUiAppBase,
                       public Dali::ConnectionTracker {
 public:
  ArtUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~ArtUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<art_domain::ArtModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed ArtModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Art Store", "The Frame Gallery & Custom Matte");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(tab_bar_);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(16.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    // Left: Featured Artwork Canvas Frame
    canvas_col_ = StackLayout::New();
    canvas_col_.SetOrientation(StackOrientation::VERTICAL);
    canvas_col_.SetSpacing(12.0f);
    canvas_col_.SetRequestedWidth(MATCH_PARENT);
    canvas_col_.SetRequestedHeight(WRAP_CONTENT);
    canvas_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.1f));

    // Right: Gallery Grid / Favorites / Matte Selector
    browse_col_ = StackLayout::New();
    browse_col_.SetOrientation(StackOrientation::VERTICAL);
    browse_col_.SetSpacing(10.0f);
    browse_col_.SetRequestedWidth(MATCH_PARENT);
    browse_col_.SetRequestedHeight(WRAP_CONTENT);
    browse_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.35f));

    split_row_.Add(canvas_col_);
    split_row_.Add(browse_col_);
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
              set->Keep(std::make_unique<art_domain::ArtModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(
                  std::make_shared<art_domain::ArtViewFactory>(ViewRegistry()));
          set->Keep(std::make_unique<rpc_port::implart::stub::TizenActionArt>())
              .Listen(std::make_shared<art_domain::ArtFgFactory>(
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
               "External StateStore update detected; refreshing Art UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    ArtUiApp* self;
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
        {"gallery", "Gallery"},
        {"favorites", "Favorites"},
        {"matte", "Matte & Frame"},
    };
    for (const auto& [id, label] : tabs) {
      tab_bar_.Add(MakePill(label, active_tab_ == id, [this, id]() {
        active_tab_ = id;
        ScheduleRefresh();
      }));
    }
  }

  void BuildCanvas(const std::optional<art_domain::ArtworkItem>& cur) {
    ClearChildren(canvas_col_);
    const std::string matte = model_->ActiveMatte();
    const bool is_none_matte = matte.find("None") == 0;

    // Outer wooden/frame bezel container
    auto frame_outer = StackLayout::New();
    frame_outer.SetOrientation(StackOrientation::VERTICAL);
    frame_outer.SetPadding(is_none_matte ? 8.0f : 20.0f);
    frame_outer.SetBackgroundColor(Hex(is_none_matte ? 0x1F2937 : 0xF5F1E8));
    frame_outer.SetCornerRadius(20.0f);
    frame_outer.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    frame_outer.SetRequestedWidth(MATCH_PARENT);
    frame_outer.SetRequestedHeight(WRAP_CONTENT);
    frame_outer.SetProperty(Dali::Actor::Property::NAME, "art.featured.frame");

    auto canvas = StackLayout::New();
    canvas.SetOrientation(StackOrientation::VERTICAL);
    canvas.SetSpacing(8.0f);
    canvas.SetPadding(22.0f);
    canvas.SetRequestedWidth(MATCH_PARENT);
    canvas.SetRequestedHeight(260.0f);
    canvas.SetCornerRadius(is_none_matte ? 12.0f : 6.0f);
    canvas.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    canvas.SetBackgroundColor(Hex(cur ? cur->accent_hex : 0x2B4C7E));

    auto mode_lbl = Dali::Ui::Label::New(
        (model_->IsCustomActive() ? "CUSTOM PHOTO FRAME" : "ART MODE ACTIVE"));
    mode_lbl.SetFontSize(11.0f);
    mode_lbl.SetTextColor(Hex(0xFFFFFF, 0.85f));
    canvas.Add(mode_lbl);

    auto title_lbl =
        Dali::Ui::Label::New(cur ? cur->title.c_str() : "No artwork selected");
    title_lbl.SetFontSize(Tokens().typography.title_sp);
    title_lbl.SetTextColor(Hex(0xFFFFFF));
    canvas.Add(title_lbl);

    if (cur) {
      auto artist_lbl = Dali::Ui::Label::New(
          (cur->artist +
           (cur->year > 0 ? "  ·  " + std::to_string(cur->year) : ""))
              .c_str());
      artist_lbl.SetFontSize(Tokens().typography.body_sp + 1.0f);
      artist_lbl.SetTextColor(Hex(0xFFFFFF, 0.92f));
      canvas.Add(artist_lbl);

      auto desc_lbl = Dali::Ui::Label::New(cur->description.c_str());
      desc_lbl.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      desc_lbl.SetTextColor(Hex(0xFFFFFF, 0.82f));
      canvas.Add(desc_lbl);

      auto meta_lbl = Dali::Ui::Label::New(
          (cur->collection + "  ·  " + cur->medium + "  ·  Matte: " + matte)
              .c_str());
      meta_lbl.SetFontSize(11.0f);
      meta_lbl.SetTextColor(Hex(0xFFFFFF, 0.78f));
      canvas.Add(meta_lbl);
    }
    frame_outer.Add(canvas);
    canvas_col_.Add(frame_outer);

    if (cur) {
      auto ctrl_card =
          std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Now Displaying");
      if (!cur->music_prompt.empty()) {
        oneui_dali::OneUiListItem mp(
            Tokens(),
            {"Matching Music Prompt", cur->music_prompt, cur->music_prompt_lang,
             false, false, false, "art.music.prompt"});
        ctrl_card->AddChild(mp.Root());
      }
      auto btns = StackLayout::New();
      btns.SetOrientation(StackOrientation::HORIZONTAL);
      btns.SetSpacing(8.0f);
      btns.Add(MakePill(cur->is_favorite ? "Favorited ★" : "Add Favorite",
                        cur->is_favorite, [this, item = *cur]() {
                          if (item.is_favorite) {
                            model_->RemoveFromFavorites(item);
                          } else {
                            model_->AddToFavorites(item);
                          }
                          ScheduleRefresh();
                        }));
      btns.Add(MakePill("Next Artwork", false, [this]() {
        model_->Show(std::nullopt);
        ScheduleRefresh();
      }));
      ctrl_card->AddChild(btns);
      canvas_col_.Add(ctrl_card->Root());
    }
  }

  void BuildBrowse(const std::string& current_id) {
    ClearChildren(browse_col_);
    if (active_tab_ == "matte") {
      oneui_dali::OneUiCard matte_card(Tokens(), "Matte & Frame Options");
      const std::string active = model_->ActiveMatte();
      const std::vector<std::string> styles = {
          "Shadowbox · Warm White", "Modern · Soft Cream",
          "Flexible · Off White",   "Minimal · Pure White",
          "None · Full Bleed",
      };
      for (const auto& st : styles) {
        auto row = StackLayout::New();
        row.SetOrientation(StackOrientation::HORIZONTAL);
        row.SetSpacing(10.0f);
        row.SetPadding(10.0f);
        row.SetRequestedWidth(MATCH_PARENT);
        row.SetBackgroundColor(active == st
                                   ? Col(Tokens().colors.primary_container)
                                   : Col(Tokens().colors.surface_variant));
        row.SetCornerRadius(16.0f);
        row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        auto lbl = Dali::Ui::Label::New(st.c_str());
        lbl.SetFontSize(Tokens().typography.body_sp);
        lbl.SetTextColor(Col(Tokens().colors.on_surface));
        lbl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        row.Add(lbl);
        row.Add(MakePill(active == st ? "Active" : "Apply", active == st,
                         [this, st]() {
                           model_->SetActiveMatte(st);
                           ScheduleRefresh();
                         }));
        matte_card.AddChild(row);
      }
      browse_col_.Add(matte_card.Root());
      return;
    }

    const auto items = (active_tab_ == "favorites") ? model_->GetFavorites()
                                                    : model_->ListAll();
    if (items.empty()) {
      oneui_dali::OneUiEmptyState empty(
          Tokens(), "No artworks",
          "Add artworks to Favorites or run Art_Search.");
      browse_col_.Add(empty.Root());
      return;
    }

    auto hdr = Dali::Ui::Label::New(
        (active_tab_ == "favorites"
             ? "Favorites Collection (" + std::to_string(items.size()) + ")"
             : "Curated Gallery (" + std::to_string(items.size()) + ")")
            .c_str());
    hdr.SetFontSize(Tokens().typography.body_sp + 1.0f);
    hdr.SetTextColor(Col(Tokens().colors.on_surface));
    browse_col_.Add(hdr);

    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(10.0f);
    grid.SetRowSpacing(10.0f);
    constexpr int kCols = 2;
    for (int c = 0; c < kCols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((items.size() + kCols - 1) / kCols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(142.0f));
    }

    for (size_t i = 0; i < items.size(); ++i) {
      const auto& a = items[i];
      const bool selected = (a.id == current_id);
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(6.0f);
      card.SetPadding(10.0f);
      card.SetBackgroundColor(selected ? Col(Tokens().colors.primary_container)
                                       : Col(Tokens().colors.surface));
      card.SetCornerRadius(18.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / kCols))
                               .SetColumn(static_cast<uint32_t>(i % kCols)));

      auto thumb = StackLayout::New();
      thumb.SetOrientation(StackOrientation::HORIZONTAL);
      thumb.SetPadding(8.0f);
      thumb.SetRequestedWidth(MATCH_PARENT);
      thumb.SetRequestedHeight(66.0f);
      thumb.SetCornerRadius(10.0f);
      thumb.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      thumb.SetBackgroundColor(Hex(a.accent_hex));
      auto badge = Dali::Ui::Label::New(
          (a.is_custom ? "CUSTOM"
                       : (a.is_favorite ? "★ FAV" : a.collection.c_str())));
      badge.SetFontSize(10.0f);
      badge.SetTextColor(Hex(0xFFFFFF));
      thumb.Add(badge);
      card.Add(thumb);

      auto tbtn = Dali::Ui::TextButton::New(a.title.c_str());
      tbtn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      tbtn.SetPadding(0.0f);
      tbtn.SetHorizontalAlignment(LayoutAlignment::START);
      tbtn.SetRequestedWidth(MATCH_PARENT);
      tbtn.SetRequestedHeight(22.0f);
      tbtn.SetBackgroundColor(UiColor(0.0f, 0.0f, 0.0f, 0.0f));
      tbtn.SetTextColor(Col(Tokens().colors.on_surface));
      tbtn.ClickedSignal().Connect(
          this, [this, a](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiClick("art." + a.id);
            model_->Show(a);
            ScheduleRefresh();
          });
      card.Add(tbtn);

      auto sub = Dali::Ui::Label::New(a.artist.c_str());
      sub.SetFontSize(11.0f);
      sub.SetTextColor(Col(Tokens().colors.on_surface_secondary));
      card.Add(sub);
      grid.Add(card);
    }
    browse_col_.Add(grid);
  }

  void RefreshContent() {
    if (!model_ || !canvas_col_ || !browse_col_) return;
    RebuildTabs();
    const auto cur = model_->GetCurrent();
    BuildCanvas(cur);
    BuildBrowse(cur ? cur->id : "");

    const int favs = static_cast<int>(model_->GetFavorites().size());
    scaffold_->SetSubtitle("Current: " + (cur ? cur->title : "None") +
                           "  |  Favorites: " + std::to_string(favs) +
                           "  |  Matte: " + model_->ActiveMatte() +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"art.featured.frame",
                             "",
                             "Frame",
                             "Featured artwork display canvas with matte",
                             {24, 96, 440, 360},
                             {24, 96, 440, 360},
                             true,
                             true,
                             cur ? cur->title : "None",
                             "image",
                             cur ? cur->id : "",
                             ""});
    ViewRegistry().Register({"art.gallery.grid",
                             "",
                             "Grid",
                             "Art Store gallery and favorites grid",
                             {480, 96, 520, 500},
                             {480, 96, 520, 500},
                             false,
                             true,
                             active_tab_,
                             "grid",
                             std::to_string(favs),
                             ""});
  }

  std::unique_ptr<art_domain::ArtModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout split_row_;
  StackLayout canvas_col_;
  StackLayout browse_col_;
  std::string active_tab_ = "gallery";
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  ArtUiApp app(argc, argv);
  return app.Run();
}
