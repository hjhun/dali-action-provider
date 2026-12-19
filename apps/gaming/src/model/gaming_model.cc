#include "model/gaming_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cstdlib>

namespace gaming_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS gaming_games (
  id             TEXT PRIMARY KEY,
  name           TEXT NOT NULL,
  providers      TEXT NOT NULL,
  image_url      TEXT NOT NULL,
  last_played_at TEXT NOT NULL,
  bookmarked     INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS gaming_consoles (
  source_type   TEXT PRIMARY KEY,
  detected_name TEXT NOT NULL,
  is_current    INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS gaming_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

const std::array<const char*, 10> kGenres = {
    "auto", "eco",    "standard", "rpg",     "rts",
    "fps",  "sports", "original", "custom1", "custom2",
};

template <size_t N>
bool IsOneOf(const std::string& val, const std::array<const char*, N>& opts) {
  return std::find(opts.begin(), opts.end(), val) != opts.end();
}

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

bool UpsertKv(action_common::StateStore& s, const char* key,
              const std::string& val) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool InsertLog(action_common::StateStore& s, const std::string& action_name,
               const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO gaming_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "gaming.last_action", action_name) &&
         UpsertKv(s, "gaming.last_detail", detail);
}

}  // namespace

GamingModel::GamingModel(action_common::StateStore& store) : store_(store) {}

std::vector<GameProviderInfo> GamingModel::ParseProviders(
    const std::string& raw) const {
  // Format: "app_id|name|deep_link;app_id|name|deep_link"
  std::vector<GameProviderInfo> out;
  size_t pos = 0;
  while (pos < raw.size()) {
    size_t semi = raw.find(';', pos);
    std::string chunk = (semi == std::string::npos)
                            ? raw.substr(pos)
                            : raw.substr(pos, semi - pos);
    pos = (semi == std::string::npos) ? raw.size() : semi + 1;
    size_t p1 = chunk.find('|');
    if (p1 == std::string::npos) continue;
    size_t p2 = chunk.find('|', p1 + 1);
    GameProviderInfo info;
    info.app_id = chunk.substr(0, p1);
    if (p2 == std::string::npos) {
      info.name = chunk.substr(p1 + 1);
    } else {
      info.name = chunk.substr(p1 + 1, p2 - p1 - 1);
      info.deep_link = chunk.substr(p2 + 1);
    }
    info.icon_url = "https://img.example.com/providers/" + info.name + ".png";
    out.push_back(std::move(info));
  }
  return out;
}

bool GamingModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("gaming.v4_seeded") == "1") return true;

  return store_.RunInTransaction([](action_common::StateStore& s) {
    const bool kv_ok = UpsertKv(s, "gaming.v4_seeded", "1") &&
                       UpsertKv(s, "gaming.bar_open", "1") &&
                       UpsertKv(s, "gaming.genre", "fps") &&
                       UpsertKv(s, "gaming.genre_enabled", "1") &&
                       UpsertKv(s, "gaming.minimap_zoom", "1") &&
                       UpsertKv(s, "gaming.sound_opt", "1") &&
                       UpsertKv(s, "gaming.fps", "120") &&
                       UpsertKv(s, "gaming.latency", "4.8 ms") &&
                       UpsertKv(s, "gaming.active_game", "Forza Horizon 5") &&
                       UpsertKv(s, "gaming.launch_seq", "1");
    if (!kv_ok) return false;

    const bool games_ok = s.Exec(
        "INSERT OR IGNORE INTO gaming_games(id, name, providers, image_url, "
        "last_played_at, bookmarked) VALUES "
        "('gm-1', 'Forza Horizon 5', "
        "'com.microsoft.xbox|xbox|forza5;com.nvidia.gfn|geforcenow|fh5', "
        "'https://img.example.com/games/fh5.png', '2026-12-19T14:20:00Z', 1),"
        "('gm-2', 'Cyberpunk 2077', "
        "'com.nvidia.gfn|geforcenow|cp2077;com.microsoft.xbox|xbox|cp2077', "
        "'https://img.example.com/games/cp2077.png', '2026-12-19T12:10:00Z', "
        "1),"
        "('gm-3', 'Starfield', 'com.microsoft.xbox|xbox|starfield', "
        "'https://img.example.com/games/starfield.png', "
        "'2026-12-18T22:05:00Z', 0),"
        "('gm-4', 'EA Sports FC 26', 'com.microsoft.xbox|xbox|fc26', "
        "'https://img.example.com/games/fc26.png', '2026-12-18T18:45:00Z', 0),"
        "('gm-5', 'Elden Ring', 'com.nvidia.gfn|geforcenow|elden', "
        "'https://img.example.com/games/elden.png', '2026-12-17T20:15:00Z', 1),"
        "('gm-6', 'Hollow Knight', 'com.local.switch|local|hk', "
        "'https://img.example.com/games/hk.png', '2026-12-16T19:00:00Z', 0);");
    if (!games_ok) return false;

    const bool consoles_ok = s.Exec(
        "INSERT OR IGNORE INTO gaming_consoles(source_type, detected_name, "
        "is_current) VALUES "
        "('hdmi1', 'PlayStation 5', 1),"
        "('hdmi2', 'Xbox Series X', 0),"
        "('hdmi3', 'Nintendo Switch OLED', 0);");
    if (!consoles_ok) return false;
    return InsertLog(s, "Seed", "Gaming Hub initialized (6 games, 3 consoles)");
  });
}

std::vector<GameEntry> GamingModel::GetRecentlyPlayed() const {
  std::vector<GameEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, name, providers, image_url, last_played_at, bookmarked "
          "FROM gaming_games ORDER BY last_played_at DESC, id;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    GameEntry g;
    g.id = ReadColText(stmt, 0);
    g.name = ReadColText(stmt, 1);
    g.providers = ParseProviders(ReadColText(stmt, 2));
    g.image_url = ReadColText(stmt, 3);
    g.last_played_at = ReadColText(stmt, 4);
    g.bookmarked = sqlite3_column_int(stmt, 5) != 0;
    out.push_back(std::move(g));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<GameEntry> GamingModel::GetLastPlayed() const {
  const auto all = GetRecentlyPlayed();
  if (all.empty()) return std::nullopt;
  return all.front();
}

std::vector<GameEntry> GamingModel::GetBookmarks() const {
  std::vector<GameEntry> out;
  for (const auto& g : GetRecentlyPlayed()) {
    if (g.bookmarked) out.push_back(g);
  }
  return out;
}

std::vector<ConsoleSource> GamingModel::GetConnectedConsoles() const {
  std::vector<ConsoleSource> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db,
                         "SELECT source_type, detected_name, is_current "
                         "FROM gaming_consoles ORDER BY source_type;",
                         -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   sqlite3_column_int(stmt, 2) != 0});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<SubscriptionInfo> GamingModel::GetSubscriptions() const {
  return {
      {"sub-xbox", "active", "gpu-monthly", "Xbox Game Pass Ultimate", true,
       19.99, "USD", "monthly"},
      {"sub-gfn", "active", "gfn-priority", "GeForce NOW Ultimate", true, 19.99,
       "USD", "monthly"},
  };
}

std::optional<GameEntry> GamingModel::FindGame(
    const std::string& game_id, const std::string& game_name) const {
  for (const auto& g : GetRecentlyPlayed()) {
    if ((!game_id.empty() && g.id == game_id) ||
        (!game_name.empty() && g.name == game_name)) {
      return g;
    }
  }
  return std::nullopt;
}

ActionStatus GamingModel::LaunchGame(
    const std::string& game_id, const std::string& game_name,
    const std::optional<std::string>& service) {
  const auto g = FindGame(game_id, game_name);
  if (!g.has_value()) {
    return {false, "not-found: game does not exist in hub"};
  }
  std::string chosen = g->providers.empty() ? "cloud" : g->providers[0].name;
  if (service.has_value() && !service->empty()) {
    auto it = std::find_if(
        g->providers.begin(), g->providers.end(),
        [&](const GameProviderInfo& p) { return p.name == *service; });
    if (it == g->providers.end()) {
      return {false, "invalid: service '" + *service +
                         "' is not available for " + g->name};
    }
    chosen = it->name;
  }
  const int seq =
      std::atoi(store_.GetValue("gaming.launch_seq").value_or("1").c_str()) + 1;
  char ts[32];
  std::snprintf(ts, sizeof(ts), "2026-12-20T00:%02d:00Z", seq % 60);
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* u = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE gaming_games SET last_played_at=?1 WHERE id=?2;", -1, &u,
            nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(u, 1, ts, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(u, 2, g->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(u);
    sqlite3_finalize(u);
    if (rc != SQLITE_DONE) return false;
    return UpsertKv(s, "gaming.active_game", g->name) &&
           UpsertKv(s, "gaming.launch_seq", std::to_string(seq)) &&
           InsertLog(s, "Gaming_Launch", g->name + " via " + chosen);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "launch failed"};
}

ActionStatus GamingModel::AddBookmark(const std::string& game_id,
                                      const std::string& game_name) {
  const auto g = FindGame(game_id, game_name);
  if (!g.has_value()) {
    return {false, "not-found: game not found"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* u = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "UPDATE gaming_games SET bookmarked=1 WHERE id=?1;",
                           -1, &u, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(u, 1, g->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(u);
    sqlite3_finalize(u);
    if (rc != SQLITE_DONE) return false;
    return InsertLog(s, "Gaming_AddBookmark", g->name);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "bookmark failed"};
}

ActionStatus GamingModel::RemoveBookmark(const std::string& game_id,
                                         const std::string& game_name) {
  const auto g = FindGame(game_id, game_name);
  if (!g.has_value()) {
    return {false, "not-found: game not found"};
  }
  if (!g->bookmarked) {
    return {false, "not-found: game is not bookmarked"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* u = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "UPDATE gaming_games SET bookmarked=0 WHERE id=?1;",
                           -1, &u, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(u, 1, g->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(u);
    sqlite3_finalize(u);
    if (rc != SQLITE_DONE) return false;
    return InsertLog(s, "Gaming_RemoveBookmark", g->name);
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "remove bookmark failed"};
}

bool GamingModel::IsGameBarOpen() const {
  return store_.GetValue("gaming.bar_open").value_or("0") == "1";
}

bool GamingModel::IsGenreEnabled() const {
  return store_.GetValue("gaming.genre_enabled").value_or("1") == "1";
}

std::string GamingModel::CurrentGenre() const {
  return store_.GetValue("gaming.genre").value_or("fps");
}

std::vector<std::string> GamingModel::GenreOptions() const {
  return {kGenres.begin(), kGenres.end()};
}

bool GamingModel::IsMinimapZoomOn() const {
  return store_.GetValue("gaming.minimap_zoom").value_or("1") == "1";
}

bool GamingModel::IsSoundOptimizeOn() const {
  return store_.GetValue("gaming.sound_opt").value_or("1") == "1";
}

int GamingModel::CurrentFps() const {
  return std::atoi(store_.GetValue("gaming.fps").value_or("120").c_str());
}

std::string GamingModel::CurrentLatency() const {
  return store_.GetValue("gaming.latency").value_or("4.8 ms");
}

std::string GamingModel::ActiveGameTitle() const {
  return store_.GetValue("gaming.active_game").value_or("Forza Horizon 5");
}

ActionStatus GamingModel::OpenGameBar() {
  const bool ok = store_.RunInTransaction([](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.bar_open", "1") &&
           InsertLog(s, "Gaming_OpenGameBar", "overlay visible");
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "failed"};
}

ActionStatus GamingModel::CloseGameBar() {
  const bool ok = store_.RunInTransaction([](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.bar_open", "0") &&
           InsertLog(s, "Gaming_CloseGameBar", "overlay hidden");
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "failed"};
}

ActionStatus GamingModel::SetGameBarGenre(const std::string& genre) {
  if (!IsOneOf(genre, kGenres)) {
    return {false, "invalid: unsupported GameBarGenre '" + genre + "'"};
  }
  if (!IsGenreEnabled()) {
    return {false, "rejected: HDR10+ Gaming overrides genre preset"};
  }
  const int fps = (genre == "fps" || genre == "rts") ? 120 : 60;
  const std::string lat = (fps == 120) ? "4.8 ms" : "9.2 ms";
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.genre", genre) &&
           UpsertKv(s, "gaming.fps", std::to_string(fps)) &&
           UpsertKv(s, "gaming.latency", lat) &&
           InsertLog(s, "Gaming_SetGameBarGenre", genre);
  });
  return ok ? ActionStatus{true, ""} : ActionStatus{false, "failed"};
}

ActionStatus GamingModel::SetGenreEnabled(bool enabled) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.genre_enabled", enabled ? "1" : "0") &&
           InsertLog(s, "SetGenreEnabled", enabled ? "true" : "false");
  })
             ? ActionStatus{true, ""}
             : ActionStatus{false, "failed"};
}

ActionStatus GamingModel::ToggleMinimapZoom() {
  const bool next = !IsMinimapZoomOn();
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.minimap_zoom", next ? "1" : "0") &&
           InsertLog(s, "ToggleMinimapZoom", next ? "on" : "off");
  })
             ? ActionStatus{true, ""}
             : ActionStatus{false, "failed"};
}

ActionStatus GamingModel::ToggleSoundOptimize() {
  const bool next = !IsSoundOptimizeOn();
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "gaming.sound_opt", next ? "1" : "0") &&
           InsertLog(s, "ToggleSoundOptimize", next ? "on" : "off");
  })
             ? ActionStatus{true, ""}
             : ActionStatus{false, "failed"};
}

bool GamingModel::RecordAction(const std::string& action_name,
                               const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertLog(s, action_name, detail);
  });
}

std::string GamingModel::LastAction() const {
  return store_.GetValue("gaming.last_action").value_or("Ready");
}

std::string GamingModel::LastDetail() const {
  return store_.GetValue("gaming.last_detail").value_or("");
}

}  // namespace gaming_domain
