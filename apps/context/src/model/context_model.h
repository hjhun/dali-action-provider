#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace context_domain {

struct ContextCatalogEntry {
  std::string plugin;
  std::string data_key;
  std::string type;
  std::string scope;
  std::string share_mode;
  std::string description;
  bool sensitive = false;
  int pii_level = 0;
};

struct ContextRecord {
  std::string plugin;
  std::string data_key;
  std::string timestamp;  // ISO-like YYYY-MM-DD HH:MM:SS
  std::string data_value;
  std::string puid;
  int pii_level = 0;
};

struct WeatherForecast {
  std::string forecast_json;
  std::string cp_name;
  std::string cp_icon;
  std::string cp_link;
};

class ContextModel {
 public:
  explicit ContextModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::vector<ContextCatalogEntry> GetCatalog(
      const std::vector<std::string>& plugins_filter = {}) const;

  std::vector<ContextRecord> GetData(const std::vector<std::string>& keys,
                                     const std::vector<std::string>& puids,
                                     std::optional<int> count,
                                     const std::string& start_time,
                                     const std::string& end_time,
                                     bool sensitive_only) const;

  std::vector<ContextRecord> GetPluginContext(
      const std::string& plugin, const std::string& key,
      const std::string& puid, std::optional<int> count,
      const std::string& start_time, const std::string& end_time) const;

  WeatherForecast GetWeatherForecast(const std::string& latitude,
                                     const std::string& longitude) const;

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  bool InsertCatalog(const ContextCatalogEntry& e);
  bool InsertRecord(const ContextRecord& r);

  action_common::StateStore& store_;
};

}  // namespace context_domain
