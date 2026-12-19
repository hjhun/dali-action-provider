#include "oneui_dali/tokens.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace oneui_dali {
namespace {

constexpr RgbaColor Hex(unsigned int rgb, float a = 1.0f) {
  return RgbaColor(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                   static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                   static_cast<float>(rgb & 0xFF) / 255.0f, a);
}

bool StartsWithKorean(std::string_view tag) {
  if (tag.size() < 2) {
    return false;
  }
  return std::tolower(static_cast<unsigned char>(tag[0])) == 'k' &&
         std::tolower(static_cast<unsigned char>(tag[1])) == 'o';
}

double Linearize(float channel) {
  const double c = std::clamp(static_cast<double>(channel), 0.0, 1.0);
  return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double RelativeLuminance(const RgbaColor& c) {
  return 0.2126 * Linearize(c.r) + 0.7152 * Linearize(c.g) +
         0.0722 * Linearize(c.b);
}

}  // namespace

double ContrastRatio(const RgbaColor& a, const RgbaColor& b) {
  const double la = RelativeLuminance(a);
  const double lb = RelativeLuminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

float ClampMeterRatio(float ratio) {
  if (std::isnan(ratio)) return 0.0f;
  return std::clamp(ratio, 0.0f, 1.0f);
}

MeterPalette DarkMediaMeterPalette(MeterAccent accent) {
  const RgbaColor track = Hex(0x1E293B);  // slate-800, opaque on dark cards
  switch (accent) {
    case MeterAccent::kSky:
      return {track, Hex(0x38BDF8)};
    case MeterAccent::kIndigo:
    default:
      return {track, Hex(0xA5B4FC)};
  }
}

OneUiTokens OneUiTokens::Light() {
  OneUiTokens t;
  t.theme = OneUiTheme::kLight;
  // Samsung One UI 6/7 Light palette
  t.colors.background = Hex(0xF6F6F8);
  t.colors.surface = Hex(0xFFFFFF);
  t.colors.surface_variant = Hex(0xECECEF);
  t.colors.primary = Hex(0x0381FE);
  t.colors.primary_container = Hex(0xE1F0FF);
  t.colors.on_primary = Hex(0xFFFFFF);
  t.colors.on_background = Hex(0x010101);
  t.colors.on_surface = Hex(0x010101);
  t.colors.on_surface_secondary = Hex(0x636366);
  t.colors.outline = Hex(0xD8D8DC);
  t.colors.switch_track_off = Hex(0xA8A8AD);
  t.colors.switch_thumb = Hex(0xFFFFFF);
  t.colors.danger = Hex(0xDB332A);
  t.colors.success = Hex(0x1D9A55);
  t.colors.focus_ring = Hex(0x0381FE, 0.85f);
  t.colors.toast_background = Hex(0x252528, 0.94f);
  t.colors.toast_text = Hex(0xFAFAFC);
  return t;
}

OneUiTokens OneUiTokens::Dark() {
  OneUiTokens t;
  t.theme = OneUiTheme::kDark;
  // Samsung One UI 6/7 Dark palette
  t.colors.background = Hex(0x010101);
  t.colors.surface = Hex(0x17171A);
  t.colors.surface_variant = Hex(0x252529);
  t.colors.primary = Hex(0x3E91FF);
  t.colors.primary_container = Hex(0x123259);
  t.colors.on_primary = Hex(0xFFFFFF);
  t.colors.on_background = Hex(0xFAFAFA);
  t.colors.on_surface = Hex(0xFAFAFA);
  t.colors.on_surface_secondary = Hex(0x9C9CA3);
  t.colors.outline = Hex(0x323238);
  t.colors.switch_track_off = Hex(0x52525A);
  t.colors.switch_thumb = Hex(0xFAFAFA);
  t.colors.danger = Hex(0xF06159);
  t.colors.success = Hex(0x33C776);
  t.colors.focus_ring = Hex(0x5CA3FF, 0.95f);
  t.colors.toast_background = Hex(0x2C2C32, 0.96f);
  t.colors.toast_text = Hex(0xFAFAFA);
  return t;
}

OneUiTokens OneUiTokens::ForTheme(OneUiTheme theme) {
  return theme == OneUiTheme::kDark ? Dark() : Light();
}

OneUiStrings::OneUiStrings(OneUiLocale locale) : locale_(locale) {}

void OneUiStrings::SetLocale(OneUiLocale locale) { locale_ = locale; }

void OneUiStrings::SetLocaleFromTag(std::string_view language_tag) {
  locale_ =
      StartsWithKorean(language_tag) ? OneUiLocale::kKoKr : OneUiLocale::kEnUs;
}

void OneUiStrings::SetLocaleFromEnvironment() {
  for (const char* name : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (value != nullptr && value[0] != '\0') {
      SetLocaleFromTag(value);
      return;
    }
  }
}

std::string_view OneUiStrings::Lookup(std::string_view /*key*/,
                                      std::string_view en_fallback,
                                      std::string_view ko_text) const {
  if (locale_ == OneUiLocale::kKoKr && !ko_text.empty()) {
    return ko_text;
  }
  return en_fallback;
}

std::string_view OneUiStrings::SearchPlaceholder() const {
  return Lookup("search", "Search", "검색");
}

std::string_view OneUiStrings::EmptyTitle() const {
  return Lookup("empty_title", "Nothing here yet", "항목이 없습니다");
}

std::string_view OneUiStrings::EmptySubtitle() const {
  return Lookup("empty_subtitle", "Items will appear when available.",
                "사용 가능한 항목이 표시됩니다.");
}

std::string_view OneUiStrings::Ok() const { return Lookup("ok", "OK", "확인"); }

std::string_view OneUiStrings::Cancel() const {
  return Lookup("cancel", "Cancel", "취소");
}

std::string_view OneUiStrings::On() const { return Lookup("on", "On", "켜짐"); }

std::string_view OneUiStrings::Off() const {
  return Lookup("off", "Off", "꺼짐");
}

std::string_view OneUiStrings::Back() const {
  return Lookup("back", "Back", "뒤로");
}

std::string_view OneUiStrings::Connected() const {
  return Lookup("connected", "Connected", "연결됨");
}

std::string_view OneUiStrings::Disconnected() const {
  return Lookup("disconnected", "Disconnected", "연결 안 됨");
}

std::string_view OneUiStrings::Scan() const {
  return Lookup("scan", "Scan", "검색");
}

}  // namespace oneui_dali
