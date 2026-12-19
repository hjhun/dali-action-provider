#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace photo_domain {

struct PhotoFile {
  std::string path;
  std::string storage_type = "internal";  // internal, usb, network
  long long size = 0;
  std::string modified_date;
};

struct PhotoItem {
  std::string id;
  std::string location;
  std::string date;
  std::optional<PhotoFile> file;
  std::string note;
  std::string thumbnail_url;
  std::string media_type = "photo";  // photo, video
  std::vector<std::string> people;
  std::vector<std::string> activities;
  std::vector<std::string> objects;
  std::string source = "gallery";  // gallery, google_photos, quick_share,
                                   // art_mode, generative_photo, usb
  std::string album = "Camera";
  unsigned int accent_hex = 0x0381FE;
};

struct MemoryItem {
  std::string id;
  std::string title;
  std::string subtitle;
  std::optional<PhotoFile> cover_photo;
  std::string deep_link;
};

struct MemoryFeed {
  std::vector<MemoryItem> memories;
  int recommendation_index = 0;
  bool locked = false;
  std::string next_refresh_time;
};

struct PhoneDevice {
  std::string device_name;
  std::string device_mac;
  int device_type = 1;  // 1 = phone
  bool connected = false;
  std::string mount_path;
};

struct PhotoQuery {
  std::optional<std::string> keyword;
  std::optional<std::string> date_from;
  std::optional<std::string> date_to;
  std::optional<std::string> location;
  std::optional<std::string> person;
  std::optional<std::string> activity;
  std::optional<std::string> object;
  std::optional<std::string> source;
  int limit = 50;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

struct PhoneOpenResult {
  std::string status;  // connected, already_connected, gadget_launched
  std::string device_mac;
  std::string mount_path;
  std::string message;
};

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for org.tizen.dali.photo.
class PhotoModel {
 public:
  explicit PhotoModel(action_common::StateStore& store);

  bool EnsureSeeded();

  // Photos CRUD + Search
  OpResult AddPhoto(PhotoItem input, PhotoItem& created_out);
  OpResult DeletePhotos(const std::vector<std::string>& ids);
  std::optional<PhotoItem> FindById(const std::string& id) const;
  std::vector<PhotoItem> Search(const PhotoQuery& query) const;
  std::vector<PhotoItem> ListByAlbum(const std::string& album) const;
  std::vector<std::string> Albums() const;

  // Memories
  MemoryFeed GetMemories() const;
  std::optional<MemoryItem> FindMemory(const std::string& id) const;
  OpResult PlayMemory(const std::string& id);

  // Viewer / Slideshow / Tabs / Art Mode / Generative Photo
  std::string ActiveSource() const;
  OpResult OpenSource(const std::string& source);
  std::optional<PhotoItem> GetCurrentPhoto() const;
  OpResult ShowPhoto(const std::string& id,
                     const std::optional<PhotoFile>& usb_file = std::nullopt);
  OpResult StartSlideshow(const std::vector<std::string>& ids,
                          std::vector<PhotoItem>& playing_out);
  OpResult StopSlideshow();
  bool IsSlideshowRunning() const;
  std::vector<std::string> SlideshowIds() const;
  std::string ActiveMemoryId() const;
  OpResult ShowInArtMode(const std::optional<std::string>& photo_id);
  OpResult OpenInGenerativePhoto(const std::optional<std::string>& photo_id);
  std::string LastSpecialMode() const;

  // Storage Share paired phone devices (Plugin IPC bridge)
  std::vector<PhoneDevice> ListPhoneDevices() const;
  std::optional<PhoneDevice> ConnectedPhone() const;
  PhoneOpenResult OpenPhoneStorage(const std::string& device_name,
                                   const std::string& device_mac);

  // Telemetry helpers
  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  int PhotoCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

  static bool IsValidSource(const std::string& source);

 private:
  std::string NextPhotoId();
  static std::string JoinCsv(const std::vector<std::string>& items);
  static std::vector<std::string> SplitCsv(const std::string& s);

  action_common::StateStore& store_;
};

}  // namespace photo_domain
