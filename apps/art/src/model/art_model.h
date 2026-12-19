#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace art_domain {

struct ArtworkItem {
  std::string id;
  std::string title;
  std::string artist;
  int year = 0;
  std::string collection;
  std::string medium;
  std::string image_url;
  std::string music_prompt;
  std::string music_prompt_lang;
  std::string description;
  uint32_t accent_hex = 0x2B4C7E;
  std::string matte_style = "Shadowbox · Warm White";
  bool is_favorite = false;
  bool is_custom = false;
};

struct ActionResult {
  bool success = false;
  std::string reason;
};

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for Art Store / Frame Gallery.
class ArtModel {
 public:
  explicit ArtModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::optional<ArtworkItem> GetCurrent() const;
  std::vector<ArtworkItem> ListAll() const;
  std::vector<ArtworkItem> GetFavorites() const;
  std::vector<ArtworkItem> Search(const std::string& query,
                                  int limit = 10) const;

  ActionResult Show(const std::optional<ArtworkItem>& artwork);
  ActionResult ShowCustom(const std::string& file_path);
  ActionResult AddToFavorites(const ArtworkItem& artwork);
  ActionResult RemoveFromFavorites(const ArtworkItem& artwork);

  std::string ActiveMatte() const;
  bool SetActiveMatte(const std::string& matte_style);
  std::string CustomPath() const;
  bool IsCustomActive() const;

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  bool UpsertKv(action_common::StateStore& s, const char* key,
                const std::string& val);
  bool InsertActionLog(action_common::StateStore& s,
                       const std::string& action_name,
                       const std::string& detail);
  std::optional<ArtworkItem> FindByIdOrTitle(const std::string& id,
                                             const std::string& title) const;
  bool UpsertArtwork(action_common::StateStore& s, const ArtworkItem& item);

  action_common::StateStore& store_;
};

}  // namespace art_domain
