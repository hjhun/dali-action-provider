#include "model/art_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace art_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS artworks (
  id                TEXT PRIMARY KEY,
  title             TEXT NOT NULL,
  artist            TEXT NOT NULL DEFAULT '',
  year              INTEGER NOT NULL DEFAULT 0,
  collection        TEXT NOT NULL DEFAULT '',
  medium            TEXT NOT NULL DEFAULT 'jpg',
  image_url         TEXT NOT NULL DEFAULT '',
  music_prompt      TEXT NOT NULL DEFAULT '',
  music_prompt_lang TEXT NOT NULL DEFAULT '',
  description       TEXT NOT NULL DEFAULT '',
  accent_hex        INTEGER NOT NULL DEFAULT 2837630,
  matte_style       TEXT NOT NULL DEFAULT 'Shadowbox · Warm White',
  is_favorite       INTEGER NOT NULL DEFAULT 0,
  is_custom         INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

ArtworkItem ReadArtwork(sqlite3_stmt* stmt) {
  ArtworkItem a;
  a.id = ReadColText(stmt, 0);
  a.title = ReadColText(stmt, 1);
  a.artist = ReadColText(stmt, 2);
  a.year = sqlite3_column_int(stmt, 3);
  a.collection = ReadColText(stmt, 4);
  a.medium = ReadColText(stmt, 5);
  a.image_url = ReadColText(stmt, 6);
  a.music_prompt = ReadColText(stmt, 7);
  a.music_prompt_lang = ReadColText(stmt, 8);
  a.description = ReadColText(stmt, 9);
  a.accent_hex = static_cast<uint32_t>(sqlite3_column_int64(stmt, 10));
  a.matte_style = ReadColText(stmt, 11);
  a.is_favorite = sqlite3_column_int(stmt, 12) != 0;
  a.is_custom = sqlite3_column_int(stmt, 13) != 0;
  return a;
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

}  // namespace

ArtModel::ArtModel(action_common::StateStore& store) : store_(store) {}

bool ArtModel::UpsertKv(action_common::StateStore& s, const char* key,
                        const std::string& val) {
  sqlite3_stmt* kv = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);", -1,
          &kv, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(kv, 1, key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(kv, 2, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(kv);
  sqlite3_finalize(kv);
  return rc == SQLITE_DONE;
}

bool ArtModel::InsertActionLog(action_common::StateStore& s,
                               const std::string& action_name,
                               const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(),
                    static_cast<int>(action_name.size()), SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), static_cast<int>(detail.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  const int next_count = ActionCount() + 1;
  return UpsertKv(s, "art.last_action", action_name) &&
         UpsertKv(s, "art.last_detail", detail) &&
         UpsertKv(s, "art.action_count", std::to_string(next_count));
}

bool ArtModel::UpsertArtwork(action_common::StateStore& s,
                             const ArtworkItem& a) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO artworks(id, title, artist, year, collection,"
          " medium, image_url, music_prompt, music_prompt_lang, description, "
          "accent_hex, matte_style, is_favorite, is_custom) "
          "VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14);",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, a.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, a.title.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, a.artist.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 4, a.year);
  sqlite3_bind_text(stmt, 5, a.collection.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, a.medium.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 7, a.image_url.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 8, a.music_prompt.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 9, a.music_prompt_lang.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 10, a.description.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt, 11, static_cast<sqlite3_int64>(a.accent_hex));
  sqlite3_bind_text(stmt, 12, a.matte_style.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 13, a.is_favorite ? 1 : 0);
  sqlite3_bind_int(stmt, 14, a.is_custom ? 1 : 0);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool ArtModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("art.v3_seeded") == "1") return true;

  const std::vector<ArtworkItem> seeds = {
      {"ART-001", "The Starry Night", "Vincent van Gogh", 1889, "MoMA Modern",
       "oil on canvas", "/opt/usr/home/owner/media/art/starry_night.jpg",
       "Nocturnal ambient piano under swirling midnight skies", "en-US",
       "Swirling cobalt sky over a quiet village beneath a bright crescent "
       "moon.",
       0x1E3A5F, "Shadowbox · Warm White", true, false},
      {"ART-002", "Water Lilies", "Claude Monet", 1916, "Impressionist",
       "oil on canvas", "/opt/usr/home/owner/media/art/water_lilies.jpg",
       "Calm impressionist harp and garden rain", "en-US",
       "Reflections of willow branches and blooming lilies in Giverny pond.",
       0x2E6F5E, "Modern · Soft Cream", true, false},
      {"ART-003", "The Great Wave off Kanagawa", "Katsushika Hokusai", 1831,
       "Ukiyo-e", "woodblock print",
       "/opt/usr/home/owner/media/art/great_wave.jpg",
       "Dramatic Japanese koto and ocean waves", "en-US",
       "Iconic Prussian blue wave towering against Mount Fuji.", 0x1D4E89,
       "Flexible · Off White", false, false},
      {"ART-004", "Girl with a Pearl Earring", "Johannes Vermeer", 1665,
       "Dutch Golden Age", "oil on canvas",
       "/opt/usr/home/owner/media/art/pearl_earring.jpg", "", "",
       "Intimate portrait illuminated by soft northern studio light.", 0x4A3C31,
       "Shadowbox · Warm White", false, false},
      {"ART-005", "Moon Jar (Joseon White Porcelain)", "Joseon Artisan", 1750,
       "National Museum of Korea", "porcelain",
       "/opt/usr/home/owner/media/art/moon_jar.jpg",
       "Minimalist Korean gayageum meditation music", "en-US",
       "Luminous ivory porcelain vessel celebrating understated harmony.",
       0x6C665C, "Minimal · Pure White", true, false},
      {"ART-006", "Composition VIII", "Wassily Kandinsky", 1923, "Abstract",
       "oil on canvas", "/opt/usr/home/owner/media/art/composition_viii.jpg",
       "Geometric modern jazz quartet", "en-US",
       "Balanced geometric circles, triangles, and dynamic arcs.", 0x8F4F24,
       "None · Full Bleed", false, false},
  };

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    for (const auto& item : seeds) {
      if (!UpsertArtwork(s, item)) return false;
    }
    return UpsertKv(s, "art.v3_seeded", "1") &&
           UpsertKv(s, "art.seeded", "1") &&
           UpsertKv(s, "art.current_id", "ART-001") &&
           UpsertKv(s, "art.matte_style", "Shadowbox · Warm White") &&
           UpsertKv(s, "art.is_custom", "0") &&
           UpsertKv(s, "art.custom_path", "") &&
           UpsertKv(s, "art.last_action", "ready") &&
           UpsertKv(s, "art.last_detail", "Frame Art Store ready") &&
           UpsertKv(s, "art.action_count", "0");
  });
}

std::optional<ArtworkItem> ArtModel::FindByIdOrTitle(
    const std::string& id, const std::string& title) const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  if (!id.empty()) {
    if (sqlite3_prepare_v2(
            db,
            "SELECT id, title, artist, year, collection, medium, image_url, "
            "music_prompt, music_prompt_lang, description, accent_hex, "
            "matte_style, is_favorite, is_custom FROM artworks WHERE id=?1 "
            "LIMIT 1;",
            -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadArtwork(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  if (!title.empty()) {
    if (sqlite3_prepare_v2(
            db,
            "SELECT id, title, artist, year, collection, medium, image_url, "
            "music_prompt, music_prompt_lang, description, accent_hex, "
            "matte_style, is_favorite, is_custom FROM artworks "
            "WHERE lower(title)=lower(?1) LIMIT 1;",
            -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, title.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadArtwork(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  return std::nullopt;
}

std::optional<ArtworkItem> ArtModel::GetCurrent() const {
  const std::string cur_id =
      store_.GetValue("art.current_id").value_or("ART-001");
  return FindByIdOrTitle(cur_id, "");
}

std::vector<ArtworkItem> ArtModel::ListAll() const {
  std::vector<ArtworkItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, title, artist, year, collection, medium, image_url, "
          "music_prompt, music_prompt_lang, description, accent_hex, "
          "matte_style, is_favorite, is_custom FROM artworks "
          "ORDER BY is_custom DESC, id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back(ReadArtwork(stmt));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ArtworkItem> ArtModel::GetFavorites() const {
  std::vector<ArtworkItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, title, artist, year, collection, medium, image_url, "
          "music_prompt, music_prompt_lang, description, accent_hex, "
          "matte_style, is_favorite, is_custom FROM artworks "
          "WHERE is_favorite=1 ORDER BY id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back(ReadArtwork(stmt));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ArtworkItem> ArtModel::Search(const std::string& query,
                                          int limit) const {
  const int capped = std::max(1, std::min(50, limit));
  const std::string q = ToLower(query);
  const auto all = ListAll();
  std::vector<ArtworkItem> title_matches;
  std::vector<ArtworkItem> artist_matches;
  for (const auto& a : all) {
    if (q.empty()) {
      title_matches.push_back(a);
      continue;
    }
    const std::string t = ToLower(a.title);
    const std::string col = ToLower(a.collection);
    const std::string desc = ToLower(a.description);
    const std::string art = ToLower(a.artist);
    if (t.find(q) != std::string::npos || col.find(q) != std::string::npos ||
        desc.find(q) != std::string::npos) {
      title_matches.push_back(a);
    } else if (art.find(q) != std::string::npos) {
      artist_matches.push_back(a);
    }
  }
  for (auto& a : artist_matches) title_matches.push_back(std::move(a));
  if (static_cast<int>(title_matches.size()) > capped) {
    title_matches.resize(static_cast<size_t>(capped));
  }
  return title_matches;
}

ActionResult ArtModel::Show(const std::optional<ArtworkItem>& artwork) {
  const auto all = ListAll();
  if (all.empty()) {
    return {false, "unavailable: artwork catalog is empty"};
  }
  ArtworkItem target;
  if (!artwork.has_value()) {
    const std::string cur_id = store_.GetValue("art.current_id").value_or("");
    size_t next_idx = 0;
    for (size_t i = 0; i < all.size(); ++i) {
      if (all[i].id == cur_id) {
        next_idx = (i + 1) % all.size();
        break;
      }
    }
    target = all[next_idx];
  } else {
    if (artwork->id.empty() && artwork->title.empty()) {
      return {false, "invalid: artwork Id or Title is required"};
    }
    const auto found = FindByIdOrTitle(artwork->id, artwork->title);
    if (found.has_value()) {
      target = *found;
    } else {
      target = *artwork;
      if (target.id.empty()) {
        target.id = "ART-EXT-" + std::to_string(all.size() + 1);
      }
      if (target.medium.empty()) target.medium = "jpg";
      if (target.accent_hex == 0) target.accent_hex = 0x355C7D;
      if (target.matte_style.empty()) target.matte_style = ActiveMatte();
    }
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertArtwork(s, target) &&
           UpsertKv(s, "art.current_id", target.id) &&
           UpsertKv(s, "art.is_custom", target.is_custom ? "1" : "0") &&
           UpsertKv(s, "art.custom_path",
                    target.is_custom ? target.image_url : "") &&
           InsertActionLog(s, "Show", target.title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to display artwork"};
}

ActionResult ArtModel::ShowCustom(const std::string& file_path) {
  if (file_path.empty()) {
    return {false, "invalid: filePath is empty"};
  }
  if (file_path.find("..") != std::string::npos) {
    return {false, "rejected: path traversal not permitted"};
  }
  ArtworkItem custom;
  custom.id = "ART-CUSTOM";
  const auto slash = file_path.find_last_of('/');
  custom.title =
      (slash != std::string::npos) ? file_path.substr(slash + 1) : file_path;
  custom.artist = "My Photo";
  custom.year = 2026;
  custom.collection = "Custom Frame";
  custom.medium = "jpg";
  custom.image_url = file_path;
  custom.description = "Custom image displayed in Art Mode.";
  custom.accent_hex = 0x3A506B;
  custom.matte_style = ActiveMatte();
  custom.is_favorite = false;
  custom.is_custom = true;

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertArtwork(s, custom) &&
           UpsertKv(s, "art.current_id", custom.id) &&
           UpsertKv(s, "art.is_custom", "1") &&
           UpsertKv(s, "art.custom_path", file_path) &&
           InsertActionLog(s, "ShowCustom", file_path);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to save custom artwork"};
}

ActionResult ArtModel::AddToFavorites(const ArtworkItem& artwork) {
  if (artwork.id.empty() && artwork.title.empty()) {
    return {false, "invalid: artwork Id or Title is required"};
  }
  auto found = FindByIdOrTitle(artwork.id, artwork.title);
  ArtworkItem item = found.has_value() ? *found : artwork;
  if (item.id.empty()) {
    item.id = "ART-FAV-" + std::to_string(ListAll().size() + 1);
  }
  if (item.title.empty()) item.title = item.id;
  if (item.accent_hex == 0) item.accent_hex = 0x2B4C7E;
  if (item.matte_style.empty()) item.matte_style = ActiveMatte();
  item.is_favorite = true;

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertArtwork(s, item) &&
           InsertActionLog(s, "AddToFavorites", item.title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to add favorite"};
}

ActionResult ArtModel::RemoveFromFavorites(const ArtworkItem& artwork) {
  if (artwork.id.empty() && artwork.title.empty()) {
    return {false, "invalid: artwork Id or Title is required"};
  }
  auto found = FindByIdOrTitle(artwork.id, artwork.title);
  if (!found.has_value() || !found->is_favorite) {
    return {false, "rejected: artwork is not in favorites"};
  }
  found->is_favorite = false;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertArtwork(s, *found) &&
           InsertActionLog(s, "RemoveFromFavorites", found->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to remove favorite"};
}

std::string ArtModel::ActiveMatte() const {
  return store_.GetValue("art.matte_style").value_or("Shadowbox · Warm White");
}

bool ArtModel::SetActiveMatte(const std::string& matte_style) {
  if (matte_style.empty()) return false;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "art.matte_style", matte_style) &&
           InsertActionLog(s, "SetMatte", matte_style);
  });
}

std::string ArtModel::CustomPath() const {
  return store_.GetValue("art.custom_path").value_or("");
}

bool ArtModel::IsCustomActive() const {
  return store_.GetValue("art.is_custom").value_or("0") == "1";
}

bool ArtModel::RecordAction(const std::string& action_name,
                            const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertActionLog(s, action_name, detail);
  });
}

std::string ArtModel::LastAction() const {
  return store_.GetValue("art.last_action").value_or("ready");
}

std::string ArtModel::LastDetail() const {
  return store_.GetValue("art.last_detail").value_or("Art ready");
}

int ArtModel::ActionCount() const {
  const auto val = store_.GetValue("art.action_count");
  if (!val.has_value() || val->empty()) return 0;
  return std::atoi(val->c_str());
}

std::vector<ActionLogEntry> ArtModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT action_name, detail, updated_at FROM action_log "
          "ORDER BY id DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return out;
}

}  // namespace art_domain
