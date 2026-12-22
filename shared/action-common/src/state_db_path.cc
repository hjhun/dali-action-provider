#include "action_common/state_db_path.h"

namespace action_common {

std::string SharedStateDbPath(const std::string& data_path,
                              const std::string& db_filename) {
  if (data_path.empty()) return {};
  const char* separator = data_path.back() == '/' ? "" : "/";
  return data_path + separator + db_filename;
}

}  // namespace action_common
