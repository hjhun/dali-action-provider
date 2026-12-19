#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace gaming_domain {

struct ActionStatus {
  bool success = false;
  std::string reason;
};

struct GameProviderInfo {
  std::string app_id;
  std::string deep_link;
  std::string name;  // e.g. "xbox", "geforcenow", "local"
  std::string icon_url;
};

struct GameEntry {
  std::string id;
  std::string name;
  std::vector<GameProviderInfo> providers;
  std::string image_url;
  std::string last_played_at;
  bool bookmarked = false;
};

struct ConsoleSource {
  std::string source_type;    // e.g. "hdmi1", "hdmi2", "hdmi3"
  std::string detected_name;  // e.g. "PlayStation 5"
  bool is_current = false;
};

struct SubscriptionInfo {
  std::string id;
  std::string state;  // active | trial | expired
  std::string plan_id;
  std::string plan_name;
  bool auto_renew = true;
  double price = 0.0;
  std::string currency;
  std::string billing_period;
};

// Shared SQLite WAL domain store for Samsung Gaming Hub & Game Bar.
class GamingModel {
 public:
  explicit GamingModel(action_common::StateStore& store);

  bool EnsureSeeded();

  // Games, Bookmarks & Launch
  std::vector<GameEntry> GetRecentlyPlayed() const;
  std::optional<GameEntry> GetLastPlayed() const;
  std::vector<GameEntry> GetBookmarks() const;
  std::vector<ConsoleSource> GetConnectedConsoles() const;
  std::vector<SubscriptionInfo> GetSubscriptions() const;

  ActionStatus LaunchGame(const std::string& game_id,
                          const std::string& game_name,
                          const std::optional<std::string>& service);
  ActionStatus AddBookmark(const std::string& game_id,
                           const std::string& game_name);
  ActionStatus RemoveBookmark(const std::string& game_id,
                              const std::string& game_name);

  // Game Bar overlay & Genre controls
  bool IsGameBarOpen() const;
  bool IsGenreEnabled() const;
  std::string CurrentGenre() const;
  std::vector<std::string> GenreOptions() const;
  bool IsMinimapZoomOn() const;
  bool IsSoundOptimizeOn() const;
  int CurrentFps() const;
  std::string CurrentLatency() const;
  std::string ActiveGameTitle() const;

  ActionStatus OpenGameBar();
  ActionStatus CloseGameBar();
  ActionStatus SetGameBarGenre(const std::string& genre);
  ActionStatus SetGenreEnabled(bool enabled);
  ActionStatus ToggleMinimapZoom();
  ActionStatus ToggleSoundOptimize();

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;

 private:
  std::optional<GameEntry> FindGame(const std::string& game_id,
                                    const std::string& game_name) const;
  std::vector<GameProviderInfo> ParseProviders(const std::string& raw) const;

  action_common::StateStore& store_;
};

}  // namespace gaming_domain
