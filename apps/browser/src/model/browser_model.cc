#include "model/browser_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>

namespace browser_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS browser_tabs (
  id        TEXT PRIMARY KEY,
  ordinal   INTEGER NOT NULL,
  url       TEXT NOT NULL,
  title     TEXT NOT NULL,
  details   TEXT NOT NULL DEFAULT '',
  focused   INTEGER NOT NULL DEFAULT 0,
  secret    INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS browser_page_list (
  id          TEXT PRIMARY KEY,
  list_name   TEXT NOT NULL,
  url         TEXT NOT NULL,
  title       TEXT NOT NULL,
  details     TEXT NOT NULL DEFAULT '',
  saved_at    TEXT NOT NULL DEFAULT (datetime('now')),
  visit_count INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS browser_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

const std::array<const char*, 3> kMediaPlaylist = {{
    "Samsung Vision AI Keynote 2026",
    "One UI 7 Design Walkthrough",
    "DALi Engine Live Graphics Demo",
}};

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

std::string Trim(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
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
          "INSERT INTO browser_log(action_name, detail) VALUES (?1, ?2);", -1,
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
  return UpsertKv(s, "browser.last_action", action_name) &&
         UpsertKv(s, "browser.last_detail", detail);
}

template <size_t N>
bool IsOneOf(const std::string& val, const std::array<const char*, N>& opts) {
  return std::find(opts.begin(), opts.end(), val) != opts.end();
}

std::string InferTitleFromUrl(const std::string& url) {
  const auto scheme_pos = url.find("://");
  const size_t start = (scheme_pos == std::string::npos) ? 0 : scheme_pos + 3;
  const auto slash_pos = url.find('/', start);
  const std::string host = (slash_pos == std::string::npos)
                               ? url.substr(start)
                               : url.substr(start, slash_pos - start);
  return host.empty() ? url : host;
}

void RenumberTabs(action_common::StateStore& s) {
  std::vector<std::string> ids;
  sqlite3_stmt* q = nullptr;
  if (sqlite3_prepare_v2(s.Handle(),
                         "SELECT id FROM browser_tabs ORDER BY ordinal, id;",
                         -1, &q, nullptr) == SQLITE_OK) {
    while (sqlite3_step(q) == SQLITE_ROW) ids.push_back(ReadColText(q, 0));
    sqlite3_finalize(q);
  }
  for (size_t i = 0; i < ids.size(); ++i) {
    sqlite3_stmt* u = nullptr;
    if (sqlite3_prepare_v2(s.Handle(),
                           "UPDATE browser_tabs SET ordinal=?1 WHERE id=?2;",
                           -1, &u, nullptr) == SQLITE_OK) {
      sqlite3_bind_int(u, 1, static_cast<int>(i + 1));
      sqlite3_bind_text(u, 2, ids[i].c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_step(u);
      sqlite3_finalize(u);
    }
  }
}

}  // namespace

BrowserModel::BrowserModel(action_common::StateStore& store) : store_(store) {}

std::optional<std::string> BrowserModel::NormalizeAndValidateUrl(
    const std::string& raw_url, std::string& reason_out) {
  const std::string url = Trim(raw_url);
  if (url.empty()) {
    reason_out = "invalid: empty URL";
    return std::nullopt;
  }
  const auto colon = url.find(':');
  const auto slash = url.find('/');
  // Check whether there is a scheme before the first slash/question/hash.
  if (colon != std::string::npos &&
      (slash == std::string::npos || colon < slash)) {
    const std::string before = ToLower(url.substr(0, colon));
    // localhost:8080 style host:port check: if rest starts with digits only,
    // treat as schemeless host:port -> prepend http://.
    bool looks_like_port = false;
    if (colon + 1 < url.size() &&
        std::isdigit(static_cast<unsigned char>(url[colon + 1]))) {
      looks_like_port = true;
      for (size_t i = colon + 1; i < url.size() && url[i] != '/'; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(url[i]))) {
          looks_like_port = false;
          break;
        }
      }
    }
    if (!looks_like_port) {
      if (before == "http" || before == "https") {
        if (url.substr(colon, 3) != "://" || url.size() <= colon + 3) {
          reason_out = "invalid: malformed http/https URL";
          return std::nullopt;
        }
        return url;
      }
      reason_out = "rejected: URL scheme '" + before +
                   "' is not permitted (only http/https)";
      return std::nullopt;
    }
  }
  return std::string("http://") + url;
}

int BrowserModel::NextId(action_common::StateStore& s, const char* key) {
  const int cur = std::atoi(store_.GetValue(key).value_or("0").c_str()) + 1;
  UpsertKv(s, key, std::to_string(cur));
  return cur;
}

bool BrowserModel::RecordHistoryVisit(action_common::StateStore& s,
                                      const WebPage& page) {
  if (IsSecretMode()) return true;
  sqlite3_stmt* find = nullptr;
  std::string existing_id;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "SELECT id FROM browser_page_list WHERE list_name='history' AND "
          "url=?1 LIMIT 1;",
          -1, &find, nullptr) == SQLITE_OK) {
    sqlite3_bind_text(find, 1, page.url.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(find) == SQLITE_ROW) existing_id = ReadColText(find, 0);
    sqlite3_finalize(find);
  }
  if (!existing_id.empty()) {
    sqlite3_stmt* u = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "UPDATE browser_page_list SET title=?1, details=?2, "
            "visit_count=visit_count+1, saved_at=datetime('now') WHERE id=?3;",
            -1, &u, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(u, 1, page.title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(u, 2, page.details.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(u, 3, existing_id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(u);
    sqlite3_finalize(u);
    return rc == SQLITE_DONE;
  }
  const std::string id =
      "hist-" + std::to_string(NextId(s, "browser.list_seq"));
  sqlite3_stmt* ins = nullptr;
  if (sqlite3_prepare_v2(
          s.Handle(),
          "INSERT INTO browser_page_list(id, list_name, url, title, details, "
          "visit_count) VALUES (?1, 'history', ?2, ?3, ?4, 1);",
          -1, &ins, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(ins, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(ins, 2, page.url.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(ins, 3, page.title.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(ins, 4, page.details.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(ins);
  sqlite3_finalize(ins);
  return rc == SQLITE_DONE;
}

bool BrowserModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("browser.v4_seeded") == "1") return true;

  return store_.RunInTransaction([](action_common::StateStore& s) {
    const bool kv_ok = UpsertKv(s, "browser.v4_seeded", "1") &&
                       UpsertKv(s, "browser.tab_seq", "3") &&
                       UpsertKv(s, "browser.list_seq", "10") &&
                       UpsertKv(s, "browser.screen", "home") &&
                       UpsertKv(s, "browser.zoom", "100") &&
                       UpsertKv(s, "browser.fullscreen", "0") &&
                       UpsertKv(s, "browser.secret", "0") &&
                       UpsertKv(s, "browser.scroll_y", "0") &&
                       UpsertKv(s, "browser.media_active", "1") &&
                       UpsertKv(s, "browser.media_title", kMediaPlaylist[0]) &&
                       UpsertKv(s, "browser.media_duration", "320") &&
                       UpsertKv(s, "browser.media_position", "64") &&
                       UpsertKv(s, "browser.media_playing", "1") &&
                       UpsertKv(s, "browser.media_track", "1");
    if (!kv_ok) return false;

    const bool tabs_ok = s.Exec(
        "INSERT OR IGNORE INTO browser_tabs(id, ordinal, url, title, details, "
        "focused, secret) VALUES "
        "('tab-1', 1, 'https://developer.tizen.org/docs', "
        "'Tizen Developer Docs', "
        "'Platform guides, DALi UI framework references, and Action Provider "
        "APIs for Tizen 11 TV devices.', 1, 0),"
        "('tab-2', 2, 'https://news.samsung.com/global', "
        "'Samsung Newsroom', "
        "'Latest announcements across Vision AI TVs, One UI 7 design language, "
        "and SmartThings connected home.', 0, 0),"
        "('tab-3', 3, 'https://weather.example.com/seoul', "
        "'Seoul Weather Forecast', "
        "'Clear skies 14C with light breeze; sunset at 17:22 KST.', 0, 0);");
    if (!tabs_ok) return false;

    const bool list_ok = s.Exec(
        "INSERT OR IGNORE INTO browser_page_list(id, list_name, url, title, "
        "details, visit_count) VALUES "
        "('bm-1', 'bookmark', 'https://developer.tizen.org/docs', "
        "'Tizen Developer Docs', 'Official Tizen 11 documentation', 0),"
        "('bm-2', 'bookmark', 'https://samsung.com/smartthings', "
        "'SmartThings Home', 'Connected home dashboard portal', 0),"
        "('bm-3', 'bookmark', 'https://news.samsung.com/global', "
        "'Samsung Newsroom', 'Product news and engineering blogs', 0),"
        "('hist-1', 'history', 'https://developer.tizen.org/docs', "
        "'Tizen Developer Docs', 'Visited API reference', 12),"
        "('hist-2', 'history', 'https://weather.example.com/seoul', "
        "'Seoul Weather Forecast', 'Checked weekly forecast', 5),"
        "('mv-1', 'mostvisited', 'https://developer.tizen.org/docs', "
        "'Tizen Developer Docs', 'Most visited docs portal', 0),"
        "('mv-2', 'mostvisited', 'https://news.samsung.com/global', "
        "'Samsung Newsroom', 'Daily tech news', 0),"
        "('ft-1', 'featured', 'https://www.samsung.com/tvs/vision-ai', "
        "'Vision AI Showcase', 'Featured Smart TV interactive page', 0),"
        "('ft-2', 'featured', 'https://art.samsung.com/frame', "
        "'The Frame Art Store', 'Curated gallery highlights', 0);");
    if (!list_ok) return false;
    return InsertLog(s, "Seed", "Initialized 3 tabs, bookmarks & media");
  });
}

std::vector<BrowserTab> BrowserModel::GetTabs() const {
  std::vector<BrowserTab> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, ordinal, url, title, details, focused, secret "
          "FROM browser_tabs ORDER BY ordinal, id;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    BrowserTab t;
    t.id = ReadColText(stmt, 0);
    t.ordinal = sqlite3_column_int(stmt, 1);
    t.page.url = ReadColText(stmt, 2);
    t.page.title = ReadColText(stmt, 3);
    t.page.details = ReadColText(stmt, 4);
    t.focused = sqlite3_column_int(stmt, 5) != 0;
    t.secret = sqlite3_column_int(stmt, 6) != 0;
    out.push_back(std::move(t));
  }
  sqlite3_finalize(stmt);
  return out;
}

std::optional<BrowserTab> BrowserModel::GetCurrentTab() const {
  const auto tabs = GetTabs();
  if (tabs.empty()) return std::nullopt;
  for (const auto& t : tabs) {
    if (t.focused) return t;
  }
  return tabs.front();
}

std::optional<WebPage> BrowserModel::GetCurrentPage() const {
  const auto tab = GetCurrentTab();
  if (!tab.has_value()) return std::nullopt;
  return tab->page;
}

ActionStatus BrowserModel::OpenPage(const std::string& raw_url,
                                    const std::string& title,
                                    const std::string& details) {
  std::string reason;
  const auto normalized = NormalizeAndValidateUrl(raw_url, reason);
  if (!normalized.has_value()) {
    return {false, reason};
  }
  const std::string final_title =
      title.empty() ? InferTitleFromUrl(*normalized) : title;
  const std::string final_details =
      details.empty()
          ? ("Loaded " + *normalized + " in Samsung Internet One UI.")
          : details;

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    auto cur = GetCurrentTab();
    if (!cur.has_value()) {
      const std::string new_id =
          "tab-" + std::to_string(NextId(s, "browser.tab_seq"));
      sqlite3_stmt* ins = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT INTO browser_tabs(id, ordinal, url, title, details, "
              "focused, secret) VALUES (?1, 1, ?2, ?3, ?4, 1, ?5);",
              -1, &ins, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(ins, 1, new_id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 2, normalized->c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 3, final_title.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 4, final_details.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_int(ins, 5, IsSecretMode() ? 1 : 0);
      const int rc = sqlite3_step(ins);
      sqlite3_finalize(ins);
      if (rc != SQLITE_DONE) return false;
    } else {
      sqlite3_stmt* u = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "UPDATE browser_tabs SET url=?1, title=?2, details=?3 WHERE "
              "id=?4;",
              -1, &u, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(u, 1, normalized->c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(u, 2, final_title.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(u, 3, final_details.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(u, 4, cur->id.c_str(), -1, SQLITE_TRANSIENT);
      const int rc = sqlite3_step(u);
      sqlite3_finalize(u);
      if (rc != SQLITE_DONE) return false;
    }
    UpsertKv(s, "browser.screen", "home");
    UpsertKv(s, "browser.scroll_y", "0");
    return RecordHistoryVisit(s, {*normalized, final_title, final_details}) &&
           InsertLog(s, "Browser_OpenPage", *normalized);
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "failed to open page"};
}

ActionStatus BrowserModel::SearchWeb(const std::string& keyword) {
  const std::string q = Trim(keyword);
  if (q.empty()) {
    return {false, "invalid: search Keyword must not be empty"};
  }
  std::string encoded;
  encoded.reserve(q.size());
  for (unsigned char c : q) {
    encoded.push_back(c == ' ' ? '+' : static_cast<char>(c));
  }
  const std::string url = "https://search.example.com/?q=" + encoded;
  const std::string title = "Search: " + q;
  const std::string details = "Showing web search results for '" + q + "'.";
  const auto res = OpenPage(url, title, details);
  if (res.success) {
    RecordAction("Browser_Search", q);
  }
  return res;
}

ActionStatus BrowserModel::ControlTab(const std::string& operation,
                                      const std::optional<WebPage>& page,
                                      const std::optional<std::string>& tab_id,
                                      const std::optional<int>& tab_ordinal,
                                      bool secret,
                                      std::optional<BrowserTab>* out_tab) {
  if (operation == "create") {
    std::string final_url = "https://home.samsung.com/newtab";
    std::string final_title = secret ? "Secret Tab" : "New Tab";
    std::string final_details =
        secret ? "Private browsing tab — history is not saved."
               : "Quick access bookmarks and featured sites.";
    if (page.has_value() && !page->url.empty()) {
      std::string reason;
      const auto norm = NormalizeAndValidateUrl(page->url, reason);
      if (!norm.has_value()) return {false, reason};
      final_url = *norm;
      final_title =
          page->title.empty() ? InferTitleFromUrl(final_url) : page->title;
      final_details = page->details.empty()
                          ? ("Loaded " + final_url + " in tab.")
                          : page->details;
    }

    const bool effective_secret = secret || IsSecretMode();
    BrowserTab created;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      if (effective_secret && !IsSecretMode()) {
        // Switching to secret mode closes regular tabs per contract.
        if (!s.Exec("DELETE FROM browser_tabs WHERE secret=0;")) return false;
        if (!UpsertKv(s, "browser.secret", "1")) return false;
      }
      if (!s.Exec("UPDATE browser_tabs SET focused=0;")) return false;
      const int next_seq = NextId(s, "browser.tab_seq");
      created.id = "tab-" + std::to_string(next_seq);
      created.page = {final_url, final_title, final_details};
      created.focused = true;
      created.secret = effective_secret;
      int next_ord = 1;
      sqlite3_stmt* cq = nullptr;
      if (sqlite3_prepare_v2(s.Handle(),
                             "SELECT COALESCE(MAX(ordinal),0)+1 FROM "
                             "browser_tabs;",
                             -1, &cq, nullptr) == SQLITE_OK) {
        if (sqlite3_step(cq) == SQLITE_ROW)
          next_ord = sqlite3_column_int(cq, 0);
        sqlite3_finalize(cq);
      }
      created.ordinal = next_ord;
      sqlite3_stmt* ins = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT INTO browser_tabs(id, ordinal, url, title, details, "
              "focused, secret) VALUES (?1, ?2, ?3, ?4, ?5, 1, ?6);",
              -1, &ins, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(ins, 1, created.id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_int(ins, 2, created.ordinal);
      sqlite3_bind_text(ins, 3, created.page.url.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 4, created.page.title.c_str(), -1,
                        SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 5, created.page.details.c_str(), -1,
                        SQLITE_TRANSIENT);
      sqlite3_bind_int(ins, 6, created.secret ? 1 : 0);
      const int rc = sqlite3_step(ins);
      sqlite3_finalize(ins);
      if (rc != SQLITE_DONE) return false;
      RenumberTabs(s);
      return InsertLog(s, "Browser_ControlTab",
                       "create " + created.id + " " + created.page.url);
    });
    if (!ok) return {false, "failed to create tab"};
    if (out_tab) {
      *out_tab = GetCurrentTab();
    }
    return {true, ""};
  }

  auto tabs = GetTabs();
  auto find_target = [&]() -> std::optional<BrowserTab> {
    if (tab_id.has_value() && !tab_id->empty()) {
      for (const auto& t : tabs) {
        if (t.id == *tab_id) return t;
      }
    }
    if (tab_ordinal.has_value()) {
      for (const auto& t : tabs) {
        if (t.ordinal == *tab_ordinal) return t;
      }
    }
    return std::nullopt;
  };

  const auto target = find_target();
  if (!target.has_value()) {
    return {false, "not-found: target tab does not exist"};
  }

  if (operation == "switch") {
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      if (!s.Exec("UPDATE browser_tabs SET focused=0;")) return false;
      sqlite3_stmt* u = nullptr;
      if (sqlite3_prepare_v2(s.Handle(),
                             "UPDATE browser_tabs SET focused=1 WHERE id=?1;",
                             -1, &u, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(u, 1, target->id.c_str(), -1, SQLITE_TRANSIENT);
      const int rc = sqlite3_step(u);
      sqlite3_finalize(u);
      if (rc != SQLITE_DONE) return false;
      return InsertLog(s, "Browser_ControlTab", "switch " + target->id);
    });
    if (!ok) return {false, "failed to switch tab"};
    if (out_tab) *out_tab = GetCurrentTab();
    return {true, ""};
  }

  if (operation == "close") {
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      sqlite3_stmt* del = nullptr;
      if (sqlite3_prepare_v2(s.Handle(),
                             "DELETE FROM browser_tabs WHERE id=?1;", -1, &del,
                             nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(del, 1, target->id.c_str(), -1, SQLITE_TRANSIENT);
      const int rc = sqlite3_step(del);
      sqlite3_finalize(del);
      if (rc != SQLITE_DONE) return false;
      RenumberTabs(s);
      const auto remain = GetTabs();
      if (remain.empty()) {
        UpsertKv(s, "browser.secret", "0");
      } else if (target->focused) {
        sqlite3_stmt* f = nullptr;
        if (sqlite3_prepare_v2(s.Handle(),
                               "UPDATE browser_tabs SET focused=1 WHERE id=?1;",
                               -1, &f, nullptr) == SQLITE_OK) {
          sqlite3_bind_text(f, 1, remain.front().id.c_str(), -1,
                            SQLITE_TRANSIENT);
          sqlite3_step(f);
          sqlite3_finalize(f);
        }
      }
      return InsertLog(s, "Browser_ControlTab", "close " + target->id);
    });
    if (!ok) return {false, "failed to close tab"};
    if (out_tab) *out_tab = GetCurrentTab();
    return {true, ""};
  }

  return {false,
          "invalid: unsupported TabCommand Operation '" + operation + "'"};
}

ActionStatus BrowserModel::Navigate(const std::string& operation,
                                    const std::optional<std::string>& direction,
                                    const std::optional<int>& amount) {
  static constexpr std::array<const char*, 4> kOps = {"back", "forward",
                                                      "refresh", "scroll"};
  if (!IsOneOf(operation, kOps)) {
    return {false, "invalid: unsupported NavigationCommand Operation"};
  }
  int scroll = ScrollY();
  std::string detail = operation;
  if (operation == "scroll") {
    const std::string dir = direction.value_or("down");
    static constexpr std::array<const char*, 4> kDirs = {"up", "down", "left",
                                                         "right"};
    if (!IsOneOf(dir, kDirs)) {
      return {false, "invalid: unsupported scroll Direction"};
    }
    const int step = std::max(1, amount.value_or(1)) * 120;
    if (dir == "down") scroll += step;
    if (dir == "up") scroll = std::max(0, scroll - step);
    detail += " " + dir + " (y=" + std::to_string(scroll) + ")";
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "browser.scroll_y", std::to_string(scroll)) &&
           InsertLog(s, "Browser_Navigate", detail);
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "failed to persist navigation"};
}

std::string BrowserModel::CurrentScreen() const {
  return store_.GetValue("browser.screen").value_or("home");
}

int BrowserModel::ZoomPercent() const {
  return std::atoi(store_.GetValue("browser.zoom").value_or("100").c_str());
}

bool BrowserModel::IsFullscreen() const {
  return store_.GetValue("browser.fullscreen").value_or("0") == "1";
}

bool BrowserModel::IsSecretMode() const {
  return store_.GetValue("browser.secret").value_or("0") == "1";
}

int BrowserModel::ScrollY() const {
  return std::atoi(store_.GetValue("browser.scroll_y").value_or("0").c_str());
}

ActionStatus BrowserModel::GoToScreen(const std::string& screen) {
  static constexpr std::array<const char*, 9> kScreens = {
      "home",     "bookmarks", "featured", "mostvisited", "history",
      "opentabs", "settings",  "signin",   "addressbar"};
  if (!IsOneOf(screen, kScreens)) {
    return {false, "invalid: unknown browser screen '" + screen + "'"};
  }
  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "browser.screen", screen) &&
           InsertLog(s, "Browser_GoToScreen", screen);
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "failed to switch screen"};
}

ActionStatus BrowserModel::SetScreenOption(const std::string& name,
                                           std::optional<bool> enabled,
                                           std::optional<std::string> zoom_mode,
                                           std::optional<int> zoom_amount) {
  if (name == "fullscreen") {
    const bool on = enabled.value_or(!IsFullscreen());
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertKv(s, "browser.fullscreen", on ? "1" : "0") &&
             InsertLog(s, "Browser_SetScreenOption",
                       on ? "fullscreen=on" : "fullscreen=off");
    });
    return ok ? ActionStatus{true, ""}
              : ActionStatus{false, "failed to persist fullscreen"};
  }
  if (name == "zoom") {
    int z = ZoomPercent();
    const std::string zm = zoom_mode.value_or("set");
    if (zm == "in") {
      z = std::min(300, z + 25);
    } else if (zm == "out") {
      z = std::max(50, z - 25);
    } else if (zm == "set") {
      if (!zoom_amount.has_value() || *zoom_amount < 50 || *zoom_amount > 300) {
        return {false, "invalid: ZoomAmount must be between 50 and 300"};
      }
      z = *zoom_amount;
    } else {
      return {false, "invalid: unknown ZoomMode '" + zm + "'"};
    }
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      return UpsertKv(s, "browser.zoom", std::to_string(z)) &&
             InsertLog(s, "Browser_SetScreenOption",
                       "zoom=" + std::to_string(z) + "%");
    });
    return ok ? ActionStatus{true, ""}
              : ActionStatus{false, "failed to persist zoom"};
  }
  return {false, "invalid: unknown screen option '" + name + "'"};
}

std::vector<PageListEntry> BrowserModel::SearchPageList(
    const std::string& category, const std::string& keyword, int limit) const {
  std::vector<PageListEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) return out;
  const std::string cat = category.empty() ? "bookmark" : category;
  const std::string pat = "%" + keyword + "%";
  const int safe_limit = std::max(1, std::min(limit > 0 ? limit : 20, 100));
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT id, list_name, url, title, details, saved_at, visit_count "
          "FROM browser_page_list "
          "WHERE list_name=?1 AND (title LIKE ?2 COLLATE NOCASE OR url LIKE ?2 "
          "COLLATE NOCASE) ORDER BY saved_at DESC, id DESC LIMIT ?3;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return out;
  }
  sqlite3_bind_text(stmt, 1, cat.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, pat.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 3, safe_limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    PageListEntry e;
    e.id = ReadColText(stmt, 0);
    e.list = ReadColText(stmt, 1);
    e.page.url = ReadColText(stmt, 2);
    e.page.title = ReadColText(stmt, 3);
    e.page.details = ReadColText(stmt, 4);
    e.date = ReadColText(stmt, 5);
    e.visit_count = sqlite3_column_int(stmt, 6);
    out.push_back(std::move(e));
  }
  sqlite3_finalize(stmt);
  return out;
}

ActionStatus BrowserModel::UpdatePageList(
    const std::string& operation, const std::string& list,
    const std::optional<std::string>& item_id,
    const std::optional<WebPage>& page,
    std::optional<PageListEntry>* out_item) {
  if (operation == "save") {
    const std::string target_list = list.empty() ? "bookmark" : list;
    if (target_list != "bookmark") {
      return {false, "rejected: only bookmark list supports save"};
    }
    if (!page.has_value() || Trim(page->title).empty()) {
      return {false, "invalid: Page.Title is required when saving a bookmark"};
    }
    std::string reason;
    const auto norm = NormalizeAndValidateUrl(page->url, reason);
    if (!norm.has_value()) return {false, reason};

    PageListEntry saved;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      saved.id = "bm-" + std::to_string(NextId(s, "browser.list_seq"));
      saved.list = "bookmark";
      saved.page = {*norm, page->title, page->details};
      saved.date = "2026-12-20";
      sqlite3_stmt* ins = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT INTO browser_page_list(id, list_name, url, title, "
              "details, visit_count) VALUES (?1, 'bookmark', ?2, ?3, ?4, 0);",
              -1, &ins, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(ins, 1, saved.id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 2, saved.page.url.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 3, saved.page.title.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 4, saved.page.details.c_str(), -1,
                        SQLITE_TRANSIENT);
      const int rc = sqlite3_step(ins);
      sqlite3_finalize(ins);
      if (rc != SQLITE_DONE) return false;
      return InsertLog(s, "Browser_UpdatePageList",
                       "save " + saved.id + " (" + saved.page.title + ")");
    });
    if (!ok) return {false, "failed to save bookmark"};
    if (out_item) *out_item = saved;
    return {true, ""};
  }

  if (operation == "remove") {
    if (!item_id.has_value() || item_id->empty()) {
      return {false, "invalid: Item.Id is required when removing a bookmark"};
    }
    int changes = 0;
    const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
      sqlite3_stmt* del = nullptr;
      if (sqlite3_prepare_v2(s.Handle(),
                             "DELETE FROM browser_page_list WHERE id=?1 AND "
                             "list_name='bookmark';",
                             -1, &del, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(del, 1, item_id->c_str(), -1, SQLITE_TRANSIENT);
      const int rc = sqlite3_step(del);
      sqlite3_finalize(del);
      changes = sqlite3_changes(s.Handle());
      if (rc != SQLITE_DONE || changes == 0) return false;
      return InsertLog(s, "Browser_UpdatePageList", "remove " + *item_id);
    });
    if (!ok) {
      return {false, "not-found: bookmark '" + *item_id + "' not found"};
    }
    if (out_item) out_item->reset();
    return {true, ""};
  }

  return {false, "invalid: Operation must be save or remove"};
}

std::optional<BrowserMedia> BrowserModel::GetMedia() const {
  if (store_.GetValue("browser.media_active").value_or("0") != "1") {
    return std::nullopt;
  }
  BrowserMedia m;
  m.title = store_.GetValue("browser.media_title").value_or(kMediaPlaylist[0]);
  m.duration_sec = std::atoi(
      store_.GetValue("browser.media_duration").value_or("320").c_str());
  m.position_sec = std::atoi(
      store_.GetValue("browser.media_position").value_or("0").c_str());
  m.playing = store_.GetValue("browser.media_playing").value_or("0") == "1";
  m.track_index =
      std::atoi(store_.GetValue("browser.media_track").value_or("1").c_str());
  return m;
}

ActionStatus BrowserModel::ControlMedia(const std::string& operation,
                                        std::optional<int> position,
                                        std::optional<int> offset,
                                        std::optional<int> ordinal) {
  auto m = GetMedia();
  if (!m.has_value()) {
    return {false, "not-found: no media on current page"};
  }
  static constexpr std::array<const char*, 9> kOps = {
      "play",         "pause",         "restart",   "seek",  "skipforward",
      "skipbackward", "previoustrack", "nexttrack", "skipad"};
  if (!IsOneOf(operation, kOps)) {
    return {false, "invalid: unsupported media operation '" + operation + "'"};
  }
  if (operation == "play") {
    m->playing = true;
  } else if (operation == "pause") {
    m->playing = false;
  } else if (operation == "restart") {
    m->position_sec = 0;
    m->playing = true;
  } else if (operation == "seek") {
    if (!position.has_value() || *position < 0 ||
        (m->duration_sec > 0 && *position > m->duration_sec)) {
      return {false, "invalid: seek Position out of bounds"};
    }
    m->position_sec = *position;
  } else if (operation == "skipforward") {
    const int d = offset.value_or(10);
    if (d < 0) return {false, "invalid: negative Offset"};
    m->position_sec = std::min(m->duration_sec, m->position_sec + d);
  } else if (operation == "skipbackward") {
    const int d = offset.value_or(10);
    if (d < 0) return {false, "invalid: negative Offset"};
    m->position_sec = std::max(0, m->position_sec - d);
  } else if (operation == "nexttrack" || operation == "previoustrack") {
    const int n = static_cast<int>(kMediaPlaylist.size());
    if (ordinal.has_value() && *ordinal >= 1 && *ordinal <= n) {
      m->track_index = *ordinal;
    } else if (operation == "nexttrack") {
      m->track_index = (m->track_index % n) + 1;
    } else {
      m->track_index = ((m->track_index - 2 + n) % n) + 1;
    }
    m->title = kMediaPlaylist[m->track_index - 1];
    m->position_sec = 0;
    m->playing = true;
  } else if (operation == "skipad") {
    m->position_sec = std::min(m->duration_sec, m->position_sec + 15);
  }

  const bool ok = store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "browser.media_title", m->title) &&
           UpsertKv(s, "browser.media_position",
                    std::to_string(m->position_sec)) &&
           UpsertKv(s, "browser.media_playing", m->playing ? "1" : "0") &&
           UpsertKv(s, "browser.media_track", std::to_string(m->track_index)) &&
           InsertLog(s, "Browser_ControlMedia",
                     operation + " @" + std::to_string(m->position_sec) + "s");
  });
  return ok ? ActionStatus{true, ""}
            : ActionStatus{false, "failed to persist media state"};
}

ActionStatus BrowserModel::Exit() {
  RecordAction("Browser_Exit", "Close requested");
  return {true, ""};
}

bool BrowserModel::RecordAction(const std::string& action_name,
                                const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertLog(s, action_name, detail);
  });
}

std::string BrowserModel::LastAction() const {
  return store_.GetValue("browser.last_action").value_or("Ready");
}

std::string BrowserModel::LastDetail() const {
  return store_.GetValue("browser.last_detail").value_or("");
}

int BrowserModel::ActionCount() const {
  sqlite3* db = store_.Handle();
  if (!db) return 0;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM browser_log;", -1, &stmt,
                         nullptr) != SQLITE_OK) {
    return 0;
  }
  int cnt = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
  sqlite3_finalize(stmt);
  return cnt;
}

}  // namespace browser_domain
