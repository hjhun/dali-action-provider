#include "model/music_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace music_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS tracks (
  id             TEXT PRIMARY KEY,
  title          TEXT NOT NULL,
  artists        TEXT NOT NULL DEFAULT '',
  album_id       TEXT NOT NULL DEFAULT '',
  album_title    TEXT NOT NULL DEFAULT '',
  running_time   INTEGER NOT NULL DEFAULT 210,
  genres         TEXT NOT NULL DEFAULT '',
  track_number   INTEGER NOT NULL DEFAULT 1,
  file_path      TEXT NOT NULL DEFAULT '',
  storage_type   TEXT NOT NULL DEFAULT 'internal',
  affinity       TEXT NOT NULL DEFAULT 'unset',
  in_library     INTEGER NOT NULL DEFAULT 1,
  last_played_at TEXT NOT NULL DEFAULT '',
  accent_hex     INTEGER NOT NULL DEFAULT 1920728
);
CREATE TABLE IF NOT EXISTS albums (
  id           TEXT PRIMARY KEY,
  title        TEXT NOT NULL,
  artists      TEXT NOT NULL DEFAULT '',
  release_date TEXT NOT NULL DEFAULT '',
  affinity     TEXT NOT NULL DEFAULT 'unset',
  track_count  INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS artists (
  id     TEXT PRIMARY KEY,
  name   TEXT NOT NULL,
  genres TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS playlists (
  id       TEXT PRIMARY KEY,
  title    TEXT NOT NULL,
  owner    TEXT NOT NULL DEFAULT 'Me',
  affinity TEXT NOT NULL DEFAULT 'unset'
);
CREATE TABLE IF NOT EXISTS playlist_tracks (
  playlist_id TEXT NOT NULL,
  track_id    TEXT NOT NULL,
  position    INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (playlist_id, track_id)
);
CREATE TABLE IF NOT EXISTS queue_items (
  seq      INTEGER PRIMARY KEY AUTOINCREMENT,
  track_id TEXT NOT NULL UNIQUE
);
CREATE TABLE IF NOT EXISTS stations (
  id        TEXT PRIMARY KEY,
  name      TEXT NOT NULL,
  seed      TEXT NOT NULL DEFAULT '',
  seed_type TEXT NOT NULL DEFAULT 'genre',
  is_live   INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS podcasts (
  id         TEXT PRIMARY KEY,
  title      TEXT NOT NULL,
  publisher  TEXT NOT NULL DEFAULT '',
  synopsis   TEXT NOT NULL DEFAULT '',
  genres     TEXT NOT NULL DEFAULT '',
  in_library INTEGER NOT NULL DEFAULT 1
);
CREATE TABLE IF NOT EXISTS podcast_episodes (
  id              TEXT PRIMARY KEY,
  show_id         TEXT NOT NULL,
  title           TEXT NOT NULL,
  synopsis        TEXT NOT NULL DEFAULT '',
  release_date    TEXT NOT NULL DEFAULT '',
  running_time    INTEGER NOT NULL DEFAULT 1800,
  play_state      TEXT NOT NULL DEFAULT 'unplayed',
  resume_position INTEGER NOT NULL DEFAULT 0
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

TrackItem ReadTrack(sqlite3_stmt* stmt) {
  TrackItem t;
  t.id = ReadColText(stmt, 0);
  t.title = ReadColText(stmt, 1);
  t.artists = SplitCsv(ReadColText(stmt, 2));
  t.album_id = ReadColText(stmt, 3);
  t.album_title = ReadColText(stmt, 4);
  t.running_time_sec = sqlite3_column_int(stmt, 5);
  t.genres = SplitCsv(ReadColText(stmt, 6));
  t.track_number = sqlite3_column_int(stmt, 7);
  t.file_path = ReadColText(stmt, 8);
  t.storage_type = ReadColText(stmt, 9);
  t.affinity = ReadColText(stmt, 10);
  t.in_library = sqlite3_column_int(stmt, 11) != 0;
  t.last_played_at = ReadColText(stmt, 12);
  t.accent_hex = static_cast<uint32_t>(sqlite3_column_int64(stmt, 13));
  return t;
}

}  // namespace

MusicModel::MusicModel(action_common::StateStore& store) : store_(store) {}

bool MusicModel::UpsertKv(action_common::StateStore& s, const char* key,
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

bool MusicModel::InsertActionLog(action_common::StateStore& s,
                                 const std::string& action_name,
                                 const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "music.last_action", action_name) &&
         UpsertKv(s, "music.last_detail", detail) &&
         UpsertKv(s, "music.action_count", std::to_string(ActionCount() + 1));
}

bool MusicModel::UpsertTrack(action_common::StateStore& s, const TrackItem& t) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO tracks(id,title,artists,album_id,album_title,"
          "running_time,genres,track_number,file_path,storage_type,affinity,"
          "in_library,last_played_at,accent_hex) VALUES "
          "(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14);",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return false;
  }
  const std::string art = JoinCsv(t.artists);
  const std::string gen = JoinCsv(t.genres);
  sqlite3_bind_text(stmt, 1, t.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, t.title.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, art.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, t.album_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, t.album_title.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 6, t.running_time_sec);
  sqlite3_bind_text(stmt, 7, gen.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 8, t.track_number);
  sqlite3_bind_text(stmt, 9, t.file_path.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 10, t.storage_type.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 11, t.affinity.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 12, t.in_library ? 1 : 0);
  sqlite3_bind_text(stmt, 13, t.last_played_at.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt, 14, static_cast<sqlite3_int64>(t.accent_hex));
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool MusicModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("music.v3_seeded") == "1") return true;

  const std::vector<TrackItem> tracks = {
      {"TRK-001",
       "Midnight Drive",
       {"Aria Kim"},
       "ALB-001",
       "Neon Echoes",
       234,
       {"Synthwave", "Indie"},
       1,
       "",
       "internal",
       "liked",
       true,
       "2026-12-20T00:10:00Z",
       0x3B82F6},
      {"TRK-002",
       "Seoul Rain",
       {"Jiwon Park"},
       "ALB-002",
       "Quiet Streets",
       198,
       {"K-Indie", "Lo-Fi"},
       1,
       "",
       "internal",
       "liked",
       true,
       "2026-12-19T22:15:00Z",
       0x10B981},
      {"TRK-003",
       "Blue Horizon",
       {"Nova Trio"},
       "ALB-003",
       "Coastal Jazz",
       262,
       {"Jazz", "Instrumental"},
       1,
       "",
       "internal",
       "unset",
       true,
       "2026-12-19T20:00:00Z",
       0x6366F1},
      {"TRK-004",
       "Glass Harbor",
       {"Aria Kim"},
       "ALB-001",
       "Neon Echoes",
       215,
       {"Synthwave", "Electronic"},
       2,
       "",
       "internal",
       "unset",
       true,
       "",
       0x0EA5E9},
      {"TRK-005",
       "Paper Lanterns",
       {"Jiwon Park"},
       "ALB-002",
       "Quiet Streets",
       185,
       {"K-Indie", "Acoustic"},
       2,
       "",
       "internal",
       "unset",
       false,
       "",
       0xF59E0B},
      {"TRK-006",
       "Morning Coffee",
       {"Nova Trio"},
       "ALB-003",
       "Coastal Jazz",
       240,
       {"Jazz", "Lo-Fi"},
       2,
       "/opt/usr/home/owner/media/Music/morning_coffee.mp3",
       "internal",
       "liked",
       true,
       "2026-12-19T08:00:00Z",
       0xEC4899},
  };

  return store_.RunInTransaction([&](action_common::StateStore& s) {
    for (const auto& t : tracks) {
      if (!UpsertTrack(s, t)) return false;
    }
    const bool ok = s.Exec(
        "INSERT OR IGNORE INTO "
        "albums(id,title,artists,release_date,affinity,track_count) VALUES "
        "('ALB-001','Neon Echoes','Aria Kim','2026-05-12','liked',2),"
        "('ALB-002','Quiet Streets','Jiwon Park','2025-11-03','unset',2),"
        "('ALB-003','Coastal Jazz','Nova Trio','2026-02-20','liked',2);"
        "INSERT OR IGNORE INTO artists(id,name,genres) VALUES "
        "('ART-001','Aria Kim','Synthwave|Indie'),"
        "('ART-002','Jiwon Park','K-Indie|Lo-Fi'),"
        "('ART-003','Nova Trio','Jazz|Instrumental');"
        "INSERT OR IGNORE INTO playlists(id,title,owner,affinity) VALUES "
        "('PL-001','Evening Focus','Me','liked'),"
        "('PL-002','Weekend Chill','Me','unset');"
        "INSERT OR IGNORE INTO playlist_tracks(playlist_id,track_id,position) "
        "VALUES "
        "('PL-001','TRK-001',1),('PL-001','TRK-002',2),('PL-001','TRK-003',3),"
        "('PL-002','TRK-004',1),('PL-002','TRK-006',2);"
        "INSERT OR IGNORE INTO queue_items(track_id) VALUES "
        "('TRK-001'),('TRK-002'),('TRK-003');"
        "INSERT OR IGNORE INTO stations(id,name,seed,seed_type,is_live) VALUES "
        "('STN-001','Chillhop Radio','Lo-Fi','genre',1),"
        "('STN-002','K-Indie Mix','Jiwon Park','artist',0);"
        "INSERT OR IGNORE INTO "
        "podcasts(id,title,publisher,synopsis,genres,in_library) VALUES "
        "('POD-001','Tech Signal','Open Media','Weekly systems engineering "
        "stories.','Technology',1),"
        "('POD-002','Design Notes','Studio Grid','Conversations on product "
        "craft and UI.','Design',1);"
        "INSERT OR IGNORE INTO "
        "podcast_episodes(id,show_id,title,synopsis,release_date,running_time,"
        "play_state,resume_position) VALUES "
        "('EP-001','POD-001','Embedded UI Architecture','Building 60fps C++ "
        "interfaces.','2026-12-15',1920,'in_progress',420),"
        "('EP-002','POD-001','SQLite WAL in Practice','Safe cross-process "
        "persistence.','2026-12-08',1680,'played',0),"
        "('EP-003','POD-002','One UI Spatial Rhythm','Corners, padding, and "
        "hierarchy.','2026-12-18',1500,'unplayed',0);");
    if (!ok) return false;
    return UpsertKv(s, "music.v3_seeded", "1") &&
           UpsertKv(s, "music.seeded", "1") &&
           UpsertKv(s, "music.current_type", "track") &&
           UpsertKv(s, "music.current_id", "TRK-001") &&
           UpsertKv(s, "music.context_type", "playlist") &&
           UpsertKv(s, "music.context_title", "Evening Focus") &&
           UpsertKv(s, "music.status", "playing") &&
           UpsertKv(s, "music.position_sec", "72") &&
           UpsertKv(s, "music.shuffle", "off") &&
           UpsertKv(s, "music.repeat", "all") &&
           UpsertKv(s, "music.speed", "1.0") &&
           UpsertKv(s, "music.last_action", "ready") &&
           UpsertKv(s, "music.last_detail", "Samsung Music ready") &&
           UpsertKv(s, "music.action_count", "0");
  });
}

PlaybackState MusicModel::GetPlaybackState() const {
  PlaybackState st;
  st.current_type = store_.GetValue("music.current_type").value_or("track");
  st.current_id = store_.GetValue("music.current_id").value_or("TRK-001");
  st.context_type = store_.GetValue("music.context_type").value_or("playlist");
  st.context_title =
      store_.GetValue("music.context_title").value_or("Evening Focus");
  st.status = store_.GetValue("music.status").value_or("playing");
  st.position_sec =
      std::atoi(store_.GetValue("music.position_sec").value_or("0").c_str());
  st.shuffle = store_.GetValue("music.shuffle").value_or("off");
  st.repeat = store_.GetValue("music.repeat").value_or("all");
  st.speed = store_.GetValue("music.speed").value_or("1.0");
  st.playback_mode = "audio";
  return st;
}

std::optional<TrackItem> MusicModel::FindTrack(const std::string& id,
                                               const std::string& title) const {
  sqlite3* db = store_.Handle();
  if (!db) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id,title,artists,album_id,album_title,running_time,genres,"
      "track_number,file_path,storage_type,affinity,in_library,last_played_at,"
      "accent_hex FROM tracks ";
  if (!id.empty()) {
    const std::string q = std::string(sql) + "WHERE id=?1 LIMIT 1;";
    if (sqlite3_prepare_v2(db, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
      sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
      if (sqlite3_step(stmt) == SQLITE_ROW) {
        auto out = ReadTrack(stmt);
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
        auto out = ReadTrack(stmt);
        sqlite3_finalize(stmt);
        return out;
      }
      sqlite3_finalize(stmt);
    }
  }
  return std::nullopt;
}

std::optional<TrackItem> MusicModel::GetCurrentTrack() const {
  const auto st = GetPlaybackState();
  if (st.current_type == "station") return std::nullopt;
  return FindTrack(st.current_id, "");
}

std::optional<StationItem> MusicModel::GetCurrentStation() const {
  const auto st = GetPlaybackState();
  if (st.current_type != "station") return std::nullopt;
  for (const auto& s : ListStations()) {
    if (s.id == st.current_id || ToLower(s.name) == ToLower(st.current_id)) {
      return s;
    }
  }
  return std::nullopt;
}

std::optional<PlaylistItem> MusicModel::FindPlaylist(
    const std::string& id, const std::string& title) const {
  for (const auto& p : ListPlaylists()) {
    if ((!id.empty() && p.id == id) ||
        (!title.empty() && ToLower(p.title) == ToLower(title))) {
      return p;
    }
  }
  return std::nullopt;
}

std::optional<PodcastShowItem> MusicModel::FindPodcastShow(
    const std::string& id, const std::string& title) const {
  for (const auto& p : ListPodcasts()) {
    if ((!id.empty() && p.id == id) ||
        (!title.empty() && ToLower(p.title) == ToLower(title))) {
      return p;
    }
  }
  return std::nullopt;
}

std::vector<TrackItem> MusicModel::ListTracks(bool library_only) const {
  std::vector<TrackItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      library_only
          ? "SELECT id,title,artists,album_id,album_title,running_time,genres,"
            "track_number,file_path,storage_type,affinity,in_library,"
            "last_played_at,accent_hex FROM tracks WHERE in_library=1 "
            "ORDER BY id ASC;"
          : "SELECT id,title,artists,album_id,album_title,running_time,genres,"
            "track_number,file_path,storage_type,affinity,in_library,"
            "last_played_at,accent_hex FROM tracks ORDER BY id ASC;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadTrack(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<TrackItem> MusicModel::RecentlyPlayed(int limit) const {
  std::vector<TrackItem> out;
  for (const auto& t : ListTracks(false)) {
    if (!t.last_played_at.empty()) out.push_back(t);
  }
  std::sort(out.begin(), out.end(), [](const TrackItem& a, const TrackItem& b) {
    return a.last_played_at > b.last_played_at;
  });
  if (static_cast<int>(out.size()) > std::max(1, limit)) {
    out.resize(static_cast<size_t>(std::max(1, limit)));
  }
  return out;
}

std::vector<AlbumItem> MusicModel::ListAlbums() const {
  std::vector<AlbumItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,title,artists,release_date,affinity,track_count "
          "FROM albums ORDER BY id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   SplitCsv(ReadColText(stmt, 2)), ReadColText(stmt, 3),
                   ReadColText(stmt, 4), sqlite3_column_int(stmt, 5)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ArtistItem> MusicModel::ListArtists() const {
  std::vector<ArtistItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT id,name,genres FROM artists ORDER BY id;",
                         -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   SplitCsv(ReadColText(stmt, 2))});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<PlaylistItem> MusicModel::ListPlaylists() const {
  std::vector<PlaylistItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT p.id,p.title,p.owner,p.affinity,"
          "(SELECT COUNT(*) FROM playlist_tracks pt WHERE pt.playlist_id=p.id) "
          "FROM playlists p ORDER BY p.id ASC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), ReadColText(stmt, 3),
                   sqlite3_column_int(stmt, 4)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<TrackItem> MusicModel::GetPlaylistTracks(
    const std::string& playlist_id_or_title) const {
  std::vector<TrackItem> out;
  const auto pl = FindPlaylist(playlist_id_or_title, playlist_id_or_title);
  if (!pl) return out;
  sqlite3* db = store_.Handle();
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT t.id,t.title,t.artists,t.album_id,t.album_title,"
          "t.running_time,t.genres,t.track_number,t.file_path,t.storage_type,"
          "t.affinity,t.in_library,t.last_played_at,t.accent_hex "
          "FROM playlist_tracks pt JOIN tracks t ON t.id=pt.track_id "
          "WHERE pt.playlist_id=?1 ORDER BY pt.position, pt.track_id;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  sqlite3_bind_text(stmt, 1, pl->id.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadTrack(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<TrackItem> MusicModel::GetQueue(int limit) const {
  std::vector<TrackItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT t.id,t.title,t.artists,t.album_id,t.album_title,"
          "t.running_time,t.genres,t.track_number,t.file_path,t.storage_type,"
          "t.affinity,t.in_library,t.last_played_at,t.accent_hex "
          "FROM queue_items q JOIN tracks t ON t.id=q.track_id "
          "ORDER BY q.seq ASC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  sqlite3_bind_int(stmt, 1, std::max(1, limit));
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadTrack(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<StationItem> MusicModel::ListStations() const {
  std::vector<StationItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,name,seed,seed_type,is_live FROM stations ORDER BY id;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), ReadColText(stmt, 3),
                   sqlite3_column_int(stmt, 4) != 0});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<PodcastShowItem> MusicModel::ListPodcasts() const {
  std::vector<PodcastShowItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT p.id,p.title,p.publisher,p.synopsis,p.genres,"
          "(SELECT COUNT(*) FROM podcast_episodes e WHERE e.show_id=p.id),"
          "p.in_library FROM podcasts p ORDER BY p.id;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), ReadColText(stmt, 3),
                   SplitCsv(ReadColText(stmt, 4)), sqlite3_column_int(stmt, 5),
                   sqlite3_column_int(stmt, 6) != 0});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<PodcastEpisodeItem> MusicModel::GetPodcastEpisodes(
    const std::string& show_id_or_title) const {
  std::vector<PodcastEpisodeItem> out;
  const auto sh = FindPodcastShow(show_id_or_title, show_id_or_title);
  const std::string sid = sh ? sh->id : show_id_or_title;
  sqlite3* db = store_.Handle();
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,show_id,title,synopsis,release_date,running_time,"
          "play_state,resume_position FROM podcast_episodes "
          "WHERE (?1='' OR show_id=?1) ORDER BY release_date DESC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  sqlite3_bind_text(stmt, 1, sid.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), ReadColText(stmt, 3),
                   ReadColText(stmt, 4), sqlite3_column_int(stmt, 5),
                   ReadColText(stmt, 6), sqlite3_column_int(stmt, 7)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<TrackItem> MusicModel::SearchTracks(const std::string& keyword,
                                                const std::string& artist,
                                                const std::string& genre,
                                                bool library_only,
                                                int limit) const {
  std::vector<TrackItem> out;
  const std::string kw = ToLower(keyword);
  const std::string ar = ToLower(artist);
  const std::string gn = ToLower(genre);
  for (const auto& t : ListTracks(library_only)) {
    if (!ar.empty() &&
        ToLower(JoinCsv(t.artists)).find(ar) == std::string::npos)
      continue;
    if (!gn.empty() && ToLower(JoinCsv(t.genres)).find(gn) == std::string::npos)
      continue;
    if (!kw.empty() && ToLower(t.title).find(kw) == std::string::npos &&
        ToLower(JoinCsv(t.artists)).find(kw) == std::string::npos &&
        ToLower(t.album_title).find(kw) == std::string::npos &&
        ToLower(JoinCsv(t.genres)).find(kw) == std::string::npos) {
      continue;
    }
    out.push_back(t);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<AlbumItem> MusicModel::SearchAlbums(const std::string& keyword,
                                                int limit) const {
  std::vector<AlbumItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& a : ListAlbums()) {
    if (!kw.empty() && ToLower(a.title).find(kw) == std::string::npos &&
        ToLower(JoinCsv(a.artists)).find(kw) == std::string::npos)
      continue;
    out.push_back(a);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<ArtistItem> MusicModel::SearchArtists(const std::string& keyword,
                                                  int limit) const {
  std::vector<ArtistItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& a : ListArtists()) {
    if (!kw.empty() && ToLower(a.name).find(kw) == std::string::npos) continue;
    out.push_back(a);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<PlaylistItem> MusicModel::SearchPlaylists(
    const std::string& keyword, int limit) const {
  std::vector<PlaylistItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& p : ListPlaylists()) {
    if (!kw.empty() && ToLower(p.title).find(kw) == std::string::npos) continue;
    out.push_back(p);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<StationItem> MusicModel::SearchStations(const std::string& keyword,
                                                    int limit) const {
  std::vector<StationItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& st : ListStations()) {
    if (!kw.empty() && ToLower(st.name).find(kw) == std::string::npos &&
        ToLower(st.seed).find(kw) == std::string::npos)
      continue;
    out.push_back(st);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<PodcastShowItem> MusicModel::SearchPodcasts(
    const std::string& keyword, int limit) const {
  std::vector<PodcastShowItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& p : ListPodcasts()) {
    if (!kw.empty() && ToLower(p.title).find(kw) == std::string::npos &&
        ToLower(p.publisher).find(kw) == std::string::npos)
      continue;
    out.push_back(p);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

std::vector<PodcastEpisodeItem> MusicModel::SearchPodcastEpisodes(
    const std::string& keyword, int limit) const {
  std::vector<PodcastEpisodeItem> out;
  const std::string kw = ToLower(keyword);
  for (const auto& ep : GetPodcastEpisodes("")) {
    if (!kw.empty() && ToLower(ep.title).find(kw) == std::string::npos &&
        ToLower(ep.synopsis).find(kw) == std::string::npos)
      continue;
    out.push_back(ep);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

ActionResult MusicModel::PlayTrack(const std::string& id,
                                   const std::string& title) {
  if (id.empty() && title.empty()) {
    return {false, "invalid: track Id or Title required"};
  }
  auto found = FindTrack(id, title);
  TrackItem target;
  if (found) {
    target = *found;
  } else {
    target.id = id.empty() ? "TRK-EXT" : id;
    target.title = title.empty() ? target.id : title;
    target.running_time_sec = 210;
  }
  target.last_played_at = "2026-12-20T00:45:00Z";
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertTrack(s, target) &&
           UpsertKv(s, "music.current_type", "track") &&
           UpsertKv(s, "music.current_id", target.id) &&
           UpsertKv(s, "music.status", "playing") &&
           UpsertKv(s, "music.position_sec", "0") &&
           InsertActionLog(s, "Play", target.title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to play track"};
}

ActionResult MusicModel::PlayFile(const std::string& path,
                                  const std::string& storage_type) {
  if (path.empty()) return {false, "invalid: file path is empty"};
  if (path.find("..") != std::string::npos) {
    return {false, "rejected: path traversal not permitted"};
  }
  const auto slash = path.find_last_of('/');
  TrackItem t;
  t.id = "TRK-FILE";
  t.title = (slash != std::string::npos) ? path.substr(slash + 1) : path;
  t.artists = {"Local Audio"};
  t.file_path = path;
  t.storage_type = storage_type.empty() ? "internal" : storage_type;
  t.running_time_sec = 240;
  t.accent_hex = 0x10B981;
  t.last_played_at = "2026-12-20T00:45:00Z";
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertTrack(s, t) && UpsertKv(s, "music.current_type", "track") &&
           UpsertKv(s, "music.current_id", t.id) &&
           UpsertKv(s, "music.status", "playing") &&
           UpsertKv(s, "music.position_sec", "0") &&
           InsertActionLog(s, "PlayFile", path);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to play file"};
}

ActionResult MusicModel::SearchAndPlay(const std::string& utterance,
                                       TrackItem* out_track) {
  if (utterance.empty()) return {false, "invalid: utterance is empty"};
  const auto matches = SearchTracks(utterance, "", "", false, 1);
  if (matches.empty()) {
    return {false, "unavailable: no track matching '" + utterance + "'"};
  }
  const auto res = PlayTrack(matches[0].id, matches[0].title);
  if (res.success && out_track) *out_track = matches[0];
  return res;
}

ActionResult MusicModel::StartStation(const StationItem& station) {
  if (station.name.empty()) return {false, "invalid: station Name required"};
  const std::string sid = station.id.empty() ? "STN-CUSTOM" : station.id;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR REPLACE INTO stations(id,name,seed,seed_type,is_live) "
            "VALUES (?1,?2,?3,?4,?5);",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, sid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, station.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, station.seed.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, station.seed_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 5, station.is_live ? 1 : 0);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return false;
    return UpsertKv(s, "music.current_type", "station") &&
           UpsertKv(s, "music.current_id", sid) &&
           UpsertKv(s, "music.context_type", "playlist") &&
           UpsertKv(s, "music.context_title", station.name) &&
           UpsertKv(s, "music.status", "playing") &&
           UpsertKv(s, "music.position_sec", "0") &&
           InsertActionLog(s, "StartStation", station.name);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to start station"};
}

ActionResult MusicModel::Control(const std::string& operation,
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
  const auto cur = GetCurrentTrack();
  const int dur = cur ? cur->running_time_sec : 240;
  const auto q = GetQueue(50);

  if (operation == "play") {
    st.status = "playing";
  } else if (operation == "pause") {
    st.status = "paused";
  } else if (operation == "stop") {
    st.status = "stopped";
    st.position_sec = 0;
  } else if (operation == "seek") {
    st.position_sec =
        std::max(0, std::min(dur, position.value_or(st.position_sec)));
  } else if (operation == "skip_forward" || operation == "fast_forward") {
    st.position_sec = std::min(dur, st.position_sec + offset.value_or(15));
  } else if (operation == "skip_backward" || operation == "rewind") {
    st.position_sec = std::max(0, st.position_sec - offset.value_or(15));
  } else if ((operation == "item_next" || operation == "item_previous") &&
             !q.empty()) {
    size_t idx = 0;
    for (size_t i = 0; i < q.size(); ++i) {
      if (q[i].id == st.current_id) {
        idx = i;
        break;
      }
    }
    const size_t next = (operation == "item_next")
                            ? (idx + 1) % q.size()
                            : (idx + q.size() - 1) % q.size();
    st.current_type = "track";
    st.current_id = q[next].id;
    st.position_sec = 0;
    st.status = "playing";
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "music.current_type", st.current_type) &&
           UpsertKv(s, "music.current_id", st.current_id) &&
           UpsertKv(s, "music.status", st.status) &&
           UpsertKv(s, "music.position_sec", std::to_string(st.position_sec)) &&
           InsertActionLog(s, "Control", operation);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to control playback"};
}

ActionResult MusicModel::SetPlaybackState(
    const std::optional<std::string>& shuffle,
    const std::optional<std::string>& repeat,
    const std::optional<std::string>& speed) {
  static constexpr std::array<const char*, 2> kShuffle = {"on", "off"};
  static constexpr std::array<const char*, 3> kRepeat = {"off", "one", "all"};
  static constexpr std::array<const char*, 8> kSpeed = {
      "0.25", "0.5", "0.75", "1.0", "1.25", "1.5", "1.75", "2.0"};
  if (shuffle && !IsOneOf(*shuffle, kShuffle))
    return {false, "invalid: bad shuffle"};
  if (repeat && !IsOneOf(*repeat, kRepeat))
    return {false, "invalid: bad repeat"};
  if (speed && !IsOneOf(*speed, kSpeed)) return {false, "invalid: bad speed"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (shuffle && !UpsertKv(s, "music.shuffle", *shuffle)) return false;
    if (repeat && !UpsertKv(s, "music.repeat", *repeat)) return false;
    if (speed && !UpsertKv(s, "music.speed", *speed)) return false;
    return InsertActionLog(
        s, "SetState",
        shuffle.value_or("keep") + "/" + repeat.value_or("keep"));
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to update state"};
}

ActionResult MusicModel::SetAffinity(const std::string& id,
                                     const std::string& title,
                                     const std::string& affinity) {
  static constexpr std::array<const char*, 3> kAff = {"liked", "disliked",
                                                      "unset"};
  if (!IsOneOf(affinity, kAff)) return {false, "invalid: bad affinity value"};
  auto t = FindTrack(id, title);
  if (!t) return {false, "unavailable: track not found"};
  t->affinity = affinity;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertTrack(s, *t) &&
           InsertActionLog(s, "SetAffinity", t->title + "=" + affinity);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::AddToLibrary(const std::string& id,
                                      const std::string& title) {
  auto t = FindTrack(id, title);
  if (!t) return {false, "unavailable: track not found"};
  t->in_library = true;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertTrack(s, *t) && InsertActionLog(s, "AddToLibrary", t->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::RemoveFromLibrary(const std::string& id,
                                           const std::string& title) {
  auto t = FindTrack(id, title);
  if (!t) return {false, "unavailable: track not found"};
  if (!t->in_library) return {false, "rejected: track not in library"};
  t->in_library = false;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertTrack(s, *t) &&
           InsertActionLog(s, "RemoveFromLibrary", t->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::AddToPlaylist(const std::string& track_id,
                                       const std::string& track_title,
                                       const std::string& playlist_id,
                                       const std::string& playlist_title) {
  const auto t = FindTrack(track_id, track_title);
  const auto pl = FindPlaylist(playlist_id, playlist_title);
  if (!t || !pl) return {false, "unavailable: track or playlist not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR IGNORE INTO playlist_tracks(playlist_id,track_id,"
            "position) VALUES (?1,?2,99);",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, pl->id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, t->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE &&
           InsertActionLog(s, "AddToPlaylist", t->title + " -> " + pl->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::RemoveFromPlaylist(const std::string& track_id,
                                            const std::string& track_title,
                                            const std::string& playlist_id,
                                            const std::string& playlist_title) {
  const auto t = FindTrack(track_id, track_title);
  const auto pl = FindPlaylist(playlist_id, playlist_title);
  if (!t || !pl) return {false, "unavailable: track or playlist not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "DELETE FROM playlist_tracks WHERE playlist_id=?1 AND track_id=?2;",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, pl->id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, t->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "RemoveFromPlaylist",
                                                t->title + " <- " + pl->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::AddToQueue(const std::string& id,
                                    const std::string& title) {
  const auto t = FindTrack(id, title);
  if (!t) return {false, "unavailable: track not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR IGNORE INTO queue_items(track_id) VALUES (?1);", -1,
            &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, t->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "AddToQueue", t->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult MusicModel::RemoveFromQueue(const std::string& id,
                                         const std::string& title) {
  const auto t = FindTrack(id, title);
  if (!t) return {false, "unavailable: track not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "DELETE FROM queue_items WHERE track_id=?1;", -1,
                           &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, t->id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "RemoveFromQueue", t->title);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

bool MusicModel::RecordAction(const std::string& action_name,
                              const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertActionLog(s, action_name, detail);
  });
}

std::string MusicModel::LastAction() const {
  return store_.GetValue("music.last_action").value_or("ready");
}

int MusicModel::ActionCount() const {
  const auto v = store_.GetValue("music.action_count");
  return (v && !v->empty()) ? std::atoi(v->c_str()) : 0;
}

std::vector<ActionLogEntry> MusicModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT action_name, detail, updated_at FROM action_log "
          "ORDER BY id DESC LIMIT ?1;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return out;
}

}  // namespace music_domain
