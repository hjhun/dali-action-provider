#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "action_common/state_store.h"

namespace multiview_domain {

struct ActionStatus {
  bool success = false;
  std::string reason;
};

struct AppInfo {
  std::string app_id;
  std::string name;
};

struct ScreenSlot {
  std::string slot_id;  // slot1 .. slot4
  std::string app_id;   // empty if vacant
  std::string app_name;
  std::string size_level;  // equal | small | large
  std::string
      position;  // left/right/top/bottom/top_left/.../main/sub/full/hidden
  bool is_focused = false;
};

struct MultiViewLayout {
  bool active = false;
  std::string layout_type;  // split2 | split3 | split4 | pip
  std::string pip_corner;   // top_left | top_right | bottom_left | bottom_right
  std::string fullscreen_slot;  // empty when not fullscreen
  std::vector<ScreenSlot> screens;
};

// Shared SQLite WAL domain store for Samsung MultiView.
class MultiviewModel {
 public:
  explicit MultiviewModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::optional<MultiViewLayout> GetModeInfo() const;
  MultiViewLayout GetLayoutSnapshot() const;
  std::vector<AppInfo> GetRunningApps() const;
  std::vector<AppInfo> GetSupportedApps(const std::string& slot_id) const;
  std::string AppNameFor(const std::string& app_id) const;

  ActionStatus Launch(std::optional<MultiViewLayout>* out_layout);
  ActionStatus LaunchSplit(
      const std::string& layout_type,
      const std::vector<std::pair<std::string, std::string>>& screens,
      std::optional<MultiViewLayout>* out_layout);
  ActionStatus OpenPip(const std::string& app_id,
                       std::optional<MultiViewLayout>* out_layout);
  ActionStatus AddApp(const std::string& slot_id, const std::string& app_id,
                      std::optional<MultiViewLayout>* out_layout);
  ActionStatus RemoveApp(const std::string& slot_id,
                         std::optional<MultiViewLayout>* out_layout);
  ActionStatus SetFocus(const std::string& slot_id);
  ActionStatus SetFullscreen(const std::string& slot_id);
  ActionStatus SetPipPosition(const std::string& corner);
  ActionStatus SetScreenSize(const std::string& slot_id,
                             const std::string& size_level,
                             std::optional<MultiViewLayout>* out_layout);
  ActionStatus SwapPip(std::optional<MultiViewLayout>* out_layout);
  ActionStatus Close();

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;

 private:
  bool PersistLayout(const MultiViewLayout& layout);
  static int SlotCountFor(const std::string& layout_type);
  static std::vector<std::string> PositionsFor(const std::string& layout_type);

  action_common::StateStore& store_;
};

}  // namespace multiview_domain
