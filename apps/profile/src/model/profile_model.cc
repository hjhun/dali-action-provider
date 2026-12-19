#include "model/profile_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>

namespace profile_domain {
namespace {

std::string ColText(sqlite3_stmt* stmt, int col) {
  const auto* s = sqlite3_column_text(stmt, col);
  return s ? reinterpret_cast<const char*>(s) : "";
}

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

UserProfile RowToProfile(sqlite3_stmt* stmt) {
  UserProfile p;
  p.name = ColText(stmt, 0);
  p.role = ColText(stmt, 1);
  p.image_url = ColText(stmt, 2);
  p.is_current = sqlite3_column_int(stmt, 3) != 0;
  p.color_hex = static_cast<unsigned int>(sqlite3_column_int64(stmt, 4));
  return p;
}

}  // namespace

ProfileModel::ProfileModel(action_common::StateStore& store) : store_(store) {}

bool ProfileModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS user_profiles ("
      "  name TEXT PRIMARY KEY,"
      "  role TEXT NOT NULL,"
      "  image_url TEXT,"
      "  is_current INTEGER NOT NULL DEFAULT 0,"
      "  color_hex INTEGER NOT NULL DEFAULT 2450155,"
      "  sort_order INTEGER NOT NULL DEFAULT 0"
      ");");
}

bool ProfileModel::InsertProfile(const UserProfile& p) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT OR REPLACE INTO user_profiles "
      "(name, role, image_url, is_current, color_hex, sort_order) "
      "VALUES (?, ?, ?, ?, ?, (SELECT COALESCE(MAX(sort_order), -1) + 1 FROM "
      "user_profiles));";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, p.name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, p.role.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, p.image_url.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 4, p.is_current ? 1 : 0);
  sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(p.color_hex));
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool ProfileModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("profile.seeded").has_value()) return true;

    const std::vector<UserProfile> defaults = {
        {"Minho", "Owner · Primary", "https://cdn.samsung.local/p/minho.png",
         true, 0x2563EB},
        {"Family", "Shared Living Room",
         "https://cdn.samsung.local/p/family.png", false, 0x7C3AED},
        {"Kids", "Parental Controls ON", "https://cdn.samsung.local/p/kids.png",
         false, 0x16A34A},
        {"Guest", "Temporary Access", "https://cdn.samsung.local/p/guest.png",
         false, 0x64748B},
    };
    for (const auto& p : defaults) {
      if (!InsertProfile(p)) return false;
    }
    if (!store_.SetValue("profile.active_screen", "list")) return false;
    if (!store_.SetValue("profile.seeded", "1")) return false;
    if (!store_.SetValue("profile.last_action", "Ready")) return false;
    if (!store_.SetValue("profile.action_count", "0")) return false;
    return true;
  });
}

std::vector<UserProfile> ProfileModel::GetProfiles() const {
  std::vector<UserProfile> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT name, role, image_url, is_current, color_hex "
      "FROM user_profiles ORDER BY sort_order, name;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    items.push_back(RowToProfile(stmt));
  }
  sqlite3_finalize(stmt);
  return items;
}

std::optional<UserProfile> ProfileModel::GetCurrentProfile() const {
  for (const auto& p : GetProfiles()) {
    if (p.is_current) return p;
  }
  return std::nullopt;
}

OpResult ProfileModel::SwitchProfile(const std::string& name) {
  if (name.empty()) {
    return {false, "invalid: profile name must not be empty", std::nullopt};
  }
  const auto profiles = GetProfiles();
  std::optional<UserProfile> target;
  for (const auto& p : profiles) {
    if (Lower(p.name) == Lower(name)) {
      target = p;
      break;
    }
  }
  if (!target.has_value()) {
    return {false, "unavailable: profile '" + name + "' not found",
            std::nullopt};
  }
  if (target->is_current) {
    return {true, "noop: already active", target};
  }
  target->is_current = true;
  const bool ok =
      store_.RunInTransaction([this, &target](action_common::StateStore&) {
        sqlite3* db = store_.Handle();
        if (!db) return false;
        if (!store_.Exec("UPDATE user_profiles SET is_current = 0;"))
          return false;
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "UPDATE user_profiles SET is_current = 1 WHERE name = ?;";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
          return false;
        sqlite3_bind_text(stmt, 1, target->name.c_str(), -1, SQLITE_TRANSIENT);
        const bool updated = sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        return updated;
      });
  return ok ? OpResult{true, "", target}
            : OpResult{false, "unavailable: db error", std::nullopt};
}

std::string ProfileModel::ActiveScreen() const {
  return store_.GetValue("profile.active_screen").value_or("list");
}

OpResult ProfileModel::GoToScreen(const std::string& screen_name) {
  if (screen_name.empty()) {
    return {false, "invalid: screen name must not be empty", std::nullopt};
  }
  const std::string norm = Lower(screen_name);
  if (norm != "list" && norm != "manage" && norm != "info") {
    return {false,
            "invalid: unsupported profile screen '" + screen_name +
                "' (expected list, manage, or info)",
            std::nullopt};
  }
  if (!store_.SetValue("profile.active_screen", norm)) {
    return {false, "unavailable: db error", std::nullopt};
  }
  return {true, "", GetCurrentProfile()};
}

bool ProfileModel::RecordAction(const std::string& action,
                                const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("profile.last_action", entry)) return false;
        return store_.SetValue("profile.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string ProfileModel::LastAction() const {
  return store_.GetValue("profile.last_action").value_or("Ready");
}

int ProfileModel::ActionCount() const {
  const auto val = store_.GetValue("profile.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace profile_domain
