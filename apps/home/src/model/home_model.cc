#include "model/home_model.h"

#include <algorithm>
#include <cctype>

namespace home_domain {
namespace {

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

bool IsValidPage(const std::string& p) {
  return p == "recommend" || p == "live" || p == "game" || p == "art" ||
         p == "lifestyle" || p == "apps";
}

}  // namespace

HomeModel::HomeModel(action_common::StateStore& store) : store_(store) {}

bool HomeModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (store_.GetValue("home.seeded").has_value()) return true;
    if (!store_.SetValue("home.current_page", "recommend")) return false;
    if (!store_.SetValue("home.last_action", "Ready")) return false;
    if (!store_.SetValue("home.action_count", "0")) return false;
    if (!store_.SetValue("home.seeded", "1")) return false;
    return true;
  });
}

std::string HomeModel::GetCurrentPage() const {
  return store_.GetValue("home.current_page").value_or("recommend");
}

OpResult HomeModel::SwitchPage(const std::string& page) {
  if (page.empty()) {
    return {false, "invalid: page name must not be empty"};
  }
  const std::string norm = Lower(page);
  if (!IsValidPage(norm)) {
    return {false,
            "invalid: unsupported page '" + page +
                "' (expected recommend, live, game, art, lifestyle, or apps)"};
  }
  if (GetCurrentPage() == norm) {
    return {true, "noop: already on page '" + norm + "'"};
  }
  if (!store_.SetValue("home.current_page", norm)) {
    return {false, "unavailable: failed to persist page"};
  }
  return {true, ""};
}

std::vector<std::string> HomeModel::Pages() const {
  return {"recommend", "live", "game", "art", "lifestyle", "apps"};
}

std::vector<HomeWidget> HomeModel::WidgetsForPage(
    const std::string& page) const {
  const std::string p = Lower(page);
  if (p == "game") {
    return {
        {"game", "Gaming Hub", "Xbox Cloud · Starfield Ready", "GAME",
         0x059669},
        {"game", "Game Bar", "60 FPS · VRR ON · 9.2 ms", "HUD", 0x2563EB},
        {"game", "PlayStation 5", "HDMI 4 · Auto Low Latency", "CONSOLE",
         0x4F46E5},
        {"game", "Recent Titles", "Forza · Halo · Elden Ring", "LIBRARY",
         0x7C3AED},
    };
  }
  if (p == "art") {
    return {
        {"art", "The Frame Gallery", "1400+ Curated Masterpieces", "ART",
         0xB45309},
        {"art", "Matte & Frame", "Shadowbox · Warm White", "STYLE", 0xD97706},
        {"art", "Favorites", "8 Saved Artworks Ready", "SAVED", 0xDB2777},
        {"art", "Motion Sensor", "Auto-Dim Enabled", "ECO", 0x0D9488},
    };
  }
  if (p == "lifestyle") {
    return {
        {"lifestyle", "Ambient Mode", "Evening Glow Theme Active", "AMBIENT",
         0x0284C7},
        {"lifestyle", "Samsung Health", "Daily Goal 82% · 7,420 Steps",
         "HEALTH", 0x16A34A},
        {"lifestyle", "SmartThings", "6 Devices Online · Living Room", "IOT",
         0x2563EB},
        {"lifestyle", "Daily Brief", "Weather 3°C · 3 Calendar Events", "TODAY",
         0x7C3AED},
    };
  }
  if (p == "live") {
    return {
        {"live", "CH 05 · Morning News", "Live HD · Anchor Brief", "LIVE",
         0xDC2626},
        {"live", "CH 11 · Prime Sports", "AFC Match Highlights", "SPORTS",
         0x2563EB},
        {"live", "CH 24 · Nature 4K", "Alpine Glaciers Doc", "UHD", 0x0D9488},
        {"live", "PVR Schedule", "2 Upcoming Recordings Today", "DVR",
         0xD97706},
    };
  }
  if (p == "apps") {
    return {
        {"apps", "Samsung Internet", "4 Open Tabs · Ad Block ON", "BROWSER",
         0x2563EB},
        {"apps", "SmartThings", "6 Devices Online · Living Room", "IOT",
         0x0284C7},
        {"apps", "Art Store", "The Frame Gallery · Matte Mode", "ART",
         0xB45309},
        {"apps", "Security Center", "Knox Matrix · All Protected", "KNOX",
         0x15803D},
    };
  }
  return {
      {"recommend", "Weather · Seoul", "3°C Clear · Humidity 42%", "CONTEXT",
       0x0284C7},
      {"recommend", "Sound & Volume", "Master 32% · BT Q990D Ready", "SYSTEM",
       0x2563EB},
      {"recommend", "Daily Schedule", "3 Events · 2 Reminders Pending", "TODAY",
       0x7C3AED},
      {"recommend", "Knox Status", "Protected · Last Scan Today", "SECURITY",
       0x16A34A},
  };
}

bool HomeModel::RecordAction(const std::string& action,
                             const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("home.last_action", entry)) return false;
        return store_.SetValue("home.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string HomeModel::LastAction() const {
  return store_.GetValue("home.last_action").value_or("Ready");
}

int HomeModel::ActionCount() const {
  const auto val = store_.GetValue("home.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace home_domain
