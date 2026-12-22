#include "model/securitycenter_model.h"

#include <json/json.h>
#include <sqlite3.h>

#include <algorithm>
#include <cctype>

namespace securitycenter_domain {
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

bool IsValidPanel(const std::string& p) {
  return p == "status" || p == "permissions" || p == "camera" ||
         p == "microphone" || p == "edp" || p == "whitepaper" ||
         p == "bugbounty";
}

// Returns the panel an AppControl action opens, or nullptr for any name that is
// not exactly one of the actions in res/.
const char* PanelForAction(const std::string& action_name) {
  static constexpr struct {
    const char* action;
    const char* panel;
  } kActions[] = {
      {"App_SecurityCenter.Action.Security_ChangeCameraPermission", "camera"},
      {"App_SecurityCenter.Action.Security_ChangeMicrophonePermission",
       "microphone"},
      {"App_SecurityCenter.Action.Security_ShowBugBounty", "bugbounty"},
      {"App_SecurityCenter.Action.Security_ShowEDP", "edp"},
      {"App_SecurityCenter.Action.Security_ShowSecurityStatusOfDevices",
       "status"},
      {"App_SecurityCenter.Action.Security_ShowWhitepaper", "whitepaper"},
  };
  for (const auto& entry : kActions) {
    if (action_name == entry.action) return entry.panel;
  }
  return nullptr;
}

bool IsValidAppName(const std::string& name) {
  return name.size() <= kMaxAppNameBytes &&
         std::none_of(name.begin(), name.end(),
                      [](unsigned char c) { return c < 0x20 || c == 0x7F; });
}

}  // namespace

std::string SerializeAppControlResult(const OpResult& result) {
  Json::Value root(Json::objectValue);
  root["return"]["Success"] = result.success;
  root["return"]["Reason"] = result.success ? "" : result.reason;
  if (result.success) root["panel"] = result.panel;
  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  return Json::writeString(writer, root);
}

SecuritycenterModel::SecuritycenterModel(action_common::StateStore& store)
    : store_(store) {}

bool SecuritycenterModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS app_permissions ("
      "  app_name TEXT PRIMARY KEY,"
      "  camera_allowed INTEGER NOT NULL DEFAULT 0,"
      "  mic_allowed INTEGER NOT NULL DEFAULT 0"
      ");");
}

bool SecuritycenterModel::UpsertPermission(const AppPermission& p) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT INTO app_permissions (app_name, camera_allowed, mic_allowed) "
      "VALUES (?, ?, ?) "
      "ON CONFLICT(app_name) DO UPDATE SET "
      "  camera_allowed = excluded.camera_allowed, mic_allowed = "
      "excluded.mic_allowed;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, p.app_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 2, p.camera_allowed ? 1 : 0);
  sqlite3_bind_int(stmt, 3, p.mic_allowed ? 1 : 0);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool SecuritycenterModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("securitycenter.seeded").has_value()) return true;

    const std::vector<AppPermission> defaults = {
        {"YouTube", false, true},
        {"Samsung Internet", false, false},
        {"VideoCall", true, true},
        {"SmartThings", true, false},
    };
    for (const auto& p : defaults) {
      if (!UpsertPermission(p)) return false;
    }
    if (!store_.SetValue("securitycenter.panel", "status")) return false;
    if (!store_.SetValue("securitycenter.selected_app", "")) return false;
    if (!store_.SetValue("securitycenter.last_action", "Ready")) return false;
    if (!store_.SetValue("securitycenter.action_count", "0")) return false;
    if (!store_.SetValue("securitycenter.seeded", "1")) return false;
    return true;
  });
}

std::string SecuritycenterModel::ActivePanel() const {
  return store_.GetValue("securitycenter.panel").value_or("status");
}

std::string SecuritycenterModel::SelectedApp() const {
  return store_.GetValue("securitycenter.selected_app").value_or("");
}

OpResult SecuritycenterModel::SetActivePanel(const std::string& panel) {
  const std::string norm = Lower(panel);
  if (!IsValidPanel(norm)) {
    return {false, "invalid: unknown panel '" + panel + "'", ActivePanel(),
            SelectedApp()};
  }
  if (!store_.SetValue("securitycenter.panel", norm)) {
    return {false, "unavailable: db error", ActivePanel(), SelectedApp()};
  }
  return {true, "", norm, SelectedApp()};
}

std::vector<AppPermission> SecuritycenterModel::ListPermissions() const {
  std::vector<AppPermission> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT app_name, camera_allowed, mic_allowed "
      "FROM app_permissions ORDER BY app_name;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    AppPermission p;
    p.app_name = ColText(stmt, 0);
    p.camera_allowed = sqlite3_column_int(stmt, 1) != 0;
    p.mic_allowed = sqlite3_column_int(stmt, 2) != 0;
    items.push_back(std::move(p));
  }
  sqlite3_finalize(stmt);
  return items;
}

OpResult SecuritycenterModel::SetCameraPermission(const std::string& app_name,
                                                  bool allowed) {
  for (auto p : ListPermissions()) {
    if (Lower(p.app_name) == Lower(app_name)) {
      p.camera_allowed = allowed;
      const bool ok =
          store_.RunInTransaction([this, &p](action_common::StateStore&) {
            return UpsertPermission(p);
          });
      return ok ? OpResult{true, "", ActivePanel(), p.app_name}
                : OpResult{false, "unavailable: db error", ActivePanel(), ""};
    }
  }
  return {false, "unavailable: app '" + app_name + "' not found", ActivePanel(),
          ""};
}

OpResult SecuritycenterModel::SetMicPermission(const std::string& app_name,
                                               bool allowed) {
  for (auto p : ListPermissions()) {
    if (Lower(p.app_name) == Lower(app_name)) {
      p.mic_allowed = allowed;
      const bool ok =
          store_.RunInTransaction([this, &p](action_common::StateStore&) {
            return UpsertPermission(p);
          });
      return ok ? OpResult{true, "", ActivePanel(), p.app_name}
                : OpResult{false, "unavailable: db error", ActivePanel(), ""};
    }
  }
  return {false, "unavailable: app '" + app_name + "' not found", ActivePanel(),
          ""};
}

OpResult SecuritycenterModel::HandleAppControl(const std::string& action_name,
                                               const std::string& app_name) {
  const char* panel = PanelForAction(action_name);
  if (panel == nullptr) {
    return {false, "invalid: unsupported action '" + action_name + "'",
            ActivePanel(), SelectedApp()};
  }
  if (!IsValidAppName(app_name)) {
    return {false,
            "invalid: AppName must be at most " +
                std::to_string(kMaxAppNameBytes) +
                " bytes without control characters",
            ActivePanel(), SelectedApp()};
  }

  const bool ok = store_.RunInTransaction(
      [this, panel, &app_name, &action_name](action_common::StateStore&) {
        if (!store_.SetValue("securitycenter.panel", panel)) return false;
        if (!store_.SetValue("securitycenter.selected_app", app_name))
          return false;
        if (!store_.SetValue("securitycenter.last_action",
                             app_name.empty()
                                 ? action_name
                                 : (action_name + " (" + app_name + ")")))
          return false;
        return store_.SetValue("securitycenter.action_count",
                               std::to_string(ActionCount() + 1));
      });
  return ok ? OpResult{true, "", panel, app_name}
            : OpResult{false, "unavailable: db error", ActivePanel(), ""};
}

bool SecuritycenterModel::RecordAction(const std::string& action,
                                       const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("securitycenter.last_action", entry)) return false;
        return store_.SetValue("securitycenter.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string SecuritycenterModel::LastAction() const {
  return store_.GetValue("securitycenter.last_action").value_or("Ready");
}

int SecuritycenterModel::ActionCount() const {
  const auto val = store_.GetValue("securitycenter.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace securitycenter_domain
