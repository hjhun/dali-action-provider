#include "oneui_dali/components.h"
#include "oneui_dali/trace_hook.h"

#include <algorithm>

#ifdef ONEUI_DALI_WITH_DALI
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>

namespace oneui_dali {
namespace {

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::LayoutAlignment;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::StackLayout;
using Dali::Ui::StackLayoutParams;
using Dali::Ui::StackOrientation;
using Dali::Ui::UiColor;
using Dali::Ui::View;
using Dali::Ui::WRAP_CONTENT;

UiColor Col(const RgbaColor& c) { return UiColor(c.r, c.g, c.b, c.a); }

}  // namespace

OneUiMeterBar::OneUiMeterBar(float ratio, const MeterPalette& palette,
                             float thickness_dp) {
  const float radius = thickness_dp / 2.0f;
  track_ = StackLayout::New();
  track_.SetOrientation(StackOrientation::HORIZONTAL);
  track_.SetRequestedWidth(MATCH_PARENT);
  track_.SetRequestedHeight(thickness_dp);
  track_.SetCornerRadius(radius);
  track_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
  track_.SetBackgroundColor(Col(palette.track));

  fill_ = StackLayout::New();
  fill_.SetRequestedWidth(0.0f);
  fill_.SetRequestedHeight(thickness_dp);
  fill_.SetCornerRadius(radius);
  fill_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
  fill_.SetBackgroundColor(Col(palette.fill));
  track_.Add(fill_);

  rest_ = StackLayout::New();
  rest_.SetRequestedWidth(0.0f);
  rest_.SetRequestedHeight(thickness_dp);
  track_.Add(rest_);

  SetRatio(ratio);
}

void OneUiMeterBar::SetRatio(float ratio) {
  ratio_ = ClampMeterRatio(ratio);
  // Weighted children split the track; a zero fill is hidden, not 1px wide.
  fill_.SetVisible(ratio_ > 0.0f);
  fill_.SetLayoutParams(StackLayoutParams::New().SetWeight(ratio_));
  rest_.SetLayoutParams(
      StackLayoutParams::New().SetWeight(std::max(0.001f, 1.0f - ratio_)));
}

OneUiCard::OneUiCard(const OneUiTokens& tokens, const std::string& header_title)
    : tokens_(tokens) {
  root_ = StackLayout::New();
  root_.SetOrientation(StackOrientation::VERTICAL);
  root_.SetSpacing(tokens.spacing.sm_dp);
  root_.SetRequestedWidth(MATCH_PARENT);
  root_.SetRequestedHeight(WRAP_CONTENT);

  if (!header_title.empty()) {
    auto header = Dali::Ui::Label::New(header_title.c_str());
    header.SetFontSize(tokens.typography.caption_sp + 1.0f);
    header.SetTextColor(Col(tokens.colors.on_surface_secondary));
    header.SetMargin(tokens.spacing.md_dp, 0.0f, tokens.spacing.xs_dp, 0.0f);
    root_.Add(header);
  }

  items_ = StackLayout::New();
  items_.SetOrientation(StackOrientation::VERTICAL);
  items_.SetSpacing(1.0f);
  items_.SetBackgroundColor(Col(tokens.colors.surface));
  items_.SetCornerRadius(tokens.radii.card_dp);
  items_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
  items_.SetPadding(tokens.spacing.md_dp, tokens.spacing.md_dp,
                    tokens.spacing.sm_dp, tokens.spacing.sm_dp);
  items_.SetRequestedWidth(MATCH_PARENT);
  items_.SetRequestedHeight(WRAP_CONTENT);
  root_.Add(items_);
}

void OneUiCard::AddChild(View child) { items_.Add(child); }

void OneUiCard::ClearItems() {
  while (items_.GetChildCount() > 0) {
    items_.Remove(items_.GetChildAt(0));
  }
}

OneUiListItem::OneUiListItem(const OneUiTokens& tokens,
                             const OneUiListItemOptions& opts)
    : tokens_(tokens) {
  auto row = StackLayout::New();
  row.SetOrientation(StackOrientation::HORIZONTAL);
  row.SetSpacing(tokens.spacing.md_dp);
  row.SetPadding(tokens.spacing.sm_dp, tokens.spacing.sm_dp,
                 tokens.spacing.sm_dp, tokens.spacing.sm_dp);
  row.SetRequestedWidth(MATCH_PARENT);
  row.SetRequestedHeight(WRAP_CONTENT);
  row.SetMinimumHeight(tokens.spacing.list_item_min_height_dp);
  if (!opts.accessibility_id.empty()) {
    row.SetProperty(Dali::Actor::Property::NAME, opts.accessibility_id.c_str());
  }

  auto text_col = StackLayout::New();
  text_col.SetOrientation(StackOrientation::VERTICAL);
  text_col.SetSpacing(2.0f);
  text_col.SetRequestedWidth(WRAP_CONTENT);
  text_col.SetRequestedHeight(WRAP_CONTENT);
  text_col.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

  title_label_ = Dali::Ui::Label::New(opts.title.c_str());
  title_label_.SetFontSize(tokens.typography.body_sp + 1.0f);
  title_label_.SetTextColor(Col(tokens.colors.on_surface));
  text_col.Add(title_label_);

  subtitle_label_ = Dali::Ui::Label::New(opts.subtitle.c_str());
  subtitle_label_.SetFontSize(tokens.typography.caption_sp + 1.0f);
  subtitle_label_.SetTextColor(Col(tokens.colors.on_surface_secondary));
  if (opts.subtitle.empty()) {
    subtitle_label_.SetVisible(false);
  }
  text_col.Add(subtitle_label_);

  row.Add(text_col);

  value_label_ = Dali::Ui::Label::New(opts.value_text.c_str());
  value_label_.SetFontSize(tokens.typography.caption_sp + 1.0f);
  value_label_.SetTextColor(Col(tokens.colors.primary));
  if (opts.value_text.empty()) {
    value_label_.SetVisible(false);
  }
  row.Add(value_label_);

  if (opts.with_switch) {
    trace_target_ =
        opts.accessibility_id.empty() ? opts.title : opts.accessibility_id;
    toggle_ = Dali::Ui::Switch::New();
    toggle_.SetSelected(opts.switch_checked);
    row.Add(toggle_);
  } else if (opts.with_chevron) {
    auto chevron = Dali::Ui::Label::New(">");
    chevron.SetFontSize(tokens.typography.headline_sp);
    chevron.SetTextColor(Col(tokens.colors.on_surface_secondary));
    row.Add(chevron);
  }

  root_ = row;
}

void OneUiListItem::SetSubtitle(const std::string& text) {
  subtitle_label_.SetText(text.c_str());
  subtitle_label_.SetVisible(!text.empty());
}

void OneUiListItem::SetValueText(const std::string& text) {
  value_label_.SetText(text.c_str());
  value_label_.SetVisible(!text.empty());
}

void OneUiListItem::SetSwitchChecked(bool checked) {
  if (toggle_) {
    toggle_.SetSelected(checked);
  }
}

void OneUiListItem::BindToggleTrace(Dali::ConnectionTrackerInterface* tracker) {
  if (!toggle_ || tracker == nullptr) {
    return;
  }
  const std::string target = trace_target_;
  toggle_.SelectionChangedSignal().Connect(
      tracker, [target](Dali::Ui::View, bool selected, Dali::Ui::InputEvent) {
        EmitUiTrace("ui_switch_toggled", target, "ok",
                    selected ? "selected=true" : "selected=false");
      });
}

OneUiSearchBar::OneUiSearchBar(const OneUiTokens& tokens,
                               const std::string& placeholder) {
  auto box = StackLayout::New();
  box.SetOrientation(StackOrientation::HORIZONTAL);
  box.SetBackgroundColor(Col(tokens.colors.surface_variant));
  box.SetCornerRadius(tokens.radii.input_dp);
  box.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
  box.SetPadding(tokens.spacing.md_dp, tokens.spacing.md_dp,
                 tokens.spacing.sm_dp, tokens.spacing.sm_dp);
  box.SetRequestedWidth(MATCH_PARENT);
  box.SetRequestedHeight(44.0f);

  field_ = Dali::Ui::InputField::New();
  field_.SetPlaceholder(placeholder.c_str());
  field_.SetTextColor(Col(tokens.colors.on_surface));
  field_.SetRequestedWidth(MATCH_PARENT);
  field_.SetRequestedHeight(WRAP_CONTENT);
  field_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
  box.Add(field_);
  root_ = box;
}

std::string OneUiSearchBar::Text() const {
  return field_ ? std::string(field_.GetText().CStr()) : std::string();
}

OneUiEmptyState::OneUiEmptyState(const OneUiTokens& tokens,
                                 const std::string& title,
                                 const std::string& subtitle) {
  root_ = StackLayout::New();
  root_.SetOrientation(StackOrientation::VERTICAL);
  root_.SetSpacing(tokens.spacing.sm_dp);
  root_.SetPadding(tokens.spacing.lg_dp);
  root_.SetRequestedWidth(MATCH_PARENT);
  root_.SetRequestedHeight(WRAP_CONTENT);

  auto t = Dali::Ui::Label::New(title.c_str());
  t.SetFontSize(tokens.typography.headline_sp);
  t.SetTextColor(Col(tokens.colors.on_surface));
  t.SetHorizontalTextAlignment(Dali::Ui::Text::Alignment::CENTER);
  root_.Add(t);

  auto s = Dali::Ui::Label::New(subtitle.c_str());
  s.SetFontSize(tokens.typography.body_sp);
  s.SetTextColor(Col(tokens.colors.on_surface_secondary));
  s.SetHorizontalTextAlignment(Dali::Ui::Text::Alignment::CENTER);
  root_.Add(s);
}

OneUiScaffold::OneUiScaffold(const OneUiTokens& tokens,
                             const std::string& title,
                             const std::string& subtitle)
    : tokens_(tokens) {
  root_ = StackLayout::New();
  root_.SetOrientation(StackOrientation::VERTICAL);
  root_.SetBackgroundColor(Col(tokens.colors.background));
  root_.SetRequestedWidth(MATCH_PARENT);
  root_.SetRequestedHeight(MATCH_PARENT);

  header_ = StackLayout::New();
  header_.SetOrientation(StackOrientation::VERTICAL);
  header_.SetSpacing(tokens.spacing.xs_dp);
  header_.SetPadding(tokens.spacing.lg_dp, tokens.spacing.lg_dp,
                     tokens.spacing.md_dp, tokens.spacing.sm_dp);
  header_.SetRequestedWidth(MATCH_PARENT);
  header_.SetRequestedHeight(WRAP_CONTENT);

  title_label_ = Dali::Ui::Label::New(title.c_str());
  title_label_.SetFontSize(tokens.typography.title_sp);
  title_label_.SetTextColor(Col(tokens.colors.on_background));
  header_.Add(title_label_);

  subtitle_label_ = Dali::Ui::Label::New(subtitle.c_str());
  subtitle_label_.SetFontSize(tokens.typography.caption_sp + 1.0f);
  subtitle_label_.SetTextColor(Col(tokens.colors.on_surface_secondary));
  if (subtitle.empty()) {
    subtitle_label_.SetVisible(false);
  }
  header_.Add(subtitle_label_);

  status_label_ = Dali::Ui::Label::New("");
  status_label_.SetFontSize(tokens.typography.caption_sp);
  status_label_.SetTextColor(Col(tokens.colors.primary));
  status_label_.SetVisible(false);
  header_.Add(status_label_);

  action_bar_ = StackLayout::New();
  action_bar_.SetOrientation(StackOrientation::HORIZONTAL);
  action_bar_.SetSpacing(tokens.spacing.sm_dp);
  action_bar_.SetMargin(0.0f, 0.0f, tokens.spacing.xs_dp, 0.0f);
  action_bar_.SetRequestedWidth(WRAP_CONTENT);
  action_bar_.SetRequestedHeight(WRAP_CONTENT);
  header_.Add(action_bar_);

  root_.Add(header_);

  body_row_ = StackLayout::New();
  body_row_.SetOrientation(StackOrientation::HORIZONTAL);
  body_row_.SetSpacing(tokens.spacing.md_dp);
  body_row_.SetRequestedWidth(MATCH_PARENT);
  body_row_.SetRequestedHeight(WRAP_CONTENT);
  body_row_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

  nav_container_ = StackLayout::New();
  nav_container_.SetOrientation(StackOrientation::VERTICAL);
  nav_container_.SetSpacing(tokens.spacing.xs_dp);
  nav_container_.SetBackgroundColor(Col(tokens.colors.surface));
  nav_container_.SetCornerRadius(tokens.radii.card_dp);
  nav_container_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
  nav_container_.SetPadding(tokens.spacing.sm_dp);
  nav_container_.SetRequestedWidth(0.0f);
  nav_container_.SetPadding(0.0f);
  nav_container_.SetRequestedHeight(MATCH_PARENT);
  nav_container_.SetVisible(false);
  body_row_.SetSpacing(0.0f);
  body_row_.Add(nav_container_);

  scroll_view_ = Dali::Ui::ScrollView::New();
  scroll_view_.SetRequestedWidth(MATCH_PARENT);
  scroll_view_.SetRequestedHeight(MATCH_PARENT);
  scroll_view_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

  content_ = StackLayout::New();
  content_.SetOrientation(StackOrientation::VERTICAL);
  content_.SetSpacing(tokens.spacing.md_dp);
  content_.SetRequestedWidth(MATCH_PARENT);
  content_.SetRequestedHeight(WRAP_CONTENT);
  scroll_view_.Add(content_);
  body_row_.Add(scroll_view_);

  root_.Add(body_row_);
}

void OneUiScaffold::SetTitle(const std::string& title) {
  title_label_.SetText(title.c_str());
}

void OneUiScaffold::SetSubtitle(const std::string& subtitle) {
  subtitle_label_.SetText(subtitle.c_str());
  subtitle_label_.SetVisible(!subtitle.empty());
}

void OneUiScaffold::SetStatusText(const std::string& status) {
  status_label_.SetText(status.c_str());
  status_label_.SetVisible(!status.empty());
}

void OneUiScaffold::AddActionControl(View control) { action_bar_.Add(control); }

void OneUiScaffold::ApplyMetrics(const ResponsiveMetrics& metrics) {
  const float pad = metrics.horizontal_padding_dp;
  header_.SetPadding(pad, pad, tokens_.spacing.md_dp, tokens_.spacing.sm_dp);
  body_row_.SetPadding(pad, pad, 0.0f, tokens_.spacing.md_dp);
  content_.SetSpacing(metrics.card_gap_dp);

  const bool has_nav = nav_container_.GetChildCount() > 0;
  if (has_nav && metrics.navigation == NavigationMode::kSideNav) {
    nav_container_.SetPadding(tokens_.spacing.sm_dp);
    nav_container_.SetRequestedWidth(tokens_.spacing.side_nav_width_dp);
    nav_container_.SetVisible(true);
    body_row_.SetSpacing(tokens_.spacing.md_dp);
  } else if (has_nav && metrics.navigation == NavigationMode::kNavRail) {
    nav_container_.SetPadding(tokens_.spacing.sm_dp);
    nav_container_.SetRequestedWidth(tokens_.spacing.nav_rail_width_dp);
    nav_container_.SetVisible(true);
    body_row_.SetSpacing(tokens_.spacing.md_dp);
  } else {
    nav_container_.SetPadding(0.0f);
    nav_container_.SetRequestedWidth(0.0f);
    nav_container_.SetVisible(false);
    body_row_.SetSpacing(0.0f);
  }
}

void OneUiScaffold::BindWindowResize(
    Dali::Window window,
    std::function<void(const ResponsiveMetrics&)> on_resize) {
  const auto rect = window.GetPositionSize();
  const auto dpi = window.GetDpi();
  auto emit_resize = [](const ResponsiveMetrics& m) {
    const std::string bp =
        m.breakpoint == Breakpoint::kCompact
            ? "compact"
            : (m.breakpoint == Breakpoint::kMedium ? "medium" : "expanded");
    EmitUiTrace("ui_resized", "window", "ok",
                std::to_string(m.width_px) + "x" + std::to_string(m.height_px) +
                    "_" + bp);
  };

  tracker_.Update(rect.width, rect.height, static_cast<float>(dpi.GetWidth()));
  ApplyMetrics(tracker_.Current());
  emit_resize(tracker_.Current());
  if (on_resize) {
    on_resize(tracker_.Current());
  }

  tracker_.SetOnChanged(
      [this, on_resize, emit_resize](const ResponsiveMetrics& m) {
        ApplyMetrics(m);
        emit_resize(m);
        if (on_resize) {
          on_resize(m);
        }
      });

  window.ResizedSignal().Connect(
      this, [this](Dali::Window, Dali::Window::WindowSize new_size) {
        tracker_.Update(new_size.GetWidth(), new_size.GetHeight());
      });
}

}  // namespace oneui_dali
#endif  // ONEUI_DALI_WITH_DALI
