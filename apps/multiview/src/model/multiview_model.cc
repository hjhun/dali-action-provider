#include "model/multiview_model.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <set>

namespace multiview_domain {
namespace {

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS mv_slots (
  slot_id    TEXT PRIMARY KEY,
  app_id     TEXT NOT NULL DEFAULT '',
  size_level TEXT NOT NULL DEFAULT 'equal',
  position   TEXT NOT NULL DEFAULT '',
  is_focused INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS mv_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

const std::array<AppInfo, 6> kCatalog = {{
    {"org.tizen.dali.broadcast", "Live TV"},
    {"org.tizen.dali.video", "Samsung Video"},
    {"org.tizen.dali.browser", "Internet Browser"},
    {"org.tizen.dali.gaming", "Gaming Hub"},
    {"org.tizen.dali.music", "Samsung Music"},
    {"org.tizen.dali.iot", "SmartThings"},
}};

const std::array<const char*, 4> kValidSlots = {"slot1", "slot2", "slot3",
                                                "slot4"};
const std::array<const char*, 4> kValidCorners = {
    "top_left", "top_right", "bottom_left", "bottom_right"};

template <size_t N>
bool IsOneOf(const std::string& val, const std::array<const char*, N>& opts) {
  return std::find(opts.begin(), opts.end(), val) != opts.end();
}

std::string ReadColText(sqlite3_stmt* stmt, int col) {
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) return {};
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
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
          "INSERT INTO mv_log(action_name, detail) VALUES (?1, ?2);", -1, &stmt,
          nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(stmt, 1, action_name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, detail.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) return false;
  return UpsertKv(s, "mv.last_action", action_name) &&
         UpsertKv(s, "mv.last_detail", detail);
}

bool IsKnownApp(const std::string& app_id) {
  return std::any_of(kCatalog.begin(), kCatalog.end(),
                     [&](const AppInfo& a) { return a.app_id == app_id; });
}

}  // namespace

MultiviewModel::MultiviewModel(action_common::StateStore& store)
    : store_(store) {}

int MultiviewModel::SlotCountFor(const std::string& layout_type) {
  if (layout_type == "split3") return 3;
  if (layout_type == "split4") return 4;
  return 2;
}

std::vector<std::string> MultiviewModel::PositionsFor(
    const std::string& layout_type) {
  if (layout_type == "pip") return {"main", "sub"};
  if (layout_type == "split3") return {"left", "top_right", "bottom_right"};
  if (layout_type == "split4") {
    return {"top_left", "top_right", "bottom_left", "bottom_right"};
  }
  return {"left", "right"};
}

std::string MultiviewModel::AppNameFor(const std::string& app_id) const {
  if (app_id.empty()) return "Empty Slot";
  for (const auto& a : kCatalog) {
    if (a.app_id == app_id) return a.name;
  }
  return app_id;
}

bool MultiviewModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  if (!store_.Exec(kSchemaSql)) return false;
  if (store_.GetValue("mv.v4_seeded") == "1") return true;

  MultiViewLayout init;
  init.active = true;
  init.layout_type = "split2";
  init.pip_corner = "bottom_right";
  init.fullscreen_slot.clear();
  init.screens = {
      {"slot1", "org.tizen.dali.broadcast", "Live TV", "equal", "left", true},
      {"slot2", "org.tizen.dali.browser", "Internet Browser", "equal", "right",
       false},
  };
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return UpsertKv(s, "mv.v4_seeded", "1") && UpsertKv(s, "mv.active", "1") &&
           UpsertKv(s, "mv.layout_type", init.layout_type) &&
           UpsertKv(s, "mv.pip_corner", init.pip_corner) &&
           UpsertKv(s, "mv.fullscreen_slot", "") &&
           s.Exec("DELETE FROM mv_slots;") &&
           s.Exec(
               "INSERT INTO mv_slots(slot_id, app_id, size_level, position, "
               "is_focused) VALUES "
               "('slot1','org.tizen.dali.broadcast','equal','left',1),"
               "('slot2','org.tizen.dali.browser','equal','right',0);") &&
           InsertLog(s, "Seed", "split2: Live TV + Internet Browser");
  });
}

bool MultiviewModel::PersistLayout(const MultiViewLayout& layout) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    if (!UpsertKv(s, "mv.active", layout.active ? "1" : "0") ||
        !UpsertKv(s, "mv.layout_type", layout.layout_type) ||
        !UpsertKv(s, "mv.pip_corner", layout.pip_corner) ||
        !UpsertKv(s, "mv.fullscreen_slot", layout.fullscreen_slot) ||
        !s.Exec("DELETE FROM mv_slots;")) {
      return false;
    }
    const auto positions = PositionsFor(layout.layout_type);
    for (size_t i = 0; i < layout.screens.size(); ++i) {
      const auto& sc = layout.screens[i];
      std::string pos =
          !layout.fullscreen_slot.empty()
              ? (sc.slot_id == layout.fullscreen_slot ? "full" : "hidden")
              : (i < positions.size() ? positions[i] : sc.position);
      sqlite3_stmt* ins = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT INTO mv_slots(slot_id, app_id, size_level, position, "
              "is_focused) VALUES (?1, ?2, ?3, ?4, ?5);",
              -1, &ins, nullptr) != SQLITE_OK) {
        return false;
      }
      sqlite3_bind_text(ins, 1, sc.slot_id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 2, sc.app_id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 3, sc.size_level.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(ins, 4, pos.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_int(ins, 5, sc.is_focused ? 1 : 0);
      const int rc = sqlite3_step(ins);
      sqlite3_finalize(ins);
      if (rc != SQLITE_DONE) return false;
    }
    return true;
  });
}

MultiViewLayout MultiviewModel::GetLayoutSnapshot() const {
  MultiViewLayout layout;
  layout.active = store_.GetValue("mv.active").value_or("0") == "1";
  layout.layout_type = store_.GetValue("mv.layout_type").value_or("split2");
  layout.pip_corner = store_.GetValue("mv.pip_corner").value_or("bottom_right");
  layout.fullscreen_slot = store_.GetValue("mv.fullscreen_slot").value_or("");

  sqlite3* db = store_.Handle();
  if (!db) return layout;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db,
          "SELECT slot_id, app_id, size_level, position, is_focused "
          "FROM mv_slots ORDER BY slot_id;",
          -1, &stmt, nullptr) != SQLITE_OK) {
    return layout;
  }
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ScreenSlot sc;
    sc.slot_id = ReadColText(stmt, 0);
    sc.app_id = ReadColText(stmt, 1);
    sc.app_name = AppNameFor(sc.app_id);
    sc.size_level = ReadColText(stmt, 2);
    sc.position = ReadColText(stmt, 3);
    sc.is_focused = sqlite3_column_int(stmt, 4) != 0;
    layout.screens.push_back(std::move(sc));
  }
  sqlite3_finalize(stmt);
  return layout;
}

std::optional<MultiViewLayout> MultiviewModel::GetModeInfo() const {
  auto layout = GetLayoutSnapshot();
  if (!layout.active) return std::nullopt;
  return layout;
}

std::vector<AppInfo> MultiviewModel::GetRunningApps() const {
  std::vector<AppInfo> out;
  const auto layout = GetLayoutSnapshot();
  if (!layout.active) return out;
  for (const auto& sc : layout.screens) {
    if (!sc.app_id.empty()) out.push_back({sc.app_id, AppNameFor(sc.app_id)});
  }
  return out;
}

std::vector<AppInfo> MultiviewModel::GetSupportedApps(
    const std::string& slot_id) const {
  std::vector<AppInfo> out;
  if (!IsOneOf(slot_id, kValidSlots)) return out;
  std::set<std::string> in_use;
  const auto layout = GetLayoutSnapshot();
  if (layout.active) {
    for (const auto& sc : layout.screens) {
      if (!sc.app_id.empty()) in_use.insert(sc.app_id);
    }
  }
  for (const auto& a : kCatalog) {
    if (in_use.count(a.app_id) == 0) out.push_back(a);
  }
  return out;
}

ActionStatus MultiviewModel::Launch(
    std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (cur.active) {
    if (out_layout) *out_layout = cur;
    return {true, ""};
  }
  MultiViewLayout next;
  next.active = true;
  next.layout_type = "split2";
  next.pip_corner = "bottom_right";
  next.screens = {
      {"slot1", "org.tizen.dali.broadcast", "Live TV", "equal", "left", true},
      {"slot2", "org.tizen.dali.browser", "Internet Browser", "equal", "right",
       false},
  };
  if (!PersistLayout(next)) return {false, "failed to launch multiview"};
  RecordAction("MultiView_Launch", "split2");
  if (out_layout) *out_layout = GetModeInfo();
  return {true, ""};
}

ActionStatus MultiviewModel::LaunchSplit(
    const std::string& layout_type,
    const std::vector<std::pair<std::string, std::string>>& screens,
    std::optional<MultiViewLayout>* out_layout) {
  if (layout_type != "split2" && layout_type != "split3" &&
      layout_type != "split4") {
    return {false, "invalid: LayoutType must be split2, split3, or split4"};
  }
  auto cur = GetLayoutSnapshot();
  if (cur.active && !cur.fullscreen_slot.empty()) {
    return {false,
            "rejected: cannot LaunchSplit while a slot is fullscreen; restore "
            "with SetScreenSize equal first"};
  }
  const int count = SlotCountFor(layout_type);
  const auto positions = PositionsFor(layout_type);
  MultiViewLayout next;
  next.active = true;
  next.layout_type = layout_type;
  next.pip_corner = cur.pip_corner.empty() ? "bottom_right" : cur.pip_corner;
  for (int i = 0; i < count; ++i) {
    const std::string sid = "slot" + std::to_string(i + 1);
    std::string app_id;
    for (const auto& pair : screens) {
      if (pair.first == sid) {
        app_id = pair.second;
        break;
      }
    }
    if (!app_id.empty() && !IsKnownApp(app_id)) {
      return {false, "invalid: unsupported app '" + app_id + "'"};
    }
    next.screens.push_back(
        {sid, app_id, AppNameFor(app_id), "equal", positions[i], i == 0});
  }
  if (!PersistLayout(next)) return {false, "failed to persist split layout"};
  RecordAction("MultiView_LaunchSplit", layout_type);
  if (out_layout) *out_layout = GetModeInfo();
  return {true, ""};
}

ActionStatus MultiviewModel::OpenPip(
    const std::string& app_id, std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (cur.active && !cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot OpenPip while a slot is fullscreen"};
  }
  if (!IsKnownApp(app_id)) {
    return {false, "invalid: unsupported app '" + app_id + "'"};
  }
  std::string main_app = "org.tizen.dali.broadcast";
  if (cur.active && !cur.screens.empty() && !cur.screens[0].app_id.empty() &&
      cur.screens[0].app_id != app_id) {
    main_app = cur.screens[0].app_id;
  }
  MultiViewLayout next;
  next.active = true;
  next.layout_type = "pip";
  next.pip_corner = cur.pip_corner.empty() ? "bottom_right" : cur.pip_corner;
  next.screens = {
      {"slot1", main_app, AppNameFor(main_app), "large", "main", true},
      {"slot2", app_id, AppNameFor(app_id), "small", "sub", false},
  };
  if (!PersistLayout(next)) return {false, "failed to persist pip layout"};
  RecordAction("MultiView_OpenPip", AppNameFor(app_id));
  if (out_layout) *out_layout = GetModeInfo();
  return {true, ""};
}

ActionStatus MultiviewModel::AddApp(
    const std::string& slot_id, const std::string& app_id,
    std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (!cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot AddApp while a slot is fullscreen"};
  }
  if (!IsKnownApp(app_id)) {
    return {false, "invalid: unsupported app '" + app_id + "'"};
  }
  for (auto& sc : cur.screens) {
    if (sc.slot_id == slot_id) {
      if (!sc.app_id.empty()) {
        return {false, "rejected: slot '" + slot_id + "' is already occupied"};
      }
      sc.app_id = app_id;
      sc.app_name = AppNameFor(app_id);
      if (!PersistLayout(cur)) return {false, "failed to persist AddApp"};
      RecordAction("MultiView_AddApp", slot_id + " -> " + sc.app_name);
      if (out_layout) *out_layout = GetModeInfo();
      return {true, ""};
    }
  }
  return {false, "invalid: unknown slot '" + slot_id + "'"};
}

ActionStatus MultiviewModel::RemoveApp(
    const std::string& slot_id, std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (!cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot RemoveApp while a slot is fullscreen"};
  }
  for (auto& sc : cur.screens) {
    if (sc.slot_id == slot_id) {
      sc.app_id.clear();
      sc.app_name = "Empty Slot";
      if (!PersistLayout(cur)) return {false, "failed to persist RemoveApp"};
      RecordAction("MultiView_RemoveApp", slot_id);
      if (out_layout) *out_layout = GetModeInfo();
      return {true, ""};
    }
  }
  return {false, "invalid: unknown slot '" + slot_id + "'"};
}

ActionStatus MultiviewModel::SetFocus(const std::string& slot_id) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (!cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot SetFocus while a slot is fullscreen"};
  }
  bool found = false;
  for (auto& sc : cur.screens) {
    sc.is_focused = (sc.slot_id == slot_id);
    if (sc.is_focused) found = true;
  }
  if (!found) return {false, "invalid: unknown slot '" + slot_id + "'"};
  if (!PersistLayout(cur)) return {false, "failed to persist focus"};
  RecordAction("MultiView_SetFocus", slot_id);
  return {true, ""};
}

ActionStatus MultiviewModel::SetFullscreen(const std::string& slot_id) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  bool found = false;
  for (auto& sc : cur.screens) {
    if (sc.slot_id == slot_id) found = true;
    sc.is_focused = (sc.slot_id == slot_id);
  }
  if (!found) return {false, "invalid: unknown slot '" + slot_id + "'"};
  cur.fullscreen_slot = slot_id;
  if (!PersistLayout(cur)) return {false, "failed to persist fullscreen"};
  RecordAction("MultiView_SetFullscreen", slot_id);
  return {true, ""};
}

ActionStatus MultiviewModel::SetPipPosition(const std::string& corner) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (!cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot SetPipPosition while fullscreen"};
  }
  if (cur.layout_type != "pip") {
    return {false, "rejected: SetPipPosition requires pip layout"};
  }
  if (!IsOneOf(corner, kValidCorners)) {
    return {false, "invalid: unknown PipCorner '" + corner + "'"};
  }
  cur.pip_corner = corner;
  if (!PersistLayout(cur)) return {false, "failed to persist pip corner"};
  RecordAction("MultiView_SetPipPosition", corner);
  return {true, ""};
}

ActionStatus MultiviewModel::SetScreenSize(
    const std::string& slot_id, const std::string& size_level,
    std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (size_level != "equal" && size_level != "small" && size_level != "large") {
    return {false, "invalid: SizeLevel must be equal, small, or large"};
  }
  if (!cur.fullscreen_slot.empty()) {
    if (size_level != "equal") {
      return {false,
              "rejected: while fullscreen only SizeLevel=equal is accepted to "
              "restore the layout"};
    }
    cur.fullscreen_slot.clear();
    if (!PersistLayout(cur)) return {false, "failed to restore fullscreen"};
    RecordAction("MultiView_SetScreenSize", "restored from fullscreen");
    if (out_layout) *out_layout = GetModeInfo();
    return {true, ""};
  }
  bool found = false;
  for (auto& sc : cur.screens) {
    if (sc.slot_id == slot_id) {
      sc.size_level = size_level;
      found = true;
    } else if (size_level == "equal") {
      sc.size_level = "equal";
    } else if (size_level == "large") {
      sc.size_level = "small";
    } else {
      sc.size_level = "large";
    }
  }
  if (!found) return {false, "invalid: unknown slot '" + slot_id + "'"};
  if (!PersistLayout(cur)) return {false, "failed to persist screen size"};
  RecordAction("MultiView_SetScreenSize", slot_id + "=" + size_level);
  if (out_layout) *out_layout = GetModeInfo();
  return {true, ""};
}

ActionStatus MultiviewModel::SwapPip(
    std::optional<MultiViewLayout>* out_layout) {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is off"};
  if (!cur.fullscreen_slot.empty()) {
    return {false, "rejected: cannot SwapPip while fullscreen"};
  }
  if (cur.layout_type != "pip" || cur.screens.size() < 2) {
    return {false, "rejected: SwapPip requires pip layout"};
  }
  std::swap(cur.screens[0].app_id, cur.screens[1].app_id);
  std::swap(cur.screens[0].app_name, cur.screens[1].app_name);
  if (!PersistLayout(cur)) return {false, "failed to swap pip"};
  RecordAction("MultiView_SwapPip",
               cur.screens[0].app_name + " <-> " + cur.screens[1].app_name);
  if (out_layout) *out_layout = GetModeInfo();
  return {true, ""};
}

ActionStatus MultiviewModel::Close() {
  auto cur = GetLayoutSnapshot();
  if (!cur.active) return {false, "not-running: multiview is already closed"};
  cur.active = false;
  cur.fullscreen_slot.clear();
  if (!PersistLayout(cur)) return {false, "failed to close multiview"};
  RecordAction("MultiView_Close", "closed");
  return {true, ""};
}

bool MultiviewModel::RecordAction(const std::string& action_name,
                                  const std::string& detail) {
  return store_.RunInTransaction([&](action_common::StateStore& s) {
    return InsertLog(s, action_name, detail);
  });
}

std::string MultiviewModel::LastAction() const {
  return store_.GetValue("mv.last_action").value_or("Ready");
}

std::string MultiviewModel::LastDetail() const {
  return store_.GetValue("mv.last_detail").value_or("");
}

}  // namespace multiview_domain
