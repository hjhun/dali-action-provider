#include "model/broadcast_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace broadcast_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS channels (
  major               INTEGER NOT NULL,
  minor               INTEGER NOT NULL,
  name                TEXT NOT NULL,
  service_id          TEXT NOT NULL DEFAULT '',
  service_provider    TEXT NOT NULL DEFAULT 'DTV',
  channel_source_id   INTEGER NOT NULL DEFAULT 1,
  is_deleted          INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (major, minor)
);
CREATE TABLE IF NOT EXISTS sources (
  source_type   TEXT PRIMARY KEY,
  detected_name TEXT NOT NULL,
  is_current    INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS programs (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  channel_major INTEGER NOT NULL,
  channel_minor INTEGER NOT NULL,
  channel_name  TEXT NOT NULL,
  title         TEXT NOT NULL,
  start_time    TEXT NOT NULL,
  end_time      TEXT NOT NULL,
  genre         TEXT NOT NULL DEFAULT '',
  age_rating    TEXT NOT NULL DEFAULT 'all',
  description   TEXT NOT NULL DEFAULT '',
  is_live       INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS favorite_lists (
  list_id INTEGER PRIMARY KEY,
  name    TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS favorite_items (
  list_id       INTEGER NOT NULL,
  channel_major INTEGER NOT NULL,
  channel_minor INTEGER NOT NULL,
  PRIMARY KEY (list_id, channel_major, channel_minor)
);
CREATE TABLE IF NOT EXISTS reservations (
  id            TEXT PRIMARY KEY,
  channel_major INTEGER NOT NULL,
  channel_minor INTEGER NOT NULL,
  channel_name  TEXT NOT NULL,
  program_title TEXT NOT NULL,
  start_time    TEXT NOT NULL,
  end_time      TEXT NOT NULL DEFAULT '',
  repeat_mode   TEXT NOT NULL DEFAULT 'once',
  kind          TEXT NOT NULL DEFAULT 'viewing'
);
CREATE TABLE IF NOT EXISTS pvr_recordings (
  path         TEXT PRIMARY KEY,
  channel_name TEXT NOT NULL,
  program_name TEXT NOT NULL,
  size_mb      INTEGER NOT NULL DEFAULT 0,
  duration_sec INTEGER NOT NULL DEFAULT 0,
  start_time   TEXT NOT NULL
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

ChannelItem ReadChannel(sqlite3_stmt* stmt) {
  return {sqlite3_column_int(stmt, 0),
          sqlite3_column_int(stmt, 1),
          ReadColText(stmt, 2),
          ReadColText(stmt, 3),
          ReadColText(stmt, 4),
          sqlite3_column_int(stmt, 5),
          sqlite3_column_int(stmt, 6) != 0};
}

}  // namespace

BroadcastModel::BroadcastModel(action_common::StateStore& store)
    : store_(store) {}

std::string BroadcastModel::ChannelKey(int major, int minor) const {
  return std::to_string(major) + "-" + std::to_string(minor);
}

bool BroadcastModel::UpsertKv(action_common::StateStore& s, const char* key,
                              const std::string& val) {
  sqlite3_stmt* kv = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);", -1,
          &kv, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(kv, 1, key, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(kv, 2, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
  const int rc = sqlite3_step(kv);
  sqlite3_finalize(kv);
  return rc == SQLITE_DONE;
}

bool BroadcastModel::InsertActionLog(action_common::StateStore& s,
                                     const std::string& action_name,
                                     const std::string& detail) {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);", -1,
          &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, action_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "bc.last_action", action_name) &&
         UpsertKv(s, "bc.last_detail", detail) &&
         UpsertKv(s, "bc.action_count", std::to_string(ActionCount() + 1));
}

bool BroadcastModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("bc.v3_seeded") == "1") return true;

  return store_.RunInTransaction([this](action_common::StateStore& s) {
    const bool ok = s.Exec(
        "INSERT OR IGNORE INTO "
        "channels(major,minor,name,service_id,service_provider,channel_source_"
        "id,is_deleted) VALUES "
        "(5,1,'SBS','SVC-5-1','Terrestrial',1,0),"
        "(7,1,'KBS2','SVC-7-1','Terrestrial',1,0),"
        "(9,1,'KBS1','SVC-9-1','Terrestrial',1,0),"
        "(11,1,'MBC','SVC-11-1','Terrestrial',1,0),"
        "(13,1,'EBS1','SVC-13-1','Terrestrial',1,0),"
        "(505,0,'TV Plus Cinema','SVC-505','TV Plus',2,0),"
        "(21,1,'Old Promo','SVC-21-1','Cable',2,1);"
        "INSERT OR IGNORE INTO sources(source_type,detected_name,is_current) "
        "VALUES "
        "('terrestrial','Antenna DTV',1),"
        "('cable','Cable Box',0),"
        "('satellite','Satellite Dish',0);"
        "INSERT INTO "
        "programs(channel_major,channel_minor,channel_name,title,start_time,"
        "end_time,genre,age_rating,description,is_live) VALUES "
        "(9,1,'KBS1','Morning News "
        "Desk','2026-12-20T00:00:00Z','2026-12-20T01:00:00Z','News','all','"
        "Live national news briefing and weather.',1),"
        "(9,1,'KBS1','Documentary "
        "Korea','2026-12-20T01:00:00Z','2026-12-20T02:00:00Z','Documentary','"
        "all','Exploring coastal ecology in winter.',0),"
        "(7,1,'KBS2','Music Stage "
        "Live','2026-12-20T00:00:00Z','2026-12-20T01:30:00Z','Music','12','"
        "Live studio performances.',1),"
        "(5,1,'SBS','Sports "
        "Highlights','2026-12-20T00:00:00Z','2026-12-20T01:00:00Z','Sports','"
        "all','Daily recap of global matches.',1),"
        "(11,1,'MBC','Cinema "
        "Spotlight','2026-12-20T00:30:00Z','2026-12-20T02:00:00Z','Culture','"
        "15','Behind the scenes of Korean cinema.',1),"
        "(13,1,'EBS1','World Science "
        "Today','2026-12-20T00:00:00Z','2026-12-20T01:00:00Z','Education','all'"
        ",'Physics and space telescope updates.',1);"
        "INSERT OR IGNORE INTO favorite_lists(list_id,name) VALUES "
        "(1,'My Favorites'),(2,'News & Docs');"
        "INSERT OR IGNORE INTO "
        "favorite_items(list_id,channel_major,channel_minor) VALUES "
        "(1,9,1),(1,7,1),(1,11,1),(2,9,1),(2,13,1);"
        "INSERT OR IGNORE INTO "
        "reservations(id,channel_major,channel_minor,channel_name,program_"
        "title,start_time,end_time,repeat_mode,kind) VALUES "
        "('RES-001',9,1,'KBS1','Evening News "
        "9','2026-12-20T12:00:00Z','2026-12-20T13:00:00Z','daily','viewing'),"
        "('RES-002',13,1,'EBS1','Nature "
        "Special','2026-12-20T14:00:00Z','2026-12-20T15:00:00Z','once','"
        "recording');"
        "INSERT OR IGNORE INTO "
        "pvr_recordings(path,channel_name,program_name,size_mb,duration_sec,"
        "start_time) VALUES "
        "('/opt/usr/home/owner/media/PVR/rec_001.ts','KBS1','Morning "
        "Documentary',1420,3600,'2026-12-19T22:00:00Z'),"
        "('/opt/usr/home/owner/media/PVR/rec_002.ts','KBS2','Concert "
        "Live',2180,5400,'2026-12-19T18:00:00Z');");
    if (!ok) return false;
    return UpsertKv(s, "bc.v3_seeded", "1") && UpsertKv(s, "bc.seeded", "1") &&
           UpsertKv(s, "bc.cur_major", "9") &&
           UpsertKv(s, "bc.cur_minor", "1") &&
           UpsertKv(s, "bc.prev_major", "7") &&
           UpsertKv(s, "bc.prev_minor", "1") &&
           UpsertKv(s, "bc.pvr_recording", "0") &&
           UpsertKv(s, "bc.pvr_rec_channel", "") &&
           UpsertKv(s, "bc.pvr_timeshift", "0") &&
           UpsertKv(s, "bc.pvr_status", "live") &&
           UpsertKv(s, "bc.pvr_pos", "0") && UpsertKv(s, "bc.pvr_seq", "2") &&
           UpsertKv(s, "bc.res_seq", "2") &&
           UpsertKv(s, "bc.last_action", "ready") &&
           UpsertKv(s, "bc.last_detail", "Live TV ready") &&
           UpsertKv(s, "bc.action_count", "0");
  });
}

std::vector<ChannelItem> BroadcastModel::ListChannels(
    bool include_deleted) const {
  std::vector<ChannelItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      include_deleted
          ? "SELECT major,minor,name,service_id,service_provider,"
            "channel_source_id,is_deleted FROM channels ORDER BY major,minor;"
          : "SELECT major,minor,name,service_id,service_provider,"
            "channel_source_id,is_deleted FROM channels WHERE is_deleted=0 "
            "ORDER BY major,minor;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadChannel(stmt));
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ChannelItem> BroadcastModel::GetDeletedChannels() const {
  std::vector<ChannelItem> out;
  for (const auto& c : ListChannels(true)) {
    if (c.is_deleted) out.push_back(c);
  }
  return out;
}

std::optional<ChannelItem> BroadcastModel::FindChannel(
    int major, int minor, const std::string& name) const {
  const std::string nl = ToLower(name);
  for (const auto& c : ListChannels(true)) {
    if (major > 0 && c.major == major && (minor == 0 || c.minor == minor)) {
      return c;
    }
    if (!nl.empty() && ToLower(c.name) == nl) return c;
  }
  if (!nl.empty()) {
    for (const auto& c : ListChannels(true)) {
      if (ToLower(c.name).find(nl) != std::string::npos) return c;
    }
  }
  return std::nullopt;
}

std::optional<ChannelItem> BroadcastModel::GetCurrentChannel() const {
  const int maj =
      std::atoi(store_.GetValue("bc.cur_major").value_or("9").c_str());
  const int min =
      std::atoi(store_.GetValue("bc.cur_minor").value_or("1").c_str());
  auto ch = FindChannel(maj, min);
  if (ch && !ch->is_deleted) return ch;
  const auto active = ListChannels(false);
  return active.empty() ? std::nullopt : std::optional<ChannelItem>(active[0]);
}

std::vector<ChannelItem> BroadcastModel::SearchChannels(
    const std::string& name, std::optional<int> major, std::optional<int> minor,
    int limit) const {
  std::vector<ChannelItem> out;
  const std::string nl = ToLower(name);
  for (const auto& c : ListChannels(false)) {
    if (major && c.major != *major) continue;
    if (minor && c.minor != *minor) continue;
    if (!nl.empty() && ToLower(c.name).find(nl) == std::string::npos &&
        ToLower(c.service_provider).find(nl) == std::string::npos)
      continue;
    out.push_back(c);
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  return out;
}

ActionResult BroadcastModel::TuneChannel(int major, int minor,
                                         const std::string& name,
                                         ChannelItem* out_channel) {
  const auto target = FindChannel(major, minor, name);
  if (!target) return {false, "unavailable: channel not found"};
  if (target->is_deleted) return {false, "rejected: channel is deleted"};
  const std::string old_maj = store_.GetValue("bc.cur_major").value_or("9");
  const std::string old_min = store_.GetValue("bc.cur_minor").value_or("1");
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.prev_major", old_maj) &&
           UpsertKv(s, "bc.prev_minor", old_min) &&
           UpsertKv(s, "bc.cur_major", std::to_string(target->major)) &&
           UpsertKv(s, "bc.cur_minor", std::to_string(target->minor)) &&
           UpsertKv(s, "bc.pvr_status", "live") &&
           InsertActionLog(
               s, "TuneChannel",
               ChannelKey(target->major, target->minor) + " " + target->name);
  });
  if (ok && out_channel) *out_channel = *target;
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: tune failed"};
}

ActionResult BroadcastModel::TunePreviousChannel(ChannelItem* out_channel) {
  const int pmaj =
      std::atoi(store_.GetValue("bc.prev_major").value_or("7").c_str());
  const int pmin =
      std::atoi(store_.GetValue("bc.prev_minor").value_or("1").c_str());
  return TuneChannel(pmaj, pmin, "", out_channel);
}

ActionResult BroadcastModel::RaiseChannel(ChannelItem* out_channel) {
  const auto list = ListChannels(false);
  if (list.empty()) return {false, "unavailable: no active channels"};
  const auto cur = GetCurrentChannel();
  size_t idx = 0;
  if (cur) {
    for (size_t i = 0; i < list.size(); ++i) {
      if (list[i].major == cur->major && list[i].minor == cur->minor) {
        idx = i;
        break;
      }
    }
  }
  const auto& next = list[(idx + 1) % list.size()];
  return TuneChannel(next.major, next.minor, next.name, out_channel);
}

ActionResult BroadcastModel::LowerChannel(ChannelItem* out_channel) {
  const auto list = ListChannels(false);
  if (list.empty()) return {false, "unavailable: no active channels"};
  const auto cur = GetCurrentChannel();
  size_t idx = 0;
  if (cur) {
    for (size_t i = 0; i < list.size(); ++i) {
      if (list[i].major == cur->major && list[i].minor == cur->minor) {
        idx = i;
        break;
      }
    }
  }
  const auto& prev = list[(idx + list.size() - 1) % list.size()];
  return TuneChannel(prev.major, prev.minor, prev.name, out_channel);
}

ActionResult BroadcastModel::DeleteChannels(
    const std::vector<ChannelItem>& channels) {
  if (channels.empty()) return {false, "invalid: empty channel list"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    int count = 0;
    for (const auto& c : channels) {
      auto found = FindChannel(c.major, c.minor, c.name);
      if (!found) continue;
      sqlite3_stmt* stmt = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "UPDATE channels SET is_deleted=1 WHERE major=?1 AND minor=?2;",
              -1, &stmt, nullptr) != SQLITE_OK)
        return false;
      sqlite3_bind_int(stmt, 1, found->major);
      sqlite3_bind_int(stmt, 2, found->minor);
      sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      ++count;
    }
    return count > 0 &&
           InsertActionLog(s, "DeleteChannels", std::to_string(count) + " ch");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "unavailable: no matching channel"};
}

ActionResult BroadcastModel::RestoreDeletedChannels(
    const std::vector<ChannelItem>& channels) {
  if (channels.empty()) return {false, "invalid: empty channel list"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    int count = 0;
    for (const auto& c : channels) {
      auto found = FindChannel(c.major, c.minor, c.name);
      if (!found) continue;
      sqlite3_stmt* stmt = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "UPDATE channels SET is_deleted=0 WHERE major=?1 AND minor=?2;",
              -1, &stmt, nullptr) != SQLITE_OK)
        return false;
      sqlite3_bind_int(stmt, 1, found->major);
      sqlite3_bind_int(stmt, 2, found->minor);
      sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      ++count;
    }
    return count > 0 && InsertActionLog(s, "RestoreDeletedChannels",
                                        std::to_string(count) + " ch");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "unavailable: no matching deleted channel"};
}

ActionResult BroadcastModel::RestoreAllDeletedChannels() {
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return s.Exec("UPDATE channels SET is_deleted=0 WHERE is_deleted=1;") &&
           InsertActionLog(s, "RestoreAllDeletedChannels", "ok");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: restore failed"};
}

std::vector<BroadcastSourceItem> BroadcastModel::GetSources() const {
  std::vector<BroadcastSourceItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db, "SELECT source_type,detected_name,is_current FROM sources;", -1,
          &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   sqlite3_column_int(stmt, 2) != 0});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<BroadcastSourceItem> BroadcastModel::GetCurrentSource() const {
  for (const auto& s : GetSources()) {
    if (s.is_current) return s;
  }
  return std::nullopt;
}

ActionResult BroadcastModel::SetSource(const std::string& source_type,
                                       const std::string& detected_name) {
  if (source_type.empty()) return {false, "invalid: source_type required"};
  const auto sources = GetSources();
  bool known = false;
  for (const auto& src : sources) {
    if (src.source_type == source_type) known = true;
  }
  if (!known) return {false, "unsupported: unknown source " + source_type};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    if (!s.Exec("UPDATE sources SET is_current=0;")) return false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "UPDATE sources SET is_current=1, detected_name="
                           "CASE WHEN ?2='' THEN detected_name ELSE ?2 END "
                           "WHERE source_type=?1;",
                           -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, source_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, detected_name.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "SetSource", source_type);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to set source"};
}

std::optional<ProgramItem> BroadcastModel::GetCurrentProgram() const {
  const auto cur = GetCurrentChannel();
  if (!cur) return std::nullopt;
  const auto progs = GetPrograms(cur->major, cur->minor, "", 5);
  for (const auto& p : progs) {
    if (p.is_live) return p;
  }
  return progs.empty() ? std::nullopt : std::optional<ProgramItem>(progs[0]);
}

std::vector<ProgramItem> BroadcastModel::GetPrograms(
    std::optional<int> major, std::optional<int> minor,
    const std::string& channel_name, int limit) const {
  std::vector<ProgramItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT channel_major,channel_minor,channel_name,title,start_time,"
          "end_time,genre,age_rating,description,is_live FROM programs "
          "ORDER BY is_live DESC, start_time ASC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  const std::string nl = ToLower(channel_name);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ProgramItem p{
        sqlite3_column_int(stmt, 0), sqlite3_column_int(stmt, 1),
        ReadColText(stmt, 2),        ReadColText(stmt, 3),
        ReadColText(stmt, 4),        ReadColText(stmt, 5),
        ReadColText(stmt, 6),        ReadColText(stmt, 7),
        ReadColText(stmt, 8),        sqlite3_column_int(stmt, 9) != 0};
    if (major && p.channel_major != *major) continue;
    if (minor && *minor > 0 && p.channel_minor != *minor) continue;
    if (!nl.empty() && ToLower(p.channel_name).find(nl) == std::string::npos)
      continue;
    out.push_back(std::move(p));
    if (static_cast<int>(out.size()) >= std::max(1, limit)) break;
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<FavoriteListItem> BroadcastModel::GetFavoriteLists() const {
  std::vector<FavoriteListItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT f.list_id,f.name,"
          "(SELECT COUNT(*) FROM favorite_items fi WHERE fi.list_id=f.list_id) "
          "FROM favorite_lists f ORDER BY f.list_id;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({sqlite3_column_int(stmt, 0), ReadColText(stmt, 1),
                   sqlite3_column_int(stmt, 2)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<ChannelItem> BroadcastModel::GetChannelsFromFavoriteList(
    int list_id) const {
  std::vector<ChannelItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT c.major,c.minor,c.name,c.service_id,c.service_provider,"
          "c.channel_source_id,c.is_deleted FROM favorite_items fi "
          "JOIN channels c ON c.major=fi.channel_major AND "
          "c.minor=fi.channel_minor "
          "WHERE fi.list_id=?1 ORDER BY c.major,c.minor;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  sqlite3_bind_int(stmt, 1, list_id);
  while (sqlite3_step(stmt) == SQLITE_ROW) out.push_back(ReadChannel(stmt));
  sqlite3_finalize(stmt);
  return out;
}

bool BroadcastModel::IsChannelInFavoriteList(int list_id, int major,
                                             int minor) const {
  for (const auto& c : GetChannelsFromFavoriteList(list_id)) {
    if (c.major == major && (minor == 0 || c.minor == minor)) return true;
  }
  return false;
}

ActionResult BroadcastModel::AddChannelToFavoriteList(int list_id, int major,
                                                      int minor,
                                                      const std::string& name) {
  const auto ch = FindChannel(major, minor, name);
  if (!ch) return {false, "unavailable: channel not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR IGNORE INTO favorite_items(list_id,channel_major,"
            "channel_minor) VALUES (?1,?2,?3);",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_int(stmt, 1, list_id);
    sqlite3_bind_int(stmt, 2, ch->major);
    sqlite3_bind_int(stmt, 3, ch->minor);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE &&
           InsertActionLog(s, "AddChannelToFavoriteList",
                           ch->name + " -> L" + std::to_string(list_id));
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

ActionResult BroadcastModel::RemoveChannelFromFavoriteList(
    int list_id, int major, int minor, const std::string& name) {
  const auto ch = FindChannel(major, minor, name);
  if (!ch) return {false, "unavailable: channel not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "DELETE FROM favorite_items WHERE list_id=?1 AND "
                           "channel_major=?2 AND channel_minor=?3;",
                           -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_int(stmt, 1, list_id);
    sqlite3_bind_int(stmt, 2, ch->major);
    sqlite3_bind_int(stmt, 3, ch->minor);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE &&
           InsertActionLog(s, "RemoveChannelFromFavoriteList", ch->name);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: db error"};
}

std::vector<ReservationItem> BroadcastModel::GetReservations() const {
  std::vector<ReservationItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id,channel_major,channel_minor,channel_name,program_title,"
          "start_time,end_time,repeat_mode,kind FROM reservations "
          "ORDER BY start_time ASC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ReservationItem r;
    r.id = ReadColText(stmt, 0);
    r.channel.major = sqlite3_column_int(stmt, 1);
    r.channel.minor = sqlite3_column_int(stmt, 2);
    r.channel.name = ReadColText(stmt, 3);
    r.program_title = ReadColText(stmt, 4);
    r.start_time = ReadColText(stmt, 5);
    r.end_time = ReadColText(stmt, 6);
    r.repeat = ReadColText(stmt, 7);
    r.kind = ReadColText(stmt, 8);
    out.push_back(std::move(r));
  }
  sqlite3_finalize(stmt);
  return out;
}

ActionResult BroadcastModel::AddReservation(const ReservationItem& r,
                                            ReservationItem* out_saved) {
  static constexpr std::array<const char*, 2> kKinds = {"viewing", "recording"};
  if (!IsOneOf(r.kind, kKinds)) {
    return {false, "invalid: kind must be viewing or recording"};
  }
  if (r.start_time.empty()) {
    return {false, "invalid: StartTime is required"};
  }
  const int next_seq =
      std::atoi(store_.GetValue("bc.res_seq").value_or("0").c_str()) + 1;
  char id_buf[32];
  std::snprintf(id_buf, sizeof(id_buf), "RES-%03d", next_seq);
  ReservationItem saved = r;
  if (saved.id.empty()) saved.id = id_buf;
  if (saved.repeat.empty()) saved.repeat = "once";
  if (saved.program_title.empty()) saved.program_title = "Scheduled Program";

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR REPLACE INTO reservations(id,channel_major,"
            "channel_minor,channel_name,program_title,start_time,end_time,"
            "repeat_mode,kind) VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9);",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, saved.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, saved.channel.major);
    sqlite3_bind_int(stmt, 3, saved.channel.minor);
    sqlite3_bind_text(stmt, 4, saved.channel.name.c_str(), -1,
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, saved.program_title.c_str(), -1,
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, saved.start_time.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, saved.end_time.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, saved.repeat.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 9, saved.kind.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE &&
           UpsertKv(s, "bc.res_seq", std::to_string(next_seq)) &&
           InsertActionLog(s, "AddReservation", saved.id);
  });
  if (ok && out_saved) *out_saved = std::move(saved);
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: failed to save reservation"};
}

ActionResult BroadcastModel::CancelReservation(const std::string& id) {
  if (id.empty()) return {false, "invalid: reservation Id required"};
  bool existed = false;
  for (const auto& r : GetReservations()) {
    if (r.id == id) existed = true;
  }
  if (!existed) return {false, "unavailable: reservation not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(), "DELETE FROM reservations WHERE id=?1;",
                           -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "CancelReservation", id);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: cancel failed"};
}

PvrState BroadcastModel::GetPvrState() const {
  return {store_.GetValue("bc.pvr_recording").value_or("0") == "1",
          store_.GetValue("bc.pvr_rec_channel").value_or(""),
          store_.GetValue("bc.pvr_timeshift").value_or("0") == "1",
          store_.GetValue("bc.pvr_status").value_or("live"),
          std::atoi(store_.GetValue("bc.pvr_pos").value_or("0").c_str()),
          store_.GetValue("bc.pvr_playing_path").value_or("")};
}

std::vector<RecordingItem> BroadcastModel::GetPvrRecordings() const {
  std::vector<RecordingItem> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT path,channel_name,program_name,size_mb,duration_sec,"
          "start_time FROM pvr_recordings ORDER BY start_time DESC;",
          -1, &stmt, nullptr) != SQLITE_OK)
    return out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2), sqlite3_column_int(stmt, 3),
                   sqlite3_column_int(stmt, 4), ReadColText(stmt, 5)});
  }
  sqlite3_finalize(stmt);
  return out;
}

ActionResult BroadcastModel::StartPvrRecording(int major, int minor,
                                               const std::string& name,
                                               RecordingItem* out_rec) {
  auto ch = FindChannel(major, minor, name);
  if (!ch) ch = GetCurrentChannel();
  if (!ch) return {false, "unavailable: no channel to record"};
  const int next_seq =
      std::atoi(store_.GetValue("bc.pvr_seq").value_or("0").c_str()) + 1;
  char path_buf[128];
  std::snprintf(path_buf, sizeof(path_buf),
                "/opt/usr/home/owner/media/PVR/rec_%03d.ts", next_seq);
  const auto prog = GetCurrentProgram();
  RecordingItem rec{
      path_buf, ch->name, prog ? prog->title : (ch->name + " Live"),
      640,      1800,     "2026-12-20T00:50:00Z"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT OR REPLACE INTO pvr_recordings(path,channel_name,"
            "program_name,size_mb,duration_sec,start_time) "
            "VALUES (?1,?2,?3,?4,?5,?6);",
            -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, rec.path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rec.channel_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, rec.program_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, rec.size_mb);
    sqlite3_bind_int(stmt, 5, rec.duration_sec);
    sqlite3_bind_text(stmt, 6, rec.start_time.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE &&
           UpsertKv(s, "bc.pvr_seq", std::to_string(next_seq)) &&
           UpsertKv(s, "bc.pvr_recording", "1") &&
           UpsertKv(s, "bc.pvr_rec_channel", ch->name) &&
           InsertActionLog(s, "StartPvrRecording", ch->name);
  });
  if (ok && out_rec) *out_rec = std::move(rec);
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: recording failed"};
}

ActionResult BroadcastModel::StopPvrRecording() {
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.pvr_recording", "0") &&
           UpsertKv(s, "bc.pvr_rec_channel", "") &&
           InsertActionLog(s, "StopPvrRecording", "stopped");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: stop recording failed"};
}

ActionResult BroadcastModel::StartPvrTimeshift() {
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.pvr_timeshift", "1") &&
           InsertActionLog(s, "StartPvrTimeshift", "active");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: timeshift failed"};
}

ActionResult BroadcastModel::StopPvrTimeshift() {
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.pvr_timeshift", "0") &&
           UpsertKv(s, "bc.pvr_status", "live") &&
           InsertActionLog(s, "StopPvrTimeshift", "stopped");
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: stop timeshift failed"};
}

ActionResult BroadcastModel::ControlPvr(const std::string& operation,
                                        std::optional<int> offset) {
  static constexpr std::array<const char*, 7> kOps = {
      "play",         "pause",         "stop",        "rewind",
      "fast_forward", "skip_backward", "skip_forward"};
  if (!IsOneOf(operation, kOps)) {
    return {false, "invalid: unsupported PVR op " + operation};
  }
  auto pvr = GetPvrState();
  if (operation == "play") {
    pvr.playback_status = "playing";
  } else if (operation == "pause") {
    pvr.playback_status = "paused";
  } else if (operation == "stop") {
    pvr.playback_status = "live";
    pvr.position_sec = 0;
  } else if (operation == "rewind" || operation == "skip_backward") {
    pvr.position_sec = std::max(0, pvr.position_sec - offset.value_or(30));
  } else if (operation == "fast_forward" || operation == "skip_forward") {
    pvr.position_sec += offset.value_or(30);
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.pvr_status", pvr.playback_status) &&
           UpsertKv(s, "bc.pvr_pos", std::to_string(pvr.position_sec)) &&
           InsertActionLog(s, "ControlPvr", operation);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: control failed"};
}

ActionResult BroadcastModel::PlayPvrRecording(const std::string& path) {
  if (path.empty()) return {false, "invalid: recording path required"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "bc.pvr_playing_path", path) &&
           UpsertKv(s, "bc.pvr_status", "playing") &&
           UpsertKv(s, "bc.pvr_pos", "0") &&
           InsertActionLog(s, "PlayPvrRecording", path);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: play failed"};
}

ActionResult BroadcastModel::DeletePvrRecording(const std::string& path) {
  if (path.empty()) return {false, "invalid: recording path required"};
  bool found = false;
  for (const auto& r : GetPvrRecordings()) {
    if (r.path == path) found = true;
  }
  if (!found) return {false, "unavailable: recording not found"};
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "DELETE FROM pvr_recordings WHERE path=?1;", -1,
                           &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, path.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE && InsertActionLog(s, "DeletePvrRecording", path);
  });
  return ok ? ActionResult{true, ""}
            : ActionResult{false, "rejected: delete failed"};
}

bool BroadcastModel::RecordAction(const std::string& action_name,
                                  const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertActionLog(s, action_name, detail);
  });
}

std::string BroadcastModel::LastAction() const {
  return store_.GetValue("bc.last_action").value_or("ready");
}

int BroadcastModel::ActionCount() const {
  const auto v = store_.GetValue("bc.action_count");
  return (v && !v->empty()) ? std::atoi(v->c_str()) : 0;
}

std::vector<ActionLogEntry> BroadcastModel::RecentActions(int limit) const {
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

}  // namespace broadcast_domain
