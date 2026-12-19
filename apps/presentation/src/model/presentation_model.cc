#include "model/presentation_model.h"

#include <sqlite3.h>

#include <ctime>
#include <sstream>

namespace presentation_domain {
namespace {

std::string NowIso() {
  std::time_t now = std::time(nullptr);
  char buf[32] = {};
  std::tm tm_buf{};
  gmtime_r(&now, &tm_buf);
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_buf);
  return buf;
}

std::string ColText(sqlite3_stmt* stmt, int col) {
  const auto* s = sqlite3_column_text(stmt, col);
  return s ? reinterpret_cast<const char*>(s) : "";
}

std::string Escape(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (char c : in) {
    if (c == '\\' || c == '|' || c == '\n') {
      out.push_back('\\');
      out.push_back(c == '\n' ? 'n' : c);
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::string Unescape(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '\\' && i + 1 < in.size()) {
      ++i;
      out.push_back(in[i] == 'n' ? '\n' : in[i]);
    } else {
      out.push_back(in[i]);
    }
  }
  return out;
}

}  // namespace

PresentationModel::PresentationModel(action_common::StateStore& store)
    : store_(store) {}

bool PresentationModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS nudges ("
      "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "  title TEXT NOT NULL,"
      "  contents_raw TEXT NOT NULL,"
      "  created_at TEXT NOT NULL"
      ");");
}

std::string PresentationModel::SerializeContents(
    const std::vector<NudgeContentItem>& items) {
  std::ostringstream oss;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) oss << '\n';
    oss << Escape(items[i].type) << '|' << Escape(items[i].value);
  }
  return oss.str();
}

std::vector<NudgeContentItem> PresentationModel::ParseContents(
    const std::string& raw) {
  std::vector<NudgeContentItem> items;
  std::istringstream iss(raw);
  std::string line;
  while (std::getline(iss, line)) {
    if (line.empty()) continue;
    size_t split = std::string::npos;
    for (size_t i = 0; i < line.size(); ++i) {
      if (line[i] == '\\') {
        ++i;
        continue;
      }
      if (line[i] == '|') {
        split = i;
        break;
      }
    }
    if (split == std::string::npos) continue;
    items.push_back(
        {Unescape(line.substr(0, split)), Unescape(line.substr(split + 1))});
  }
  return items;
}

bool PresentationModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("presentation.seeded").has_value()) return true;

    const std::vector<NudgeContentItem> defaults = {
        {"text", "Optimize picture & sound automatically for tonight's movie."},
        {"tip", "Adaptive Sound Pro and Filmmaker Mode are ready to enable."},
        {"action", "Enable Movie Preset"},
        {"action", "Dismiss"},
    };
    const std::string raw = SerializeContents(defaults);
    sqlite3* db = store_.Handle();
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO nudges (title, contents_raw, created_at) VALUES (?, ?, "
        "?);";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    const std::string ts = NowIso();
    sqlite3_bind_text(stmt, 1, "Smart Viewing Tip", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, raw.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, ts.c_str(), -1, SQLITE_TRANSIENT);
    const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    if (!ok) return false;

    if (!store_.SetValue("presentation.seeded", "1")) return false;
    if (!store_.SetValue("presentation.last_action", "Ready")) return false;
    if (!store_.SetValue("presentation.action_count", "0")) return false;
    return true;
  });
}

OpResult PresentationModel::ShowNudge(
    const std::string& title, const std::vector<NudgeContentItem>& contents) {
  if (contents.empty()) {
    return {false, "invalid: nudge contents must not be empty"};
  }
  const std::string resolved_title = title.empty() ? "Assistant Nudge" : title;
  const std::string raw = SerializeContents(contents);
  const std::string ts = NowIso();
  const bool ok = store_.RunInTransaction([this, &resolved_title, &raw,
                                           &ts](action_common::StateStore&) {
    sqlite3* db = store_.Handle();
    if (!db) return false;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO nudges (title, contents_raw, created_at) VALUES (?, ?, "
        "?);";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
      return false;
    sqlite3_bind_text(stmt, 1, resolved_title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, raw.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, ts.c_str(), -1, SQLITE_TRANSIENT);
    const bool inserted = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return inserted;
  });
  return ok ? OpResult{true, ""} : OpResult{false, "unavailable: db error"};
}

std::vector<NudgeCard> PresentationModel::History(int limit) const {
  std::vector<NudgeCard> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id, title, contents_raw, created_at FROM nudges "
      "ORDER BY id DESC LIMIT ?;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  sqlite3_bind_int(stmt, 1, limit > 0 ? limit : 8);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    NudgeCard c;
    c.id = sqlite3_column_int(stmt, 0);
    c.title = ColText(stmt, 1);
    c.contents = ParseContents(ColText(stmt, 2));
    c.created_at = ColText(stmt, 3);
    items.push_back(std::move(c));
  }
  sqlite3_finalize(stmt);
  return items;
}

NudgeCard PresentationModel::ActiveNudge() const {
  const auto hist = History(1);
  if (!hist.empty()) return hist.front();
  return {0, "No Active Nudge", {}, ""};
}

bool PresentationModel::RecordAction(const std::string& action,
                                     const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("presentation.last_action", entry)) return false;
        return store_.SetValue("presentation.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string PresentationModel::LastAction() const {
  return store_.GetValue("presentation.last_action").value_or("Ready");
}

int PresentationModel::ActionCount() const {
  const auto val = store_.GetValue("presentation.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace presentation_domain
