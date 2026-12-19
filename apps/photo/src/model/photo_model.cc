#include "model/photo_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>

namespace photo_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS photos (
  id             TEXT PRIMARY KEY,
  location       TEXT NOT NULL DEFAULT '',
  date           TEXT NOT NULL DEFAULT '',
  file_path      TEXT NOT NULL DEFAULT '',
  storage_type   TEXT NOT NULL DEFAULT 'internal',
  file_size      INTEGER NOT NULL DEFAULT 0,
  modified_date  TEXT NOT NULL DEFAULT '',
  note           TEXT NOT NULL DEFAULT '',
  thumbnail_url  TEXT NOT NULL DEFAULT '',
  media_type     TEXT NOT NULL DEFAULT 'photo',
  people_csv     TEXT NOT NULL DEFAULT '',
  activities_csv TEXT NOT NULL DEFAULT '',
  objects_csv    TEXT NOT NULL DEFAULT '',
  source         TEXT NOT NULL DEFAULT 'gallery',
  album          TEXT NOT NULL DEFAULT 'Camera',
  accent_hex     INTEGER NOT NULL DEFAULT 229886
);
CREATE TABLE IF NOT EXISTS memories (
  id             TEXT PRIMARY KEY,
  title          TEXT NOT NULL,
  subtitle       TEXT NOT NULL DEFAULT '',
  cover_path     TEXT NOT NULL DEFAULT '',
  cover_storage  TEXT NOT NULL DEFAULT 'internal',
  deep_link      TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS phone_devices (
  device_mac   TEXT PRIMARY KEY,
  device_name  TEXT NOT NULL,
  device_type  INTEGER NOT NULL DEFAULT 1,
  connected    INTEGER NOT NULL DEFAULT 0,
  mount_path   TEXT NOT NULL DEFAULT ''
);
)";

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}

void BindText(sqlite3_stmt* stmt, int idx, const std::string& val) {
  sqlite3_bind_text(stmt, idx, val.c_str(), static_cast<int>(val.size()),
                    SQLITE_TRANSIENT);
}

bool VectorContainsCI(const std::vector<std::string>& v,
                      const std::string& needle) {
  const std::string n = ToLower(needle);
  for (const auto& s : v) {
    if (ToLower(s).find(n) != std::string::npos) return true;
  }
  return false;
}

}  // namespace

PhotoModel::PhotoModel(action_common::StateStore& store) : store_(store) {}

bool PhotoModel::IsValidSource(const std::string& source) {
  return source == "gallery" || source == "google_photos" ||
         source == "quick_share" || source == "art_mode" ||
         source == "generative_photo" || source == "usb";
}

std::string PhotoModel::JoinCsv(const std::vector<std::string>& items) {
  std::ostringstream oss;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) oss << ',';
    oss << items[i];
  }
  return oss.str();
}

std::vector<std::string> PhotoModel::SplitCsv(const std::string& s) {
  std::vector<std::string> out;
  if (s.empty()) return out;
  std::istringstream iss(s);
  std::string tok;
  while (std::getline(iss, tok, ',')) {
    if (!tok.empty()) out.push_back(tok);
  }
  return out;
}

std::string PhotoModel::NextPhotoId() {
  int seq = 0;
  if (const auto v = store_.GetValue("photo.next_id"); v.has_value()) {
    seq = std::atoi(v->c_str());
  }
  ++seq;
  store_.SetValue("photo.next_id", std::to_string(seq));
  return "pho-" + std::to_string(seq);
}

bool PhotoModel::EnsureSeeded() {
  if (!store_.IsOpen() || !store_.Exec(kSchemaSql)) {
    return false;
  }
  if (store_.GetValue("photo.items_seeded") == "1") {
    return true;
  }
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    auto add_p = [&](const PhotoItem& p) -> bool {
      sqlite3_stmt* stmt = nullptr;
      const char* sql = R"(
        INSERT OR IGNORE INTO photos
          (id, location, date, file_path, storage_type, file_size,
           modified_date, note, thumbnail_url, media_type, people_csv,
           activities_csv, objects_csv, source, album, accent_hex)
        VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16);
      )";
      if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) !=
          SQLITE_OK) {
        return false;
      }
      BindText(stmt, 1, p.id);
      BindText(stmt, 2, p.location);
      BindText(stmt, 3, p.date);
      BindText(stmt, 4, p.file ? p.file->path : "");
      BindText(stmt, 5, p.file ? p.file->storage_type : "internal");
      sqlite3_bind_int64(stmt, 6, p.file ? p.file->size : 0);
      BindText(stmt, 7, p.file ? p.file->modified_date : "");
      BindText(stmt, 8, p.note);
      BindText(stmt, 9, p.thumbnail_url);
      BindText(stmt, 10, p.media_type);
      BindText(stmt, 11, JoinCsv(p.people));
      BindText(stmt, 12, JoinCsv(p.activities));
      BindText(stmt, 13, JoinCsv(p.objects));
      BindText(stmt, 14, p.source);
      BindText(stmt, 15, p.album);
      sqlite3_bind_int(stmt, 16, static_cast<int>(p.accent_hex));
      const int rc = sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      return rc == SQLITE_DONE;
    };

    const std::vector<PhotoItem> seeds = {
        {"pho-1",
         "Jeju Island",
         "2026-08-14T17:42:00",
         PhotoFile{"/opt/usr/media/Images/jeju_sunset.jpg", "internal", 3421000,
                   "2026-08-14"},
         "Golden sunset at Hyeopjae Beach",
         "",
         "photo",
         {"Mina", "Jihun"},
         {"beach", "travel"},
         {"sunset", "ocean"},
         "gallery",
         "Travel",
         0xF59E0B},
        {"pho-2",
         "Bukhansan, Seoul",
         "2026-10-03T10:15:00",
         PhotoFile{"/opt/usr/media/Images/bukhansan.jpg", "internal", 4120500,
                   "2026-10-03"},
         "Autumn ridge hike view",
         "",
         "photo",
         {"Jihun"},
         {"hiking"},
         {"mountain", "sky"},
         "gallery",
         "Travel",
         0x1D9A55},
        {"pho-3",
         "Home Studio",
         "2026-11-22T14:20:00",
         PhotoFile{"/opt/usr/media/Images/dog_park.jpg", "internal", 2890000,
                   "2026-11-22"},
         "Max playing fetch",
         "",
         "photo",
         {},
         {"playing"},
         {"dog", "ball"},
         "gallery",
         "Pets",
         0x0381FE},
        {"pho-4",
         "Busan Marina",
         "2026-09-05T19:00:00",
         PhotoFile{"/opt/usr/media/Videos/busan_lights.mp4", "internal",
                   18400000, "2026-09-05"},
         "Night bridge reflection clip",
         "",
         "video",
         {"Mina"},
         {"travel"},
         {"bridge", "lights"},
         "google_photos",
         "Travel",
         0x7C3AED},
        {"pho-5",
         "Suwon Campus",
         "2026-12-01T11:30:00",
         PhotoFile{"/opt/usr/media/Images/studio_art.jpg", "internal", 3150000,
                   "2026-12-01"},
         "Minimalist geometric framing",
         "",
         "photo",
         {},
         {"exhibition"},
         {"painting", "frame"},
         "art_mode",
         "Art Picks",
         0xEC4899},
        {"pho-6",
         "USB Backup",
         "2026-12-10T09:10:00",
         PhotoFile{"/mnt/usb/DCIM/family_winter.jpg", "usb", 2950000,
                   "2026-12-10"},
         "First snowfall portrait",
         "",
         "photo",
         {"Family"},
         {"holiday"},
         {"snow", "tree"},
         "usb",
         "Camera",
         0x0EA5E9},
    };
    for (const auto& p : seeds) {
      if (!add_p(p)) return false;
    }

    const char* mem_sql = R"(
      INSERT OR IGNORE INTO memories
        (id, title, subtitle, cover_path, cover_storage, deep_link) VALUES
        ('mem-1', 'Summer in Jeju', 'Aug 2026 · 18 moments',
         '/opt/usr/media/Images/jeju_sunset.jpg', 'internal',
         'dali://photo/memories/mem-1'),
        ('mem-2', 'Autumn Peaks', 'Oct 2026 · 12 moments',
         '/opt/usr/media/Images/bukhansan.jpg', 'internal',
         'dali://photo/memories/mem-2'),
        ('mem-3', 'Best of Max', '2026 Highlights · 24 moments',
         '/opt/usr/media/Images/dog_park.jpg', 'internal',
         'dali://photo/memories/mem-3');
    )";
    const char* phone_sql = R"(
      INSERT OR IGNORE INTO phone_devices
        (device_mac, device_name, device_type, connected, mount_path) VALUES
        ('11:22:33:44:55:01', 'Galaxy S25 Ultra', 1, 0, ''),
        ('11:22:33:44:55:02', 'Galaxy Tab S10', 1, 0, '');
    )";
    if (!s.Exec(mem_sql) || !s.Exec(phone_sql)) return false;

    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('photo.seeded', '1'),"
        "('photo.items_seeded', '1'),"
        "('photo.next_id', '6'),"
        "('photo.active_source', 'gallery'),"
        "('photo.current_id', 'pho-1'),"
        "('photo.slideshow_running', 'false'),"
        "('photo.slideshow_ids', ''),"
        "('photo.active_memory_id', ''),"
        "('photo.last_special_mode', ''),"
        "('photo.last_action', 'ready'),"
        "('photo.last_detail', 'Gallery One UI initialized'),"
        "('photo.action_count', '0');");
  });
}

OpResult PhotoModel::AddPhoto(PhotoItem input, PhotoItem& created_out) {
  PhotoItem p = std::move(input);
  if (!p.source.empty() && !IsValidSource(p.source)) {
    return {false, "invalid: unsupported Source: " + p.source};
  }
  if (p.source.empty()) p.source = "gallery";
  if (p.media_type != "photo" && p.media_type != "video") {
    p.media_type = "photo";
  }
  if (p.album.empty()) p.album = "Camera";
  if (!p.file.has_value()) {
    p.file = PhotoFile{"/opt/usr/media/Images/" + NextPhotoId() + ".jpg",
                       "internal", 1024000, "2026-12-20"};
    p.id = "pho-" + store_.GetValue("photo.next_id").value_or("7");
  } else {
    p.id = NextPhotoId();
  }
  if (p.file->storage_type != "internal" && p.file->storage_type != "usb" &&
      p.file->storage_type != "network") {
    p.file->storage_type = "internal";
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = R"(
      INSERT INTO photos
        (id, location, date, file_path, storage_type, file_size,
         modified_date, note, thumbnail_url, media_type, people_csv,
         activities_csv, objects_csv, source, album, accent_hex)
      VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16);
    )";
    if (sqlite3_prepare_v2(s.Handle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, p.id);
    BindText(stmt, 2, p.location);
    BindText(stmt, 3, p.date);
    BindText(stmt, 4, p.file->path);
    BindText(stmt, 5, p.file->storage_type);
    sqlite3_bind_int64(stmt, 6, p.file->size);
    BindText(stmt, 7, p.file->modified_date);
    BindText(stmt, 8, p.note);
    BindText(stmt, 9, p.thumbnail_url);
    BindText(stmt, 10, p.media_type);
    BindText(stmt, 11, JoinCsv(p.people));
    BindText(stmt, 12, JoinCsv(p.activities));
    BindText(stmt, 13, JoinCsv(p.objects));
    BindText(stmt, 14, p.source);
    BindText(stmt, 15, p.album);
    sqlite3_bind_int(stmt, 16, static_cast<int>(p.accent_hex));
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  if (!ok) return {false, "Failed to insert photo"};
  RecordAction("AddPhoto", p.id + " (" + p.source + ")");
  created_out = std::move(p);
  return {true, ""};
}

OpResult PhotoModel::DeletePhotos(const std::vector<std::string>& ids) {
  if (ids.empty()) {
    return {false, "invalid: Photo list must not be empty"};
  }
  int deleted = 0;
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    for (const auto& id : ids) {
      if (id.empty()) return false;
      sqlite3_stmt* stmt = nullptr;
      if (sqlite3_prepare_v2(s.Handle(), "DELETE FROM photos WHERE id = ?1;",
                             -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
      }
      BindText(stmt, 1, id);
      const int rc = sqlite3_step(stmt);
      sqlite3_finalize(stmt);
      if (rc != SQLITE_DONE) return false;
      deleted += sqlite3_changes(s.Handle());
    }
    return true;
  });
  if (!ok || deleted == 0) {
    return {false, "invalid: No matching photo found to delete"};
  }
  const std::string cur = store_.GetValue("photo.current_id").value_or("");
  if (std::find(ids.begin(), ids.end(), cur) != ids.end()) {
    store_.SetValue("photo.current_id", "");
  }
  RecordAction("DeletePhoto", std::to_string(deleted) + " deleted");
  return {true, ""};
}

std::optional<PhotoItem> PhotoModel::FindById(const std::string& id) const {
  if (id.empty() || !store_.Handle()) return std::nullopt;
  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, location, date, file_path, storage_type, file_size,
           modified_date, note, thumbnail_url, media_type, people_csv,
           activities_csv, objects_csv, source, album, accent_hex
    FROM photos WHERE id = ?1;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return std::nullopt;
  }
  BindText(stmt, 1, id);
  std::optional<PhotoItem> out;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    PhotoItem p;
    p.id = ReadColText(stmt, 0);
    p.location = ReadColText(stmt, 1);
    p.date = ReadColText(stmt, 2);
    const std::string fpath = ReadColText(stmt, 3);
    if (!fpath.empty()) {
      p.file = PhotoFile{fpath, ReadColText(stmt, 4),
                         sqlite3_column_int64(stmt, 5), ReadColText(stmt, 6)};
    }
    p.note = ReadColText(stmt, 7);
    p.thumbnail_url = ReadColText(stmt, 8);
    p.media_type = ReadColText(stmt, 9);
    p.people = SplitCsv(ReadColText(stmt, 10));
    p.activities = SplitCsv(ReadColText(stmt, 11));
    p.objects = SplitCsv(ReadColText(stmt, 12));
    p.source = ReadColText(stmt, 13);
    p.album = ReadColText(stmt, 14);
    p.accent_hex = static_cast<unsigned int>(sqlite3_column_int(stmt, 15));
    out = std::move(p);
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<PhotoItem> PhotoModel::Search(const PhotoQuery& query) const {
  std::vector<PhotoItem> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  const char* sql = R"(
    SELECT id, location, date, file_path, storage_type, file_size,
           modified_date, note, thumbnail_url, media_type, people_csv,
           activities_csv, objects_csv, source, album, accent_hex
    FROM photos ORDER BY date DESC, id ASC;
  )";
  if (sqlite3_prepare_v2(store_.Handle(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return out;
  }
  const int max_limit = query.limit > 0 ? query.limit : 50;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    PhotoItem p;
    p.id = ReadColText(stmt, 0);
    p.location = ReadColText(stmt, 1);
    p.date = ReadColText(stmt, 2);
    const std::string fpath = ReadColText(stmt, 3);
    if (!fpath.empty()) {
      p.file = PhotoFile{fpath, ReadColText(stmt, 4),
                         sqlite3_column_int64(stmt, 5), ReadColText(stmt, 6)};
    }
    p.note = ReadColText(stmt, 7);
    p.thumbnail_url = ReadColText(stmt, 8);
    p.media_type = ReadColText(stmt, 9);
    p.people = SplitCsv(ReadColText(stmt, 10));
    p.activities = SplitCsv(ReadColText(stmt, 11));
    p.objects = SplitCsv(ReadColText(stmt, 12));
    p.source = ReadColText(stmt, 13);
    p.album = ReadColText(stmt, 14);
    p.accent_hex = static_cast<unsigned int>(sqlite3_column_int(stmt, 15));

    if (query.source && !query.source->empty() && p.source != *query.source) {
      continue;
    }
    if (query.location && !query.location->empty() &&
        ToLower(p.location).find(ToLower(*query.location)) ==
            std::string::npos) {
      continue;
    }
    if (query.person && !query.person->empty() &&
        !VectorContainsCI(p.people, *query.person)) {
      continue;
    }
    if (query.activity && !query.activity->empty() &&
        !VectorContainsCI(p.activities, *query.activity)) {
      continue;
    }
    if (query.object && !query.object->empty() &&
        !VectorContainsCI(p.objects, *query.object)) {
      continue;
    }
    if (query.date_from && !query.date_from->empty() &&
        p.date < *query.date_from) {
      continue;
    }
    if (query.date_to && !query.date_to->empty() && p.date > *query.date_to) {
      continue;
    }
    if (query.keyword && !query.keyword->empty()) {
      const std::string hay = ToLower(
          p.location + " " + p.note + " " + p.album + " " + JoinCsv(p.people) +
          " " + JoinCsv(p.objects) + " " + JoinCsv(p.activities));
      if (hay.find(ToLower(*query.keyword)) == std::string::npos) continue;
    }
    out.push_back(std::move(p));
    if (static_cast<int>(out.size()) >= max_limit) break;
  }
  sqlite3_finalize(stmt);
  return out;
}

std::vector<PhotoItem> PhotoModel::ListByAlbum(const std::string& album) const {
  std::vector<PhotoItem> out;
  for (auto& p : Search({})) {
    if (album.empty() || album == "All" || p.album == album) {
      out.push_back(std::move(p));
    }
  }
  return out;
}

std::vector<std::string> PhotoModel::Albums() const {
  std::set<std::string> s;
  for (const auto& p : Search({})) {
    s.insert(p.album);
  }
  return std::vector<std::string>(s.begin(), s.end());
}

MemoryFeed PhotoModel::GetMemories() const {
  MemoryFeed feed;
  feed.recommendation_index = -1;
  feed.locked = false;
  feed.next_refresh_time = "2026-12-21T00:00:00Z";
  if (!store_.Handle()) return feed;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(store_.Handle(),
                         "SELECT id, title, subtitle, cover_path, "
                         "cover_storage, deep_link FROM memories ORDER BY id;",
                         -1, &stmt, nullptr) != SQLITE_OK) {
    return feed;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    MemoryItem m;
    m.id = ReadColText(stmt, 0);
    m.title = ReadColText(stmt, 1);
    m.subtitle = ReadColText(stmt, 2);
    const std::string cp = ReadColText(stmt, 3);
    if (!cp.empty()) {
      m.cover_photo = PhotoFile{cp, ReadColText(stmt, 4), 0, ""};
    }
    m.deep_link = ReadColText(stmt, 5);
    feed.memories.push_back(std::move(m));
  }
  sqlite3_finalize(stmt);
  if (!feed.memories.empty()) {
    feed.recommendation_index = 0;
  }
  return feed;
}

std::optional<MemoryItem> PhotoModel::FindMemory(const std::string& id) const {
  for (const auto& m : GetMemories().memories) {
    if (m.id == id) return m;
  }
  return std::nullopt;
}

OpResult PhotoModel::PlayMemory(const std::string& id) {
  if (id.empty() || !FindMemory(id).has_value()) {
    return {false, "invalid: Memory not found: " + id};
  }
  store_.SetValue("photo.active_memory_id", id);
  store_.SetValue("photo.slideshow_running", "true");
  RecordAction("PlayMemory", id);
  return {true, ""};
}

std::string PhotoModel::ActiveSource() const {
  return store_.GetValue("photo.active_source").value_or("gallery");
}

OpResult PhotoModel::OpenSource(const std::string& source) {
  const std::string s = source.empty() ? "gallery" : source;
  if (!IsValidSource(s)) {
    return {false, "invalid: unsupported source: " + s};
  }
  store_.SetValue("photo.active_source", s);
  RecordAction("Open", s);
  return {true, ""};
}

std::optional<PhotoItem> PhotoModel::GetCurrentPhoto() const {
  const std::string cur = store_.GetValue("photo.current_id").value_or("");
  if (cur.empty()) return std::nullopt;
  return FindById(cur);
}

OpResult PhotoModel::ShowPhoto(const std::string& id,
                               const std::optional<PhotoFile>& usb_file) {
  if (!id.empty()) {
    if (!FindById(id).has_value()) {
      return {false, "invalid: Photo not found: " + id};
    }
    store_.SetValue("photo.current_id", id);
    store_.SetValue("photo.last_special_mode", "viewer");
    RecordAction("Show", id);
    return {true, ""};
  }
  if (usb_file.has_value() && !usb_file->path.empty()) {
    PhotoItem temp;
    temp.location = "USB Storage";
    temp.date = "2026-12-20T00:00:00";
    temp.file = *usb_file;
    temp.source = "usb";
    temp.album = "USB";
    PhotoItem created;
    const auto r = AddPhoto(temp, created);
    if (!r.success) return r;
    store_.SetValue("photo.current_id", created.id);
    store_.SetValue("photo.last_special_mode", "viewer");
    RecordAction("Show", usb_file->path);
    return {true, ""};
  }
  return {false, "invalid: Photo Id or File.Path is required"};
}

OpResult PhotoModel::StartSlideshow(const std::vector<std::string>& ids,
                                    std::vector<PhotoItem>& playing_out) {
  playing_out.clear();
  if (ids.empty()) {
    PhotoQuery q;
    const std::string src = ActiveSource();
    if (src != "gallery") q.source = src;
    playing_out = Search(q);
  } else {
    for (const auto& id : ids) {
      if (auto p = FindById(id)) {
        playing_out.push_back(std::move(*p));
      }
    }
  }
  if (playing_out.empty()) {
    return {false, "invalid: No photos available for slideshow"};
  }
  std::vector<std::string> actual_ids;
  for (const auto& p : playing_out) actual_ids.push_back(p.id);
  store_.SetValue("photo.slideshow_running", "true");
  store_.SetValue("photo.slideshow_ids", JoinCsv(actual_ids));
  store_.SetValue("photo.current_id", playing_out[0].id);
  RecordAction("StartSlideshow",
               std::to_string(playing_out.size()) + " photo(s)");
  return {true, ""};
}

OpResult PhotoModel::StopSlideshow() {
  if (!IsSlideshowRunning()) {
    return {false, "not-running: No slideshow is currently active"};
  }
  store_.SetValue("photo.slideshow_running", "false");
  store_.SetValue("photo.active_memory_id", "");
  RecordAction("StopSlideshow", "stopped");
  return {true, ""};
}

bool PhotoModel::IsSlideshowRunning() const {
  return store_.GetValue("photo.slideshow_running") == "true";
}

std::vector<std::string> PhotoModel::SlideshowIds() const {
  return SplitCsv(store_.GetValue("photo.slideshow_ids").value_or(""));
}

std::string PhotoModel::ActiveMemoryId() const {
  return store_.GetValue("photo.active_memory_id").value_or("");
}

OpResult PhotoModel::ShowInArtMode(const std::optional<std::string>& photo_id) {
  const std::string id = photo_id && !photo_id->empty()
                             ? *photo_id
                             : store_.GetValue("photo.current_id").value_or("");
  if (id.empty() || !FindById(id).has_value()) {
    return {false, "invalid: No photo selected for Art Mode"};
  }
  store_.SetValue("photo.current_id", id);
  store_.SetValue("photo.active_source", "art_mode");
  store_.SetValue("photo.last_special_mode", "art_mode:" + id);
  RecordAction("ShowInArtMode", id);
  return {true, ""};
}

OpResult PhotoModel::OpenInGenerativePhoto(
    const std::optional<std::string>& photo_id) {
  const std::string id = photo_id && !photo_id->empty()
                             ? *photo_id
                             : store_.GetValue("photo.current_id").value_or("");
  if (id.empty() || !FindById(id).has_value()) {
    return {false, "invalid: No photo selected for Generative Photo"};
  }
  store_.SetValue("photo.current_id", id);
  store_.SetValue("photo.active_source", "generative_photo");
  store_.SetValue("photo.last_special_mode", "generative_photo:" + id);
  RecordAction("OpenInGenerativePhoto", id);
  return {true, ""};
}

std::string PhotoModel::LastSpecialMode() const {
  return store_.GetValue("photo.last_special_mode").value_or("");
}

std::vector<PhoneDevice> PhotoModel::ListPhoneDevices() const {
  std::vector<PhoneDevice> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(store_.Handle(),
                         "SELECT device_mac, device_name, device_type, "
                         "connected, mount_path FROM phone_devices "
                         "ORDER BY device_name ASC;",
                         -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    out.push_back({ReadColText(stmt, 1), ReadColText(stmt, 0),
                   sqlite3_column_int(stmt, 2),
                   sqlite3_column_int(stmt, 3) != 0, ReadColText(stmt, 4)});
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<PhoneDevice> PhotoModel::ConnectedPhone() const {
  for (const auto& d : ListPhoneDevices()) {
    if (d.connected) return d;
  }
  return std::nullopt;
}

PhoneOpenResult PhotoModel::OpenPhoneStorage(const std::string& device_name,
                                             const std::string& device_mac) {
  const auto devices = ListPhoneDevices();
  std::optional<PhoneDevice> target;
  if (!device_mac.empty()) {
    for (const auto& d : devices) {
      if (ToLower(d.device_mac) == ToLower(device_mac)) {
        target = d;
        break;
      }
    }
  } else if (!device_name.empty()) {
    for (const auto& d : devices) {
      if (ToLower(d.device_name).find(ToLower(device_name)) !=
          std::string::npos) {
        target = d;
        break;
      }
    }
  } else if (devices.size() == 1) {
    target = devices[0];
  }

  if (!target.has_value()) {
    RecordAction("OpenPhoneStorage", "gadget_launched");
    return {"gadget_launched", "", "",
            "Opened Connected Devices panel (multiple or unmatched device)"};
  }
  if (target->connected) {
    RecordAction("OpenPhoneStorage",
                 "already_connected:" + target->device_name);
    return {"already_connected", target->device_mac, target->mount_path,
            "Device storage already mounted: " + target->device_name};
  }
  const std::string mount_path = "/mnt/storageshare/" + target->device_mac;
  store_.RunInTransaction([&](action_common::StateStore& s) {
    if (!s.Exec("UPDATE phone_devices SET connected = 0, mount_path = '';")) {
      return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE phone_devices SET connected = 1, mount_path = ?1 "
            "WHERE device_mac = ?2;",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, mount_path);
    BindText(stmt, 2, target->device_mac);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
  });
  store_.SetValue("photo.active_source", "quick_share");
  RecordAction("OpenPhoneStorage", "connected:" + target->device_name);
  return {"connected", target->device_mac, mount_path,
          "Mounted storage for " + target->device_name};
}

bool PhotoModel::RecordAction(const std::string& action_name,
                              const std::string& detail) {
  const int next_count = ActionCount() + 1;
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);",
            -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    BindText(stmt, 1, action_name);
    BindText(stmt, 2, detail);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return false;
    auto upsert = [&](const char* k, const std::string& v) -> bool {
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);",
              -1, &kv, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(kv, 1, k, -1, SQLITE_TRANSIENT);
      BindText(kv, 2, v);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    };
    return upsert("photo.last_action", action_name) &&
           upsert("photo.last_detail", detail) &&
           upsert("photo.action_count", std::to_string(next_count));
  });
}

std::string PhotoModel::LastAction() const {
  return store_.GetValue("photo.last_action").value_or("ready");
}

std::string PhotoModel::LastDetail() const {
  return store_.GetValue("photo.last_detail").value_or("Gallery ready");
}

int PhotoModel::ActionCount() const {
  const auto v = store_.GetValue("photo.action_count");
  return (v && !v->empty()) ? std::atoi(v->c_str()) : 0;
}

int PhotoModel::PhotoCount() const {
  return static_cast<int>(Search({}).size());
}

std::vector<ActionLogEntry> PhotoModel::RecentActions(int limit) const {
  std::vector<ActionLogEntry> out;
  if (!store_.Handle()) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          store_.Handle(),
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

}  // namespace photo_domain
