#include "oneui_dali/style_sheet.h"

#ifdef ONEUI_DALI_WITH_DALI
#include <dali-ui-components/public-api/styles/alert-dialog-style.h>
#include <dali-ui-components/public-api/styles/chart-view-style.h>
#include <dali-ui-components/public-api/styles/check-box-style.h>
#include <dali-ui-components/public-api/styles/dialog-style.h>
#include <dali-ui-components/public-api/styles/icon-button-style.h>
#include <dali-ui-components/public-api/styles/progress-bar-style.h>
#include <dali-ui-components/public-api/styles/radio-button-style.h>
#include <dali-ui-components/public-api/styles/switch-style.h>
#include <dali-ui-components/public-api/styles/text-button-style.h>
#include <dali-ui-components/public-api/styles/toast-style.h>
#endif

namespace oneui_dali {
namespace {

OneUiTokens& MutableActiveTokens() {
  static OneUiTokens tokens = OneUiTokens::Light();
  return tokens;
}

#ifdef ONEUI_DALI_WITH_DALI
using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::Insets;
using Dali::Ui::UiColor;
using Dali::Ui::UiStyle;
using Dali::Vector4;

UiColor ToUiColor(const RgbaColor& c) { return UiColor(c.r, c.g, c.b, c.a); }

Vector4 UniformRadius(float r) { return Vector4(r, r, r, r); }

UiStyle CreateTextButtonStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::TextButtonStyle::DefaultPreset()
      .Configure()
      .SetCornerRadius(t.radii.button_dp)
      .SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE)
      .SetPadding(20.0f, 10.0f)
      .SetBackgroundColor(ToUiColor(t.colors.primary))
      .SetTextColor(ToUiColor(t.colors.on_primary))
      .SetFontSize(t.typography.body_sp)
      .Build();
}

UiStyle CreateIconButtonStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::IconButtonStyle::DefaultPreset()
      .Configure()
      .SetIconColor(ToUiColor(t.colors.on_surface))
      .SetPadding(Insets(t.spacing.sm_dp, t.spacing.sm_dp, t.spacing.sm_dp,
                         t.spacing.sm_dp))
      .Build();
}

UiStyle CreateSwitchStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::SwitchStyle::DefaultPreset()
      .Configure()
      .SetTrackColors(ToUiColor(t.colors.switch_track_off),
                      ToUiColor(t.colors.primary))
      .SetThumbColor(ToUiColor(t.colors.switch_thumb))
      .Build();
}

UiStyle CreateCheckBoxStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::CheckBoxStyle::DefaultPreset()
      .Configure()
      .SetIconColor(ToUiColor(t.colors.outline))
      .SetSelectedIconColor(ToUiColor(t.colors.primary))
      .SetTextColor(ToUiColor(t.colors.on_surface))
      .SetFontSize(t.typography.body_sp)
      .Build();
}

UiStyle CreateRadioButtonStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::RadioButtonStyle::DefaultPreset()
      .Configure()
      .SetIconColor(ToUiColor(t.colors.outline))
      .SetSelectedIconColor(ToUiColor(t.colors.primary))
      .Build();
}

UiStyle CreateProgressBarStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::ProgressBarStyle::DefaultPreset()
      .Configure()
      .SetTrackColor(ToUiColor(t.colors.surface_variant))
      .SetTrailColor(ToUiColor(t.colors.primary))
      .SetDividerColor(ToUiColor(t.colors.outline))
      .SetTrackThickness(6.0f)
      .Build();
}

UiStyle CreateDialogStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::DialogStyle::DefaultPreset()
      .Configure()
      .SetBackgroundColor(ToUiColor(t.colors.surface))
      .SetCornerRadius(UniformRadius(t.radii.dialog_dp))
      .SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE)
      .SetPadding(Insets(t.spacing.lg_dp, t.spacing.lg_dp, t.spacing.lg_dp,
                         t.spacing.lg_dp))
      .SetSpacing(t.spacing.md_dp)
      .Build();
}

UiStyle CreateAlertDialogStyle() {
  const auto& t = ActiveTokens();
  auto dialog_style =
      Dali::Ui::DialogStyle::StaticDownCast(CreateDialogStyle());
  auto action_btn =
      Dali::Ui::TextButtonStyle::StaticDownCast(CreateTextButtonStyle());
  return Dali::Ui::AlertDialogStyle::DefaultPreset()
      .Configure()
      .SetDialogStyle(dialog_style)
      .SetTitleTextColor(ToUiColor(t.colors.on_surface))
      .SetTitleFontSize(t.typography.headline_sp)
      .SetMessageTextColor(ToUiColor(t.colors.on_surface_secondary))
      .SetMessageFontSize(t.typography.body_sp)
      .SetActionButtonStyle(action_btn)
      .Build();
}

UiStyle CreateToastStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::ToastStyle::DefaultPreset()
      .Configure()
      .SetBackgroundColor(ToUiColor(t.colors.toast_background))
      .SetTextColor(ToUiColor(t.colors.toast_text))
      .SetCornerRadius(UniformRadius(t.radii.toast_dp))
      .SetPadding(Insets(t.spacing.md_dp, t.spacing.md_dp, 12.0f, 12.0f))
      .Build();
}

UiStyle CreateChartViewStyle() {
  const auto& t = ActiveTokens();
  return Dali::Ui::ChartViewStyle::DefaultPreset()
      .Configure()
      .SetBackgroundColor(ToUiColor(t.colors.surface))
      .SetPadding(t.spacing.md_dp)
      .Build();
}
#endif  // ONEUI_DALI_WITH_DALI

}  // namespace

const OneUiTokens& ActiveTokens() { return MutableActiveTokens(); }

void SetActiveTheme(OneUiTheme theme) {
  MutableActiveTokens() = OneUiTokens::ForTheme(theme);
}

#ifdef ONEUI_DALI_WITH_DALI
void ApplyOneUiStyleSheet(Dali::Ui::Components::UiConfig& config,
                          OneUiTheme theme) {
  SetActiveTheme(theme);
  auto sheet = config.StyleSheet();
  sheet.SetStyle(Dali::Ui::TextButtonStyle::DefaultKey(),
                 &CreateTextButtonStyle);
  sheet.SetStyle(Dali::Ui::IconButtonStyle::DefaultKey(),
                 &CreateIconButtonStyle);
  sheet.SetStyle(Dali::Ui::SwitchStyle::DefaultKey(), &CreateSwitchStyle);
  sheet.SetStyle(Dali::Ui::CheckBoxStyle::DefaultKey(), &CreateCheckBoxStyle);
  sheet.SetStyle(Dali::Ui::RadioButtonStyle::DefaultKey(),
                 &CreateRadioButtonStyle);
  sheet.SetStyle(Dali::Ui::ProgressBarStyle::DefaultKey(),
                 &CreateProgressBarStyle);
  sheet.SetStyle(Dali::Ui::DialogStyle::DefaultKey(), &CreateDialogStyle);
  sheet.SetStyle(Dali::Ui::AlertDialogStyle::DefaultKey(),
                 &CreateAlertDialogStyle);
  sheet.SetStyle(Dali::Ui::ToastStyle::DefaultKey(), &CreateToastStyle);
  sheet.SetStyle(Dali::Ui::ChartViewStyle::DefaultKey(), &CreateChartViewStyle);

  const auto& t = ActiveTokens();
  config.SetDefaultTextColor(
      Vector4(t.colors.on_background.r, t.colors.on_background.g,
              t.colors.on_background.b, t.colors.on_background.a));
  config.SetDefaultFontSize(t.typography.body_sp);
  config.SetDefaultFocusIndicatorEnabled(true);
}
#endif

}  // namespace oneui_dali
