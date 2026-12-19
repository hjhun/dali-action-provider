#pragma once

#include <string>
#include <string_view>

namespace oneui_dali {

struct RgbaColor {
  float r = 0.0f;
  float g = 0.0f;
  float b = 0.0f;
  float a = 1.0f;

  constexpr RgbaColor() = default;
  constexpr RgbaColor(float r_, float g_, float b_, float a_ = 1.0f)
      : r(r_), g(g_), b(b_), a(a_) {}
};

enum class OneUiTheme {
  kLight,
  kDark,
};

enum class OneUiLocale {
  kEnUs,
  kKoKr,
};

struct OneUiTypography {
  float display_sp = 34.0f;
  float title_sp = 24.0f;
  float headline_sp = 18.0f;
  float body_sp = 15.0f;
  float caption_sp = 12.0f;
};

struct OneUiRadii {
  float card_dp = 24.0f;    // Samsung One UI rounded card container
  float button_dp = 20.0f;  // Pill buttons and chips
  float dialog_dp = 28.0f;  // Modal dialog corners
  float toast_dp = 20.0f;
  float input_dp = 20.0f;
};

struct OneUiSpacing {
  float unit_dp = 8.0f;  // 8dp base grid
  float xs_dp = 4.0f;
  float sm_dp = 8.0f;
  float md_dp = 16.0f;
  float lg_dp = 24.0f;
  float xl_dp = 32.0f;
  float list_item_min_height_dp = 56.0f;
  float header_compact_dp = 64.0f;
  float header_expanded_dp = 112.0f;
  float nav_rail_width_dp = 76.0f;
  float side_nav_width_dp = 240.0f;
  float bottom_nav_height_dp = 64.0f;
};

struct OneUiColors {
  RgbaColor background;
  RgbaColor surface;
  RgbaColor surface_variant;
  RgbaColor primary;
  RgbaColor primary_container;
  RgbaColor on_primary;
  RgbaColor on_background;
  RgbaColor on_surface;
  RgbaColor on_surface_secondary;
  RgbaColor outline;
  RgbaColor switch_track_off;
  RgbaColor switch_thumb;
  RgbaColor danger;
  RgbaColor success;
  RgbaColor focus_ring;
  RgbaColor toast_background;
  RgbaColor toast_text;
};

struct OneUiTokens {
  OneUiTheme theme = OneUiTheme::kLight;
  OneUiColors colors;
  OneUiTypography typography;
  OneUiRadii radii;
  OneUiSpacing spacing;

  static OneUiTokens Light();
  static OneUiTokens Dark();
  static OneUiTokens ForTheme(OneUiTheme theme);
};

// WCAG 2.x contrast ratio between two opaque colors, from 1.0 to 21.0.
double ContrastRatio(const RgbaColor& a, const RgbaColor& b);

// Clamps a progress/meter ratio to [0, 1]; NaN maps to 0.
float ClampMeterRatio(float ratio);

enum class MeterAccent {
  kIndigo,  // Music
  kSky,     // Video / casting
};

// Opaque track + fill colors for media progress on dark cards. The fill keeps
// at least 4.5:1 contrast against the track (WCAG AA for meaningful UI).
struct MeterPalette {
  RgbaColor track;
  RgbaColor fill;
};
MeterPalette DarkMediaMeterPalette(MeterAccent accent);

// Lightweight EN/KO string table (English default, ko_KR supported).
class OneUiStrings {
 public:
  explicit OneUiStrings(OneUiLocale locale = OneUiLocale::kEnUs);

  void SetLocale(OneUiLocale locale);
  void SetLocaleFromTag(std::string_view language_tag);
  // Applies the first non-empty POSIX locale variable (LANGUAGE, LC_ALL,
  // LC_MESSAGES, LANG). Keeps the current locale when none is set.
  void SetLocaleFromEnvironment();
  OneUiLocale Locale() const { return locale_; }

  std::string_view Lookup(std::string_view key, std::string_view en_fallback,
                          std::string_view ko_text = {}) const;

  // Common built-in keys.
  std::string_view SearchPlaceholder() const;
  std::string_view EmptyTitle() const;
  std::string_view EmptySubtitle() const;
  std::string_view Ok() const;
  std::string_view Cancel() const;
  std::string_view On() const;
  std::string_view Off() const;
  std::string_view Back() const;
  std::string_view Connected() const;
  std::string_view Disconnected() const;
  std::string_view Scan() const;

 private:
  OneUiLocale locale_;
};

}  // namespace oneui_dali
