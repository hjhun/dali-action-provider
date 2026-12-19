#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace iot_domain {

struct ActionStatus {
  bool success = false;
  std::string reason;
};

struct LocationInfo {
  std::string id;
  std::string name;
  double latitude = 0.0;
  double longitude = 0.0;
  double radius = 150.0;
  bool is_self = false;
};

struct RoomInfo {
  std::string id;
  std::string name;
  std::string location_id;
  std::string location_name;
};

struct DeviceInfo {
  std::string id;
  std::string name;
  std::string location_id;
  std::string location_name;
  std::string room_id;
  std::string room_name;
  std::string category;  // AirConditioner | Television | Light | RobotCleaner |
                         // Refrigerator | Camera
  bool health = true;
  bool favorite = false;
  bool switch_on = true;
  std::string status_summary;
  bool is_self_home = true;
};

struct CapabilityStatus {
  std::string component;   // "main"
  std::string capability;  // "switch", "airConditionerMode", ...
  std::string attribute;
  std::string value;
  std::string unit;
  std::string timestamp;
};

struct SupportedCommand {
  std::string component;
  std::string capability;
  std::string command_name;
  std::string arguments_schema;
};

struct SceneInfo {
  std::string id;
  std::string name;
  std::string location_id;
  std::string location_name;
  std::string summary;
};

// Shared SQLite WAL domain store for Samsung SmartThings / IoT.
class IotModel {
 public:
  explicit IotModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::vector<LocationInfo> GetLocations() const;
  std::optional<LocationInfo> GetSelfLocation() const;
  std::vector<RoomInfo> GetRooms(const std::string& location_id = "",
                                 const std::string& location_name = "") const;
  std::vector<DeviceInfo> GetDevices(const std::string& location_id = "",
                                     const std::string& location_name = "",
                                     const std::string& room_id = "",
                                     const std::string& room_name = "",
                                     std::optional<bool> health = std::nullopt,
                                     const std::string& category = "",
                                     const std::string& keyword = "") const;
  std::vector<DeviceInfo> GetSelfDevices() const;
  std::vector<SceneInfo> GetScenes(const std::string& location_id = "",
                                   const std::string& location_name = "") const;

  std::vector<CapabilityStatus> GetCapabilityStatuses(
      const std::string& device_id,
      const std::vector<std::string>& capabilities = {},
      const std::string& component = "") const;
  std::vector<SupportedCommand> GetSupportedCommands(
      const std::string& device_id) const;

  ActionStatus ControlDevice(const std::string& device_id,
                             const std::string& component,
                             const std::string& capability,
                             const std::string& command_name,
                             const std::string& arguments_json);
  ActionStatus RunScene(const std::string& scene_id,
                        const std::string& scene_name = "");

  // UI navigation screen state
  std::string CurrentScreen() const;
  std::string ActiveRoomFilter() const;
  std::string ActiveCameraId() const;
  std::string LastSceneRun() const;

  ActionStatus ShowScreen(const std::string& screen);
  ActionStatus ShowCamera(const std::string& device_id);
  void SetActiveRoomFilter(const std::string& room_id);

  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;

 private:
  bool HasDevice(const std::string& device_id) const;
  bool UpsertCapability(action_common::StateStore& s,
                        const std::string& device_id,
                        const std::string& component,
                        const std::string& capability,
                        const std::string& attribute, const std::string& value,
                        const std::string& unit);
  void RefreshDeviceSummary(action_common::StateStore& s,
                            const std::string& device_id);

  action_common::StateStore& store_;
};

}  // namespace iot_domain
