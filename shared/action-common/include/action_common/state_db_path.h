#pragma once

#include <string>

namespace action_common {

// Path of the SQLite WAL database a package shares between its UI and service
// applications. data_path is the app's data directory (app_get_data_path()).
// When it is empty the result is empty too, and StateStore::Open() fails: a
// guessed directory could belong to another user.
std::string SharedStateDbPath(const std::string& data_path,
                              const std::string& db_filename = "state.db");

}  // namespace action_common
