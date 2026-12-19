#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace browser_domain {

struct ActionStatus {
  bool success = false;
  std::string reason;
};

struct WebPage {
  std::string url;
  std::string title;
  std::string details;
};

struct BrowserTab {
  std::string id;
  int ordinal = 1;
  WebPage page;
  bool focused = false;
  bool secret = false;
};

struct PageListEntry {
  std::string id;
  std::string list;  // bookmark | history | mostvisited | featured
  WebPage page;
  std::string date;
  int visit_count = 0;
};

struct BrowserMedia {
  std::string title;
  int duration_sec = 0;  // 0 => live stream (omitted)
  int position_sec = 0;
  bool playing = false;
  int track_index = 1;
};

// Shared SQLite WAL domain store for Samsung Internet Browser.
class BrowserModel {
 public:
  explicit BrowserModel(action_common::StateStore& store);

  bool EnsureSeeded();

  static std::optional<std::string> NormalizeAndValidateUrl(
      const std::string& raw_url, std::string& reason_out);

  // Tabs & Navigation
  std::vector<BrowserTab> GetTabs() const;
  std::optional<BrowserTab> GetCurrentTab() const;
  std::optional<WebPage> GetCurrentPage() const;
  ActionStatus OpenPage(const std::string& raw_url,
                        const std::string& title = "",
                        const std::string& details = "");
  ActionStatus SearchWeb(const std::string& keyword);
  ActionStatus ControlTab(const std::string& operation,
                          const std::optional<WebPage>& page,
                          const std::optional<std::string>& tab_id,
                          const std::optional<int>& tab_ordinal, bool secret,
                          std::optional<BrowserTab>* out_tab);
  ActionStatus Navigate(const std::string& operation,
                        const std::optional<std::string>& direction,
                        const std::optional<int>& amount);

  // Screens & Options
  std::string CurrentScreen() const;
  int ZoomPercent() const;
  bool IsFullscreen() const;
  bool IsSecretMode() const;
  int ScrollY() const;
  ActionStatus GoToScreen(const std::string& screen);
  ActionStatus SetScreenOption(const std::string& name,
                               std::optional<bool> enabled,
                               std::optional<std::string> zoom_mode,
                               std::optional<int> zoom_amount);

  // Page Lists (bookmark / history / mostvisited / featured)
  std::vector<PageListEntry> SearchPageList(const std::string& category,
                                            const std::string& keyword = "",
                                            int limit = 20) const;
  ActionStatus UpdatePageList(const std::string& operation,
                              const std::string& list,
                              const std::optional<std::string>& item_id,
                              const std::optional<WebPage>& page,
                              std::optional<PageListEntry>* out_item);

  // Embedded Media
  std::optional<BrowserMedia> GetMedia() const;
  ActionStatus ControlMedia(const std::string& operation,
                            std::optional<int> position = std::nullopt,
                            std::optional<int> offset = std::nullopt,
                            std::optional<int> ordinal = std::nullopt);

  ActionStatus Exit();

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;

 private:
  int NextId(action_common::StateStore& s, const char* key);
  bool RecordHistoryVisit(action_common::StateStore& s, const WebPage& page);

  action_common::StateStore& store_;
};

}  // namespace browser_domain
