#pragma once

#include <app_common.h>

#include <cstdlib>
#include <memory>
#include <string>

namespace action_common {

// Data directory of the running application, or "" when there is none.
// Header-only, so that action-core itself does not need the app framework.
inline std::string AppDataPath() {
  const std::unique_ptr<char, decltype(&std::free)> path(app_get_data_path(),
                                                         std::free);
  return path ? std::string(path.get()) : std::string();
}

}  // namespace action_common
