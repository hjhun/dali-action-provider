#include "model/video_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace video_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS videos (
  id               TEXT PRIMARY KEY,
  title            TEXT NOT NULL,
  content_type     TEXT NOT NULL DEFAULT 'movie',
  source_type      TEXT NOT NULL DEFAULT 'vod',
  file_path        TEXT NOT NULL DEFAULT '',
  storage_type     TEXT NOT NULL DEFAULT 'internal',
  running_time_sec INTEGER NOT NULL DEFAULT 0,
  genres           TEXT NOT NULL DEFAULT '',
  age_rating       TEXT NOT NULL DEFAULT '',
  release_date     TEXT NOT NULL DEFAULT '',
  score            REAL NOT NULL DEFAULT 0,
  synopsis         TEXT NOT NULL DEFAULT '',
  cast_list        TEXT NOT NULL DEFAULT '',
  director_list    TEXT NOT NULL DEFAULT '',
  writer_list      TEXT NOT NULL DEFAULT '',
  price_type       TEXT NOT NULL DEFAULT 'subscription',
  series_id        TEXT NOT NULL DEFAULT '',
  season_number    INTEGER NOT NULL DEFAULT 0,
  episode_number   INTEGER NOT NULL DEFAULT 0,
  provider         TEXT NOT NULL DEFAULT 'tvplus',
  in_watchlist     INTEGER NOT NULL DEFAULT 0,
  accent_hex       INTEGER NOT NULL DEFAULT 1981023
);
CREATE TABLE IF NOT EXISTS series (
  id             TEXT PRIMARY KEY,
  title          TEXT NOT NULL,
  genres         TEXT NOT NULL DEFAULT '',
  cast_list      TEXT NOT NULL DEFAULT '',
  director_list  TEXT NOT NULL DEFAULT '',
  writer_list    TEXT NOT NULL DEFAULT '',
  age_rating     TEXT NOT NULL DEFAULT '',
  release_date   TEXT NOT NULL DEFAULT '',
  score          REAL NOT NULL DEFAULT 0,
  synopsis       TEXT NOT NULL DEFAULT '',
  season_count   INTEGER NOT NULL DEFAULT 1,
  episode_count  INTEGER NOT NULL DEFAULT 0,
  price_type     TEXT NOT NULL DEFAULT 'subscription',
  in_watchlist   INTEGER NOT NULL DEFAULT 0,
  accent_hex     INTEGER NOT NULL DEFAULT 2508371
);
CREATE TABLE IF NOT EXISTS epg_programs (
  id               INTEGER PRIMARY KEY AUTOINCREMENT,
  channel          TEXT NOT NULL,
  service_name     TEXT NOT NULL,
  title            TEXT NOT NULL,
  utc_start_time   INTEGER NOT NULL,
  iso_start_time   TEXT NOT NULL,
  duration_seconds INTEGER NOT NULL,
  genre            TEXT NOT NULL DEFAULT ''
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

std::string JoinCsv(const std::vector<std::string>& items) {
  std::ostringstream oss;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) oss << '|';
    oss << items[i];
  }
  return oss.str();
}

std::vector<std::string> SplitCsv(const std::string& s) {
  std::vector<std::string> out;
  if (s.empty()) return out;
  std::stringstream ss(s);
  std::string part;
  while (std::getline(ss, part, '|')) {
    if (!part.empty()) out.push_back(part);
  }
  return out;
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

template <size_t N>
bool IsOneOf(const std::string& val, const std::array<const char*, N>& opts) {
  return std::find(opts.begin(), opts.end(), val) != opts.end();
}

VideoItem ReadVideo(sqlite3_stmt* stmt) {
  VideoItem v;
  v.id = ReadColText(stmt, 0);
  v.title = ReadColText(stmt, 1);
  v.content_type = ReadColText(stmt, 2);
  v.source_type = ReadColText(stmt, 3);
  v.file_path = ReadColText(stmt, 4);
  v.storage_type = ReadColText(stmt, 5);
  v.running_time_sec = sqlite3_column_int(stmt, 6);
  v.genres = SplitCsv(ReadColText(stmt, 7));
  v.age_rating = ReadColText(stmt, 8);
  v.release_date = ReadColText(stmt, 9);
  v.score = sqlite3_column_double(stmt, 10);
  v.synopsis = ReadColText(stmt, 11);
  v.cast = SplitCsv(ReadColText(stmt, 12));
  v.director = SplitCsv(ReadColText(stmt, 13));
  v.writer = SplitCsv(ReadColText(stmt, 14));
  v.price_type = ReadColText(stmt, 15);
  v.series_id = ReadColText(stmt, 16);
  v.season_number = sqlite3_column_int(stmt, 17);
  v.episode_number = sqlite3_column_int(stmt, 18);
  v.provider = ReadColText(stmt, 19);
  v.in_watchlist = sqlite3_column_int(stmt, 20) != 0;
  v.accent_hex = static_cast<uint32_t>(sqlite3_column_int64(stmt, 21));
  return v;
}

SeriesItem ReadSeries(sqlite3_stmt* stmt) {
  SeriesItem s;
  s.id = ReadColText(stmt, 0);
  s.title = ReadColText(stmt, 1);
  s.genres = SplitCsv(ReadColText(stmt, 2));
  s.cast = SplitCsv(ReadColText(stmt, 3));
  s.director = SplitCsv(ReadColText(stmt, 4));
  s.writer = SplitCsv(ReadColText(stmt, 5));
  s.age_rating = ReadColText(stmt, 6);
  s.release_date = ReadColText(stmt, 7);
  s.score = sqlite3_column_double(stmt, 8);
  s.synopsis = ReadColText(stmt, 9);
  s.season_count = sqlite3_column_int(stmt, 10);
  s.episode_count = sqlite3_column_int(stmt, 11);
  s.price_type = ReadColText(stmt, 12);
  s.in_watchlist = sqlite3_column_int(stmt, 13) != 0;
  s.accent_hex = static_cast<uint32_t>(sqlite3_column_int64(stmt, 14));
  return s;
}

}  // namespace

VideoModel::VideoModel(action_common::StateStore& store) : store_(store) {}

bool VideoModel::UpsertKv(action_common::StateStore& s, const char* key,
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

bool VideoModel::InsertActionLog(action_common::StateStore& s,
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
  return UpsertKv(s, "video.last_action", action_name) &&
         UpsertKv(s, "video.last_detail", detail) &&
         UpsertKv(s, "video.action_count", std::to_string(ActionCount() + 1));
}

bool VideoModel::UpsertVideo(action_common::StateStore& s, const VideoItem& v) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO videos(id,title,content_type,source_type,"
          "file_path,storage_type,running_time_sec,genres,age_rating,"
          "release_date,score,synopsis,cast_list,director_list,writer_list,"
          "price_type,series_id,season_number,episode_number,provider,"
          "in_watchlist,accent_hex) VALUES "
          "(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,"
          "?19,?20,?21,?22);",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, v.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, v.title.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, v.content_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, v.source_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, v.file_path.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, v.storage_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 7, v.running_time_sec);
  const std::string genres = JoinCsv(v.genres);
  sqlite3_bind_text(stmt, 8, genres.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 9, v.age_rating.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 10, v.release_date.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_double(stmt, 11, v.score);
  sqlite3_bind_text(stmt, 12, v.synopsis.c_str(), -1, SQLITE_TRANSIENT);
  const std::string cast = JoinCsv(v.cast);
  const std::string dir = JoinCsv(v.director);
  const std::string wri = JoinCsv(v.writer);
  sqlite3_bind_text(stmt, 13, cast.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 14, dir.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 15, wri.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 16, v.price_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 17, v.series_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 18, v.season_number);
  sqlite3_bind_int(stmt, 19, v.episode_number);
  sqlite3_bind_text(stmt, 20, v.provider.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 21, v.in_watchlist ? 1 : 0);
  sqlite3_bind_int64(stmt, 22, static_cast<sqlite3_int64>(v.accent_hex));
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool VideoModel::UpsertSeries(action_common::StateStore& s,
                              const SeriesItem& sr) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO series(id,title,genres,cast_list,"
          "director_list,writer_list,age_rating,release_date,score,synopsis,"
          "season_count,episode_count,price_type,in_watchlist,accent_hex) "
          "VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15);",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, sr.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, sr.title.c_str(), -1, SQLITE_TRANSIENT);
  const std::string g = JoinCsv(sr.genres);
  const std::string c = JoinCsv(sr.cast);
  const std::string d = JoinCsv(sr.director);
  const std::string w = JoinCsv(sr.writer);
  sqlite3_bind_text(stmt, 3, g.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, c.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, d.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, w.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 7, sr.age_rating.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 8, sr.release_date.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_double(stmt, 9, sr.score);
  sqlite3_bind_text(stmt, 10, sr.synopsis.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 11, sr.season_count);
  sqlite3_bind_int(stmt, 12, sr.episode_count);
  sqlite3_bind_text(stmt, 13, sr.price_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 14, sr.in_watchlist ? 1 : 0);
  sqlite3_bind_int64(stmt, 15, static_cast<sqlite3_int64>(sr.accent_hex));
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool VideoModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("video.v3_seeded") == "1") return true;

  const std::vector<SeriesItem> series_seeds = {
      {"SER-001",
       "Horizon Station",
       {"Sci-Fi", "Drama"},
       {"Maya Lin", "Daniel Park"},
       {"Claire Sato"},
       {"Jonah Kim"},
       "15",
       "2025-09-12",
       4.6,
       "A deep-space relay crew decodes a signal arriving from their own "
       "future.",
       1,
       2,
       "subscription",
       true,
       0x1D3557},
      {"SER-002",
       "Seoul Noir",
       {"Thriller", "Mystery"},
       {"Minho Kang", "Jisoo Seo"},
       {"Haejun Choi"},
       {"Minji Han"},
       "19",
       "2026-02-04",
       4.4,
       "An architect traces vanishing city blueprints across neon-lit alleys.",
       1,
       2,
       "subscription",
       false,
       0x3D2C4E},
  };

  const std::vector<VideoItem> video_seeds = {
      {"VID-001",
       "Interstellar Echo",
       "movie",
       "vod",
       "",
       "internal",
       7620,
       {"Sci-Fi", "Adventure"},
       "12",
       "2025-11-20",
       4.7,
       "Two pilots cross a fractured starfield to reopen Earth's last beacon.",
       {"Elena Vance", "Marcus Cole"},
       {"David Yoon"},
       {"Sarah Lee"},
       "subscription",
       "",
       0,
       0,
       "tvplus",
       true,
       0x1E3A5F},
      {"VID-002",
       "Autumn in Jeju",
       "movie",
       "vod",
       "",
       "internal",
       6180,
       {"Drama", "Romance"},
       "all",
       "2024-10-08",
       4.3,
       "A ceramicist returns to Jeju Island for one quiet harvest season.",
       {"Sora Jung", "Taehyun Im"},
       {"Bora Shin"},
       {"Bora Shin"},
       "free",
       "",
       0,
       0,
       "tvplus",
       true,
       0x2E6F5E},
      {"VID-003",
       "Pacific Drift",
       "movie",
       "local",
       "/opt/usr/home/owner/media/Movies/pacific_drift.mp4",
       "internal",
       5400,
       {"Documentary", "Nature"},
       "all",
       "2026-01-15",
       4.5,
       "Ultra-HD ocean voyage following migratory currents across the Pacific.",
       {"Narrated by David K."},
       {"Hannah Park"},
       {},
       "free",
       "",
       0,
       0,
       "local",
       false,
       0x0F4C5C},
      {"VID-004",
       "First Light",
       "episode",
       "vod",
       "",
       "internal",
       3120,
       {"Sci-Fi", "Drama"},
       "15",
       "2025-09-12",
       4.5,
       "The relay receives a timestamped broadcast seven years ahead of "
       "schedule.",
       {"Maya Lin", "Daniel Park"},
       {"Claire Sato"},
       {"Jonah Kim"},
       "subscription",
       "SER-001",
       1,
       1,
       "tvplus",
       false,
       0x1D3557},
      {"VID-005",
       "Dead Orbit",
       "episode",
       "vod",
       "",
       "internal",
       3240,
       {"Sci-Fi", "Drama"},
       "15",
       "2025-09-19",
       4.7,
       "Station power drops as the crew tracks the duplicate telemetry.",
       {"Maya Lin", "Daniel Park"},
       {"Claire Sato"},
       {"Jonah Kim"},
       "subscription",
       "SER-001",
       1,
       2,
       "tvplus",
       false,
       0x243B53},
      {"VID-006",
       "Glass Alley",
       "episode",
       "vod",
       "",
       "internal",
       3000,
       {"Thriller", "Mystery"},
       "19",
       "2026-02-04",
       4.3,
       "A missing floor plan links three downtown towers built in 1998.",
       {"Minho Kang", "Jisoo Seo"},
       {"Haejun Choi"},
       {"Minji Han"},
       "subscription",
       "SER-002",
       1,
       1,
       "netflix",
       false,
       0x3D2C4E},
      {"VID-007",
       "Night Ferry",
       "episode",
       "vod",
       "",
       "internal",
       3180,
       {"Thriller", "Mystery"},
       "19",
       "2026-02-11",
       4.5,
       "A witness boards the last ferry out of Incheon with a sealed ledger.",
       {"Minho Kang", "Jisoo Seo"},
       {"Haejun Choi"},
       {"Minji Han"},
       "subscription",
       "SER-002",
       1,
       2,
       "netflix",
       false,
       0x4A315A},
      {"VID-008", "KBS1 Live News",
       "other",   "live",
       "",        "internal",
       0,         {"News", "Live"},
       "all",     "2026-12-20",
       4.2,       "Live national news and weather briefing on channel 9-1.",
       {},        {},
       {},        "free",
       "",        0,
       0,         "broadcast",
       false,     0x7A2E2E},
  };

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    for (const auto& sr : series_seeds) {
      if (!UpsertSeries(s, sr)) return false;
    }
    for (const auto& v : video_seeds) {
      if (!UpsertVideo(s, v)) return false;
    }
    const bool epg = s.Exec(
        "INSERT INTO epg_programs(channel, service_name, title, "
        "utc_start_time, iso_start_time, duration_seconds, genre) VALUES "
        "('9-1','KBS1','Morning News "
        "Desk',1797724800,'2026-12-20T00:00:00Z',3600,'News'),"
        "('9-1','KBS1','Documentary "
        "Korea',1797728400,'2026-12-20T01:00:00Z',3600,'Documentary'),"
        "('7-1','KBS2','Music Stage "
        "Live',1797724800,'2026-12-20T00:00:00Z',5400,'Music'),"
        "('505','TV Plus Cinema','Sci-Fi "
        "Classics',1797724800,'2026-12-20T00:00:00Z',7200,'Movie');");
    if (!epg) return false;
    return UpsertKv(s, "video.v3_seeded", "1") &&
           UpsertKv(s, "video.seeded", "1") &&
           UpsertKv(s, "video.current_id", "VID-001") &&
           UpsertKv(s, "video.status", "playing") &&
           UpsertKv(s, "video.position_sec", "1840") &&
           UpsertKv(s, "video.shuffle", "off") &&
           UpsertKv(s, "video.repeat", "off") &&
           UpsertKv(s, "video.speed", "1.0") &&
           UpsertKv(s, "video.playback_mode", "video") &&
           UpsertKv(s, "video.subtitle_enabled", "1") &&
           UpsertKv(s, "video.subtitle_lang", "en") &&
           UpsertKv(s, "video.last_action", "ready") &&
           UpsertKv(s, "video.last_detail", "Samsung Video ready") &&
           UpsertKv(s, "video.action_count", "0");
  });
}

PlaybackState VideoModel::GetPlaybackState() const {
  PlaybackState st;
  st.current_id = store_.GetValue("video.current_id").value_or("VID-001");
  st.status = store_.GetValue("video.status").value_or("paused");
  st.position_sec =
      std::atoi(store_.GetValue("video.position_sec").value_or("0").c_str());
  st.shuffle = store_.GetValue("video.shuffle").value_or("off");
  st.repeat = store_.GetValue("video.repeat").value_or("off");
  st.speed = store_.GetValue("video.speed").value_or("1.0");
  st.playback_mode = store_.GetValue("video.playback_mode").value_or("video");
  st.subtitle_enabled =
      store_.GetValue("video.subtitle_enabled").value_or("1") == "1";
  st.subtitle_lang = store_.GetValue("video.subtitle_lang").value_or("en");
  return st;
}

std::optional<VideoItem> VideoModel::FindVideo(const std::string& id,
                                               const std::string& title) const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id,title,content_type,source_type,file_path,storage_type,"
      "running_time_sec,genres,age_rating,release_date,score,synopsis,"
      "cast_list,director_list,writer_list,price_type,series_id,season_number,"
      "episode_number,provider,in_watchlist,accent_hex FROM videos ";
  if (!id.empty()) {
    const std::string q = std::string(sql) + "WHERE id=?1 LIMIT 1;";
    if (sqlite3_prepare_v2(db, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadVideo(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  if (!title.empty()) {
    const std::string q =
        std::string(sql) + "WHERE lower(title)=lower(?1) LIMIT 1;";
    if (sqlite3_prepare_v2(db, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, title.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadVideo(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  return std::nullopt;
}

std::optional<SeriesItem> VideoModel::FindSeries(
    const std::string& id, const std::string& title) const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id,title,genres,cast_list,director_list,writer_list,age_rating,"
      "release_date,score,synopsis,season_count,episode_count,price_type,"
      "in_watchlist,accent_hex FROM series ";
  if (!id.empty()) {
    const std::string q = std::string(sql) + "WHERE id=?1 LIMIT 1;";
    if (sqlite3_prepare_v2(db, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadSeries(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  if (!title.empty()) {
    const std::string q =
        std::string(sql) + "WHERE lower(title)=lower(?1) LIMIT 1;";
    if (sqlite3_prepare_v2(db, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, title.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadSeries(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  return std::nullopt;
}

std::optional<VideoItem> VideoModel::GetCurrentVideo() const {
  const auto st = GetPlaybackState();
  return FindVideo(st.current_id, "");
}

std::vector<VideoItem> VideoModel::ListVideos() const {
  std::vector<VideoItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,title,content_type,source_type,file_path,storage_type,"
          "running_time_sec,genres,age_rating,release_date,score,synopsis,"
          "cast_list,director_list,writer_list,price_type,series_id,"
          "season_number,episode_number,provider,in_watchlist,accent_hex "
          "FROM videos ORDER BY id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadVideo(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<SeriesItem> VideoModel::ListSeries() const {
  std::vector<SeriesItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,title,genres,cast_list,director_list,writer_list,"
          "age_rating,release_date,score,synopsis,season_count,episode_count,"
          "price_type,in_watchlist,accent_hex FROM series ORDER BY id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadSeries(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<VideoItem> VideoModel::GetSeriesEpisodes(
    const std::string& series_id_or_title) const {
  std::vector<VideoItem> out;
  const auto sr = FindSeries(series_id_or_title, series_id_or_title);
  const std::string sid = sr ? sr->id : series_id_or_title;
  for (const auto& v : ListVideos()) {
    if (v.series_id == sid) out.push_back(v);
  }
  return out;
}

std::vector<VideoItem> VideoModel::SearchVideos(const std::string& keyword,
                                                const std::string& genre,
                                                const std::string& source_type,
                                                bool watchlist_only,
                                                int limit) const {
  std::vector<VideoItem> out;
  const std::string kw = ToLower(keyword);
  const std::string gn = ToLower(genre);
  const std::string src = ToLower(source_type);
  const int cap = std::max(1, std::min(100, limit));
  for (const auto& v : ListVideos()) {
    if (watchlist_only && !v.in_watchlist) continue;
    if (!src.empty() && ToLower(v.source_type) != src) continue;
    if (!gn.empty()) {
      bool gmatch = false;
      for (const auto& g : v.genres) {
        if (ToLower(g).find(gn) != std::string::npos) gmatch = true;
      }
      if (!gmatch) continue;
    }
    if (!kw.empty()) {
      const bool hit =
          ToLower(v.title).find(kw) != std::string::npos ||
          ToLower(v.synopsis).find(kw) != std::string::npos ||
          ToLower(JoinCsv(v.genres)).find(kw) != std::string::npos ||
          ToLower(JoinCsv(v.cast)).find(kw) != std::string::npos ||
          ToLower(JoinCsv(v.director)).find(kw) != std::string::npos;
      if (!hit) continue;
    }
    out.push_back(v);
    if (static_cast<int>(out.size()) >= cap) break;
  }
  return out;
}

std::vector<SeriesItem> VideoModel::SearchSeries(const std::string& keyword,
                                                 const std::string& genre,
                                                 int limit) const {
  std::vector<SeriesItem> out;
  const std::string kw = ToLower(keyword);
  const std::string gn = ToLower(genre);
  const int cap = std::max(1, std::min(100, limit));
  for (const auto& s : ListSeries()) {
    if (!gn.empty()) {
      bool gmatch = false;
      for (const auto& g : s.genres) {
        if (ToLower(g).find(gn) != std::string::npos) gmatch = true;
      }
      if (!gmatch) continue;
    }
    if (!kw.empty() && ToLower(s.title).find(kw) == std::string::npos &&
        ToLower(s.synopsis).find(kw) == std::string::npos) {
      continue;
    }
    out.push_back(s);
    if (static_cast<int>(out.size()) >= cap) break;
  }
  return out;
}

std::vector<VideoItem> VideoModel::WatchlistVideos() const {
  return SearchVideos("", "", "", true, 100);
}

std::vector<SeriesItem> VideoModel::WatchlistSeries() const {
  std::vector<SeriesItem> out;
  for (const auto& s : ListSeries()) {
    if (s.in_watchlist) out.push_back(s);
  }
  return out;
}

ActionResult VideoModel::PlayItem(const std::string& id,
                                  const std::string& title,
                                  const std::string& content_type) {
  if (id.empty() && title.empty()) {
    return {false, "invalid: playable Id or Title required"};
  }
  auto found = FindVideo(id, title);
  if (!found.has_value()) {
    const auto sr = FindSeries(id, title);
    if (sr.has_value()) {
      const auto eps = GetSeriesEpisodes(sr->id);
      if (!eps.empty()) found = eps.front();
    }
  }
  VideoItem target;
  if (found.has_value()) {
    target = *found;
  } else {
    target.id = id.empty() ? "VID-EXT" : id;
    target.title = title.empty() ? target.id : title;
    target.content_type = content_type.empty() ? "movie" : content_type;
    target.source_type = "vod";
    target.running_time_sec = 5400;
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertVideo(s, target) &&
           UpsertKv(s, "video.current_id", target.id) &&
           UpsertKv(s, "video.status", "playing") &&
           UpsertKv(s, "video.position_sec", "0") &&
           InsertActionLog(s, "Play", target.title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to start playback"};
}

ActionResult VideoModel::PlayFile(const std::string& path,
                                  const std::string& storage_type) {
  if (path.empty()) return {false, "invalid: file path is empty"};
  if (path.find("..") != std::string::npos) {
    return {false, "rejected: path traversal not permitted"};
  }
  const auto slash = path.find_last_of('/');
  VideoItem file;
  file.id = "VID-FILE";
  file.title = (slash != std::string::npos) ? path.substr(slash + 1) : path;
  file.content_type = "other";
  file.source_type = "local";
  file.file_path = path;
  file.storage_type = storage_type.empty() ? "internal" : storage_type;
  file.running_time_sec = 3600;
  file.provider = "local";
  file.accent_hex = 0x0F4C5C;

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertVideo(s, file) && UpsertKv(s, "video.current_id", file.id) &&
           UpsertKv(s, "video.status", "playing") &&
           UpsertKv(s, "video.position_sec", "0") &&
           InsertActionLog(s, "PlayFile", path);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to play local file"};
}

ActionResult VideoModel::SearchAndPlay(const std::string& utterance,
                                       VideoItem* out_item) {
  if (utterance.empty()) return {false, "invalid: utterance is empty"};
  auto matches = SearchVideos(utterance, "", "", false, 1);
  if (matches.empty()) {
    // Fallback to series search
    auto sr = SearchSeries(utterance, "", 1);
    if (!sr.empty()) {
      const auto eps = GetSeriesEpisodes(sr[0].id);
      if (!eps.empty()) matches.push_back(eps[0]);
    }
  }
  if (matches.empty()) {
    return {false, "unavailable: no matching video for '" + utterance + "'"};
  }
  const auto res =
      PlayItem(matches[0].id, matches[0].title, matches[0].content_type);
  if (res.success && out_item) *out_item = matches[0];
  return res;
}

ActionResult VideoModel::Control(const std::string& operation,
                                 std::optional<int> offset,
                                 std::optional<int> position) {
  static constexpr std::array<const char*, 10> kOps = {
      "play",         "pause",         "stop",      "rewind",
      "fast_forward", "item_previous", "item_next", "skip_backward",
      "skip_forward", "seek"};
  if (!IsOneOf(operation, kOps)) {
    return {false, "invalid: unsupported playback operation " + operation};
  }
  auto st = GetPlaybackState();
  const auto cur = GetCurrentVideo();
  const int duration = cur ? cur->running_time_sec : 7200;
  const auto all = ListVideos();

  if (operation == "play") {
    st.status = "playing";
  } else if (operation == "pause") {
    st.status = "paused";
  } else if (operation == "stop") {
    st.status = "stopped";
    st.position_sec = 0;
  } else if (operation == "seek") {
    st.position_sec = std::max(0, std::min(duration > 0 ? duration : 7200,
                                           position.value_or(st.position_sec)));
  } else if (operation == "skip_forward" || operation == "fast_forward") {
    st.position_sec = std::min(duration > 0 ? duration : 7200,
                               st.position_sec + offset.value_or(30));
  } else if (operation == "skip_backward" || operation == "rewind") {
    st.position_sec = std::max(0, st.position_sec - offset.value_or(30));
  } else if ((operation == "item_next" || operation == "item_previous") &&
             !all.empty()) {
    size_t idx = 0;
    for (size_t i = 0; i < all.size(); ++i) {
      if (all[i].id == st.current_id) {
        idx = i;
        break;
      }
    }
    const size_t next = (operation == "item_next")
                            ? (idx + 1) % all.size()
                            : (idx + all.size() - 1) % all.size();
    st.current_id = all[next].id;
    st.position_sec = 0;
    st.status = "playing";
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "video.current_id", st.current_id) &&
           UpsertKv(s, "video.status", st.status) &&
           UpsertKv(s, "video.position_sec", std::to_string(st.position_sec)) &&
           InsertActionLog(s, "Control", operation);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to apply control"};
}

ActionResult VideoModel::SetPlaybackState(
    const std::optional<std::string>& shuffle,
    const std::optional<std::string>& repeat,
    const std::optional<std::string>& speed) {
  static constexpr std::array<const char*, 2> kShuffle = {"on", "off"};
  static constexpr std::array<const char*, 3> kRepeat = {"off", "one", "all"};
  static constexpr std::array<const char*, 8> kSpeed = {
      "0.25", "0.5", "0.75", "1.0", "1.25", "1.5", "1.75", "2.0"};
  if (shuffle && !IsOneOf(*shuffle, kShuffle)) {
    return {false, "invalid: bad shuffle value"};
  }
  if (repeat && !IsOneOf(*repeat, kRepeat)) {
    return {false, "invalid: bad repeat value"};
  }
  if (speed && !IsOneOf(*speed, kSpeed)) {
    return {false, "invalid: bad speed value"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (shuffle && !UpsertKv(s, "video.shuffle", *shuffle)) return false;
    if (repeat && !UpsertKv(s, "video.repeat", *repeat)) return false;
    if (speed && !UpsertKv(s, "video.speed", *speed)) return false;
    return InsertActionLog(s, "SetState", "speed=" + speed.value_or("keep"));
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to update state"};
}

ActionResult VideoModel::SetSubtitle(
    bool enabled, const std::optional<std::string>& language) {
  const std::string lang =
      language.value_or(store_.GetValue("video.subtitle_lang").value_or("en"));
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "video.subtitle_enabled", enabled ? "1" : "0") &&
           UpsertKv(s, "video.subtitle_lang", lang) &&
           InsertActionLog(s, "SetSubtitle", (enabled ? "on:" : "off:") + lang);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to update subtitle"};
}

ActionResult VideoModel::AddToWatchlist(const std::string& id,
                                        const std::string& title) {
  if (id.empty() && title.empty()) {
    return {false, "invalid: item Id or Title required"};
  }
  if (auto v = FindVideo(id, title)) {
    v->in_watchlist = true;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertVideo(s, *v) &&
             InsertActionLog(s, "AddToWatchlist", v->title);
    });
    return ok ? ActionResult{true, ""}
              : ActionResult{false, "rejected: db error"};
  }
  if (auto sr = FindSeries(id, title)) {
    sr->in_watchlist = true;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertSeries(s, *sr) &&
             InsertActionLog(s, "AddToWatchlist", sr->title);
    });
    return ok ? ActionResult{true, ""}
              : ActionResult{false, "rejected: db error"};
  }
  return {false, "unavailable: item not found"};
}

ActionResult VideoModel::RemoveFromWatchlist(const std::string& id,
                                             const std::string& title) {
  if (id.empty() && title.empty()) {
    return {false, "invalid: item Id or Title required"};
  }
  if (auto v = FindVideo(id, title)) {
    if (!v->in_watchlist) {
      return {false, "rejected: item not in watchlist"};
    }
    v->in_watchlist = false;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertVideo(s, *v) &&
             InsertActionLog(s, "RemoveFromWatchlist", v->title);
    });
    return ok ? ActionResult{true, ""}
              : ActionResult{false, "rejected: db error"};
  }
  if (auto sr = FindSeries(id, title)) {
    if (!sr->in_watchlist) {
      return {false, "rejected: series not in watchlist"};
    }
    sr->in_watchlist = false;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertSeries(s, *sr) &&
             InsertActionLog(s, "RemoveFromWatchlist", sr->title);
    });
    return ok ? ActionResult{true, ""}
              : ActionResult{false, "rejected: db error"};
  }
  return {false, "unavailable: item not found"};
}

std::vector<EpgEntry> VideoModel::ListPrograms(
    const std::string& channel, std::string& resolved_channel,
    std::string& service_name) const {
  std::vector<EpgEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  const std::string needle = ToLower(channel);
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT channel,service_name,title,utc_start_time,iso_start_time,"
          "duration_seconds,genre FROM epg_programs ORDER BY utc_start_time;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    EpgEntry e{ReadColText(stmt, 0), ReadColText(stmt, 1),
               ReadColText(stmt, 2), sqlite3_column_int64(stmt, 3),
               ReadColText(stmt, 4), sqlite3_column_int(stmt, 5),
               ReadColText(stmt, 6)};
    if (needle.empty() || ToLower(e.channel) == needle ||
        ToLower(e.service_name).find(needle) != std::string::npos) {
      if (resolved_channel.empty()) {
        resolved_channel = e.channel;
        service_name = e.service_name;
      }
      out.push_back(std::move(e));
    }
  }
  sqlite3_finalize(stmt);
  if (resolved_channel.empty()) {
    resolved_channel = channel.empty() ? "9-1" : channel;
    service_name = "KBS1";
  }
  return out;
}

bool VideoModel::RecordAction(const std::string& action_name,
                              const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertActionLog(s, action_name, detail);
  });
}

std::string VideoModel::LastAction() const {
  return store_.GetValue("video.last_action").value_or("ready");
}

std::string VideoModel::LastDetail() const {
  return store_.GetValue("video.last_detail").value_or("Video ready");
}

int VideoModel::ActionCount() const {
  const auto val = store_.GetValue("video.action_count");
  return (val && !val->empty()) ? std::atoi(val->c_str()) : 0;
}

std::vector<ActionLogEntry> VideoModel::RecentActions(int limit) const {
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

}  // namespace video_domain
