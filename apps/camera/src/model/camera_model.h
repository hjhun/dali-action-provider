#pragma once

#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace camera_domain {

struct ActionLogEntry {
  std::string action_name;
  std::string detail;
  std::string updated_at;
};

// Shared SQLite WAL domain store for Camera.
class CameraModel {
 public:
  explicit CameraModel(action_common::StateStore& store);

  bool EnsureSeeded();
  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  action_common::StateStore& store_;
};

}  // namespace camera_domain
