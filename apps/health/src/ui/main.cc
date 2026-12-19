#include <dali-ui-components/public-api/chart/bar-series.h>
#include <dali-ui-components/public-api/chart/chart-axis.h>
#include <dali-ui-components/public-api/chart/chart-view.h>
#include <dali-ui-components/public-api/chart/line-series.h>
#include <dali-ui-components/public-api/progress-bar.h>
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
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/health_model.h"
#include "oneui_dali/components.h"
#include "provider/health_fg_provider.h"
#include "provider/health_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.health";
constexpr const char* kLogTag = "DALI_HEALTH_UI";

using Dali::Ui::BarSeries;
using Dali::Ui::ChartAxis;
using Dali::Ui::ChartView;
using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::LayoutAlignment;
using Dali::Ui::LineSeries;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::ProgressBar;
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

class HealthUiApp final : public action_common::OneUiAppBase,
                          public Dali::ConnectionTracker {
 public:
  HealthUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~HealthUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<health_domain::HealthModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed HealthModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Health", "Daily Activity & Workout Coach");

    // 1. KPI Summary Strip
    kpi_row_ = StackLayout::New();
    kpi_row_.SetOrientation(StackOrientation::HORIZONTAL);
    kpi_row_.SetSpacing(12.0f);
    kpi_row_.SetRequestedWidth(MATCH_PARENT);
    kpi_row_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(kpi_row_);

    // 2. Charts Row (Steps Bar Chart + Heart Rate Line Chart via ChartView!)
    charts_row_ = StackLayout::New();
    charts_row_.SetOrientation(StackOrientation::HORIZONTAL);
    charts_row_.SetSpacing(14.0f);
    charts_row_.SetRequestedWidth(MATCH_PARENT);
    charts_row_.SetRequestedHeight(WRAP_CONTENT);

    // Steps Bar Chart card
    auto steps_card = StackLayout::New();
    steps_card.SetOrientation(StackOrientation::VERTICAL);
    steps_card.SetSpacing(6.0f);
    steps_card.SetBackgroundColor(Col(Tokens().colors.surface));
    steps_card.SetCornerRadius(Tokens().radii.card_dp);
    steps_card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    steps_card.SetPadding(16.0f);
    steps_card.SetRequestedWidth(MATCH_PARENT);
    steps_card.SetRequestedHeight(WRAP_CONTENT);
    steps_card.SetLayoutParams(StackLayoutParams::New().SetWeight(1.15f));

    auto steps_hdr = Dali::Ui::Label::New("Weekly Steps (Goal: 10,000)");
    steps_hdr.SetFontSize(Tokens().typography.body_sp);
    steps_hdr.SetTextColor(Col(Tokens().colors.on_surface));
    steps_card.Add(steps_hdr);

    steps_chart_ =
        ChartView::New(ChartView::Type::BAR, Dali::Vector2(500, 220));
    steps_chart_.SetRequestedWidth(MATCH_PARENT);
    steps_chart_.SetRequestedHeight(220.0f);
    steps_chart_.SetProperty(Dali::Actor::Property::NAME, "health.chart.steps");
    steps_card.Add(steps_chart_);
    charts_row_.Add(steps_card);

    // Heart Rate Line Chart card
    auto hr_card = StackLayout::New();
    hr_card.SetOrientation(StackOrientation::VERTICAL);
    hr_card.SetSpacing(6.0f);
    hr_card.SetBackgroundColor(Col(Tokens().colors.surface));
    hr_card.SetCornerRadius(Tokens().radii.card_dp);
    hr_card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hr_card.SetPadding(16.0f);
    hr_card.SetRequestedWidth(MATCH_PARENT);
    hr_card.SetRequestedHeight(WRAP_CONTENT);
    hr_card.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    auto hr_hdr = Dali::Ui::Label::New("Heart Rate Trend (bpm)");
    hr_hdr.SetFontSize(Tokens().typography.body_sp);
    hr_hdr.SetTextColor(Col(Tokens().colors.on_surface));
    hr_card.Add(hr_hdr);

    hr_chart_ = ChartView::New(ChartView::Type::LINE, Dali::Vector2(420, 220));
    hr_chart_.SetRequestedWidth(MATCH_PARENT);
    hr_chart_.SetRequestedHeight(220.0f);
    hr_chart_.SetProperty(Dali::Actor::Property::NAME, "health.chart.hr");
    hr_card.Add(hr_chart_);
    charts_row_.Add(hr_card);

    scaffold_->Content().Add(charts_row_);

    // 3. Active Workout Session Card
    workout_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Workout Session");
    scaffold_->Content().Add(workout_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          const bool compact =
              (m.breakpoint == oneui_dali::Breakpoint::kCompact);
          charts_row_.SetOrientation(compact ? StackOrientation::VERTICAL
                                             : StackOrientation::HORIZONTAL);
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<health_domain::HealthModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<health_domain::HealthViewFactory>(
              ViewRegistry()));
      set->Keep(
             std::make_unique<rpc_port::implhealth::stub::TizenActionHealth>())
          .Listen(std::make_shared<health_domain::HealthFgFactory>(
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
               "External StateStore update detected; refreshing Health UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    HealthUiApp* self;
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
                                      UiColor active_bg,
                                      std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(14.0f, 14.0f, 8.0f, 8.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? active_bg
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

  Dali::Ui::View MakeKpiTile(const std::string& label, const std::string& value,
                             const std::string& sub, UiColor accent,
                             float progress) {
    auto tile = StackLayout::New();
    tile.SetOrientation(StackOrientation::VERTICAL);
    tile.SetSpacing(4.0f);
    tile.SetPadding(14.0f);
    tile.SetBackgroundColor(Col(Tokens().colors.surface));
    tile.SetCornerRadius(20.0f);
    tile.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    tile.SetRequestedWidth(MATCH_PARENT);
    tile.SetRequestedHeight(WRAP_CONTENT);
    tile.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    auto lbl = Dali::Ui::Label::New(label.c_str());
    lbl.SetFontSize(Tokens().typography.caption_sp);
    lbl.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    tile.Add(lbl);

    auto val = Dali::Ui::Label::New(value.c_str());
    val.SetFontSize(Tokens().typography.title_sp);
    val.SetTextColor(accent);
    tile.Add(val);

    auto s = Dali::Ui::Label::New(sub.c_str());
    s.SetFontSize(11.0f);
    s.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    tile.Add(s);

    auto bar = ProgressBar::New(0.0f, 1.0f);
    bar.SetValue(progress);
    bar.SetTrackThickness(6.0f);
    bar.SetTrackColor(Col(Tokens().colors.surface_variant));
    bar.SetTrailColor(accent);
    bar.SetRequestedWidth(MATCH_PARENT);
    bar.SetRequestedHeight(10.0f);
    tile.Add(bar);

    return tile;
  }

  void PopulateCharts(const std::vector<health_domain::DailyPoint>& history) {
    Dali::Vector<Dali::String> labels;
    Dali::Vector<float> steps_vals;
    Dali::Vector<float> cal_vals;
    Dali::Vector<float> hr_vals;
    for (const auto& pt : history) {
      labels.PushBack(pt.day.c_str());
      steps_vals.PushBack(static_cast<float>(pt.steps));
      cal_vals.PushBack(static_cast<float>(pt.calories * 15));
      hr_vals.PushBack(static_cast<float>(pt.heart_rate));
    }

    steps_chart_.RemoveAllSeries();
    ChartAxis sx = ChartAxis::New();
    sx.SetLabels(labels);
    sx.SetShowGridLinesEnabled(false);
    steps_chart_.SetXAxis(sx);

    ChartAxis sy = ChartAxis::New();
    sy.SetMinimumLimit(0.0f);
    sy.SetMaximumLimit(13000.0f);
    sy.SetShowGridLinesEnabled(true);
    steps_chart_.SetYAxis(sy);

    BarSeries bar_steps = BarSeries::New();
    bar_steps.SetName("Steps");
    bar_steps.SetColor(Dali::Vector4(0.114f, 0.604f, 0.333f, 1.0f));
    bar_steps.SetCornerRadius(6.0f);
    bar_steps.SetBarGroupWidth(0.65f);
    bar_steps.SetDataLabelsVisible(true);
    bar_steps.SetDataLabelFormat("%.0f");
    bar_steps.SetValues(steps_vals);
    steps_chart_.AddSeries(bar_steps);

    hr_chart_.RemoveAllSeries();
    ChartAxis hx = ChartAxis::New();
    hx.SetLabels(labels);
    hx.SetShowGridLinesEnabled(false);
    hr_chart_.SetXAxis(hx);

    ChartAxis hy = ChartAxis::New();
    hy.SetMinimumLimit(55.0f);
    hy.SetMaximumLimit(90.0f);
    hy.SetShowGridLinesEnabled(true);
    hr_chart_.SetYAxis(hy);

    LineSeries line_hr = LineSeries::New();
    line_hr.SetName("Heart Rate");
    line_hr.SetColor(Dali::Vector4(0.859f, 0.200f, 0.165f, 1.0f));
    line_hr.SetLineWidth(3.0f);
    line_hr.SetSmoothness(0.4f);
    line_hr.SetFillEnabled(true);
    line_hr.SetFillColor(Dali::Vector4(0.859f, 0.200f, 0.165f, 0.16f));
    line_hr.SetMarkersVisible(true);
    line_hr.SetMarkerRadius(4.5f);
    line_hr.SetValues(hr_vals);
    hr_chart_.AddSeries(line_hr);
  }

  void RefreshContent() {
    if (!model_ || !workout_card_ || !kpi_row_) return;
    const auto sum = model_->GetSummary();
    const auto active = model_->ActiveWorkout();

    ClearChildren(kpi_row_);
    kpi_row_.Add(MakeKpiTile("Steps", std::to_string(sum.steps), "Goal 10,000",
                             Hex(0x1D9A55),
                             std::min(1.0f, sum.steps / 10000.0f)));
    kpi_row_.Add(MakeKpiTile(
        "Active Calories", std::to_string(sum.active_calories) + " kcal",
        std::to_string(sum.active_minutes) + " active min", Hex(0xF59E0B),
        std::min(1.0f, sum.active_calories / 600.0f)));
    kpi_row_.Add(MakeKpiTile("Heart Rate",
                             std::to_string(sum.heart_rate.current) + " bpm",
                             "Range " + std::to_string(sum.heart_rate.min) +
                                 "-" + std::to_string(sum.heart_rate.max),
                             Hex(0xDB332A), 0.58f));
    kpi_row_.Add(
        MakeKpiTile("Sleep & Streak", std::to_string(sum.sleep.score) + " pts",
                    std::to_string(sum.exercise_streak_days) + "-day streak",
                    Hex(0x0381FE), sum.sleep.score / 100.0f));

    PopulateCharts(model_->WeeklyHistory());

    workout_card_->ClearItems();
    if (active.has_value()) {
      auto row = StackLayout::New();
      row.SetOrientation(StackOrientation::HORIZONTAL);
      row.SetSpacing(12.0f);
      row.SetPadding(14.0f);
      row.SetRequestedWidth(MATCH_PARENT);
      row.SetBackgroundColor(Hex(0xE1F0FF));
      row.SetCornerRadius(18.0f);
      row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      row.SetProperty(Dali::Actor::Property::NAME, "health.workout.active");

      auto tcol = StackLayout::New();
      tcol.SetOrientation(StackOrientation::VERTICAL);
      tcol.SetSpacing(2.0f);
      tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      auto t = Dali::Ui::Label::New(
          ("ACTIVE: " + active->title + " (" + active->type + ")").c_str());
      t.SetFontSize(Tokens().typography.headline_sp - 1.0f);
      t.SetTextColor(Hex(0x0381FE));
      tcol.Add(t);
      auto sub = Dali::Ui::Label::New(
          (std::to_string(active->duration_minutes) + " min  ·  ~" +
           std::to_string(active->estimated_calories) + " kcal  ·  " +
           active->difficulty)
              .c_str());
      sub.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      sub.SetTextColor(Col(Tokens().colors.on_surface));
      tcol.Add(sub);
      row.Add(tcol);

      row.Add(MakePillButton("Stop Workout", true, Hex(0xDB332A), [this]() {
        model_->StopWorkout();
        ScheduleRefresh();
      }));
      workout_card_->AddChild(row);
    } else {
      for (const auto& preset : model_->Presets()) {
        auto row = StackLayout::New();
        row.SetOrientation(StackOrientation::HORIZONTAL);
        row.SetSpacing(10.0f);
        row.SetPadding(10.0f);
        row.SetRequestedWidth(MATCH_PARENT);

        auto tcol = StackLayout::New();
        tcol.SetOrientation(StackOrientation::VERTICAL);
        tcol.SetSpacing(2.0f);
        tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        auto t = Dali::Ui::Label::New(preset.title.c_str());
        t.SetFontSize(Tokens().typography.body_sp + 1.0f);
        t.SetTextColor(Col(Tokens().colors.on_surface));
        tcol.Add(t);
        auto sub = Dali::Ui::Label::New(
            (preset.type + "  ·  " + std::to_string(preset.duration_minutes) +
             " min  ·  ~" + std::to_string(preset.estimated_calories) +
             " kcal  ·  " + preset.difficulty)
                .c_str());
        sub.SetFontSize(Tokens().typography.caption_sp);
        sub.SetTextColor(Col(Tokens().colors.on_surface_secondary));
        tcol.Add(sub);
        row.Add(tcol);

        row.Add(MakePillButton("Start", true, Hex(0x1D9A55), [this, preset]() {
          model_->StartWorkout(preset);
          ScheduleRefresh();
        }));
        workout_card_->AddChild(row);
      }
    }

    scaffold_->SetSubtitle(
        sum.date + "  |  " +
        (active ? ("Active: " + active->title) : "Ready to train") +
        "  |  Completed: " + std::to_string(model_->CompletedWorkoutsCount()) +
        "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"health.chart.steps",
                             "",
                             "ChartView",
                             "Weekly steps bar chart",
                             {24, 210, 500, 240},
                             {24, 210, 500, 240},
                             false,
                             true,
                             "Weekly Steps",
                             "chart",
                             std::to_string(sum.steps),
                             ""});
    ViewRegistry().Register({"health.chart.hr",
                             "",
                             "ChartView",
                             "Heart rate trend line chart",
                             {540, 210, 440, 240},
                             {540, 210, 440, 240},
                             false,
                             true,
                             "Heart Rate",
                             "chart",
                             std::to_string(sum.heart_rate.current) + " bpm",
                             ""});
    ViewRegistry().Register({"health.workout.card",
                             "",
                             "Card",
                             "Active or preset workout session controls",
                             {24, 470, 960, 220},
                             {24, 470, 960, 220},
                             true,
                             true,
                             active ? active->title : "Idle",
                             "region",
                             active ? "active" : "idle",
                             ""});
  }

  std::unique_ptr<health_domain::HealthModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout kpi_row_;
  StackLayout charts_row_;
  ChartView steps_chart_;
  ChartView hr_chart_;
  std::unique_ptr<oneui_dali::OneUiCard> workout_card_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  HealthUiApp app(argc, argv);
  return app.Run();
}
