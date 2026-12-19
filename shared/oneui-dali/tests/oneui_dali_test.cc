#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "oneui_dali/responsive.h"
#include "oneui_dali/tokens.h"
#include "oneui_dali/trace_hook.h"

namespace oneui_dali {
namespace {

TEST(OneUiTokensTest, LightAndDarkRadiiAndGrid) {
  const auto light = OneUiTokens::Light();
  const auto dark = OneUiTokens::Dark();
  EXPECT_EQ(light.theme, OneUiTheme::kLight);
  EXPECT_EQ(dark.theme, OneUiTheme::kDark);
  EXPECT_FLOAT_EQ(light.radii.card_dp, 24.0f);
  EXPECT_FLOAT_EQ(light.radii.button_dp, 20.0f);
  EXPECT_FLOAT_EQ(light.radii.dialog_dp, 28.0f);
  EXPECT_FLOAT_EQ(light.spacing.unit_dp, 8.0f);
  EXPECT_GT(light.colors.background.r, dark.colors.background.r);
  EXPECT_LT(light.colors.on_background.r, dark.colors.on_background.r);
}

TEST(OneUiStringsTest, EnglishDefaultAndKoreanTag) {
  OneUiStrings strings;
  EXPECT_EQ(strings.Ok(), "OK");
  EXPECT_EQ(strings.Connected(), "Connected");
  strings.SetLocaleFromTag("ko_KR.UTF-8");
  EXPECT_EQ(strings.Locale(), OneUiLocale::kKoKr);
  EXPECT_EQ(strings.Ok(), "확인");
  EXPECT_EQ(strings.Connected(), "연결됨");
  EXPECT_EQ(strings.Lookup("custom", "Fallback", ""), "Fallback");
  strings.SetLocaleFromTag("en_US");
  EXPECT_EQ(strings.Cancel(), "Cancel");
}

TEST(OneUiStringsTest, RuntimeSwitchRoundTripsEveryBuiltInKey) {
  OneUiStrings strings;
  const auto snapshot = [&] {
    return std::vector<std::string>{std::string(strings.SearchPlaceholder()),
                                    std::string(strings.EmptyTitle()),
                                    std::string(strings.Ok()),
                                    std::string(strings.Cancel()),
                                    std::string(strings.On()),
                                    std::string(strings.Off()),
                                    std::string(strings.Back()),
                                    std::string(strings.Disconnected()),
                                    std::string(strings.Scan())};
  };
  const auto en = snapshot();
  strings.SetLocaleFromTag("ko");
  const auto ko = snapshot();
  for (size_t i = 0; i < en.size(); ++i) {
    EXPECT_NE(en[i], ko[i]) << "key index " << i << " is not localized";
  }
  EXPECT_EQ(ko[2], "확인");
  strings.SetLocaleFromTag("KO-kr");
  EXPECT_EQ(strings.Locale(), OneUiLocale::kKoKr);
  strings.SetLocaleFromTag("en_GB.UTF-8");
  EXPECT_EQ(snapshot(), en);
  strings.SetLocale(OneUiLocale::kKoKr);
  EXPECT_EQ(snapshot(), ko);
}

TEST(OneUiStringsTest, LocaleFromEnvironmentFollowsPosixPrecedence) {
  for (const char* name : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
    unsetenv(name);
  }
  OneUiStrings strings(OneUiLocale::kKoKr);
  strings.SetLocaleFromEnvironment();  // Nothing set: keep current locale.
  EXPECT_EQ(strings.Locale(), OneUiLocale::kKoKr);

  setenv("LANG", "en_US.UTF-8", 1);
  strings.SetLocaleFromEnvironment();
  EXPECT_EQ(strings.Locale(), OneUiLocale::kEnUs);

  setenv("LC_ALL", "ko_KR.UTF-8", 1);
  strings.SetLocaleFromEnvironment();
  EXPECT_EQ(strings.Locale(), OneUiLocale::kKoKr);

  setenv("LANGUAGE", "en_US:ko_KR", 1);
  strings.SetLocaleFromEnvironment();
  EXPECT_EQ(strings.Locale(), OneUiLocale::kEnUs);

  setenv("LANGUAGE", "", 1);  // Empty values are skipped.
  strings.SetLocaleFromEnvironment();
  EXPECT_EQ(strings.Locale(), OneUiLocale::kKoKr);

  for (const char* name : {"LANGUAGE", "LC_ALL", "LANG"}) {
    unsetenv(name);
  }
}

TEST(MeterPaletteTest, ContrastRatioMatchesWcagReferences) {
  const RgbaColor black(0.0f, 0.0f, 0.0f);
  const RgbaColor white(1.0f, 1.0f, 1.0f);
  EXPECT_NEAR(ContrastRatio(black, white), 21.0, 0.01);
  EXPECT_NEAR(ContrastRatio(white, black), 21.0, 0.01);
  EXPECT_NEAR(ContrastRatio(white, white), 1.0, 1e-9);
  // #767676 on white is the classic 4.54:1 AA boundary sample.
  const float g = 118.0f / 255.0f;
  EXPECT_NEAR(ContrastRatio(RgbaColor(g, g, g), white), 4.54, 0.01);
}

TEST(MeterPaletteTest, DarkMediaMetersKeepAaContrast) {
  // Previous Music fill/track (#818CF8 on #334155) was below AA.
  const auto hex = [](unsigned int rgb) {
    return RgbaColor(((rgb >> 16) & 0xFF) / 255.0f,
                     ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f);
  };
  EXPECT_LT(ContrastRatio(hex(0x818CF8), hex(0x334155)), 4.5);
  for (auto accent : {MeterAccent::kIndigo, MeterAccent::kSky}) {
    const auto p = DarkMediaMeterPalette(accent);
    EXPECT_EQ(p.track.a, 1.0f);
    EXPECT_EQ(p.fill.a, 1.0f);
    EXPECT_GE(ContrastRatio(p.fill, p.track), 4.5);
  }
}

TEST(MeterPaletteTest, ClampMeterRatioBoundsInput) {
  EXPECT_EQ(ClampMeterRatio(-0.5f), 0.0f);
  EXPECT_EQ(ClampMeterRatio(0.25f), 0.25f);
  EXPECT_EQ(ClampMeterRatio(7.0f), 1.0f);
  EXPECT_EQ(ClampMeterRatio(std::nanf("")), 0.0f);
}

TEST(ResponsiveMetricsTest, BreakpointsAndDpiScaling) {
  const auto compact = ResponsiveMetrics::Compute(412, 915, 160.0f);
  EXPECT_EQ(compact.breakpoint, Breakpoint::kCompact);
  EXPECT_EQ(compact.navigation, NavigationMode::kBottomBar);
  EXPECT_EQ(compact.columns, 1);
  EXPECT_FALSE(compact.dpad_focus_ring);

  const auto medium = ResponsiveMetrics::Compute(800, 600, 160.0f);
  EXPECT_EQ(medium.breakpoint, Breakpoint::kMedium);
  EXPECT_EQ(medium.navigation, NavigationMode::kNavRail);
  EXPECT_EQ(medium.columns, 2);

  // 1024x768 @ 160dpi is Expanded (1024dp), @ 240dpi is Medium (682.6dp).
  const auto expanded_1024 = ResponsiveMetrics::Compute(1024, 768, 160.0f);
  EXPECT_EQ(expanded_1024.breakpoint, Breakpoint::kExpanded);
  EXPECT_EQ(expanded_1024.navigation, NavigationMode::kSideNav);
  EXPECT_EQ(expanded_1024.columns, 2);
  EXPECT_TRUE(expanded_1024.dpad_focus_ring);

  const auto medium_hidpi = ResponsiveMetrics::Compute(1024, 768, 240.0f);
  EXPECT_EQ(medium_hidpi.breakpoint, Breakpoint::kMedium);
  EXPECT_NEAR(medium_hidpi.scale, 1.5f, 1e-4f);

  const auto ultra_wide = ResponsiveMetrics::Compute(1920, 1080, 160.0f);
  EXPECT_EQ(ultra_wide.columns, 3);
}

TEST(ResponsiveTrackerTest, EmitsOnlyOnChange) {
  ResponsiveTracker tracker(1024, 768, 160.0f);
  int calls = 0;
  Breakpoint last = Breakpoint::kExpanded;
  tracker.SetOnChanged([&](const ResponsiveMetrics& m) {
    ++calls;
    last = m.breakpoint;
  });

  EXPECT_FALSE(tracker.Update(1024, 768, 160.0f));
  EXPECT_EQ(calls, 0);

  EXPECT_TRUE(tracker.Update(480, 800));
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(last, Breakpoint::kCompact);

  EXPECT_TRUE(tracker.Update(720, 1024));
  EXPECT_EQ(calls, 2);
  EXPECT_EQ(last, Breakpoint::kMedium);
}

TEST(TraceHookTest, DispatchesAndResetsCallback) {
  std::vector<std::string> seen;
  SetUiTraceCallback([&](const std::string& event, const std::string& target,
                         const std::string& status, const std::string& detail) {
    seen.push_back(event + "|" + target + "|" + status + "|" + detail);
  });
  EmitUiTrace("ui_resized", "window", "ok", "1024x768_expanded");
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_EQ(seen[0], "ui_resized|window|ok|1024x768_expanded");

  SetUiTraceCallback(nullptr);
  EmitUiTrace("ui_click", "ignored", "ok", "");
  EXPECT_EQ(seen.size(), 1u);
}

}  // namespace
}  // namespace oneui_dali
