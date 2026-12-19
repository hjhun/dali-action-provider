#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplIoT.h"
#include "model/iot_model.h"
#include "provider/iot_fg_provider.h"

namespace iot_domain {

class IotBgActionService final
    : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase {
 public:
  IotBgActionService(std::string sender, std::string instance, IotModel& model,
                     std::function<void(const std::string&)> on_change = {})
      : rpc_port::impliot::stub::TizenActionIoT::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::impliot::TizenEntityStatus ControlDevice(
      rpc_port::impliot::TizenEntityDevice device,
      rpc_port::impliot::TizenEntityDeviceCommand cmd) override {
    const auto res = model_.ControlDevice(
        device.GetId().value_or(""), cmd.GetComponent(), cmd.GetCapability(),
        cmd.GetCommandName(), cmd.GetArguments().value_or(""));
    if (res.success && on_change_) {
      on_change_("ControlDevice:" + cmd.GetCommandName());
    }
    return {res.success, res.reason};
  }

  rpc_port::impliot::TizenEntityStatus GetDeviceCapabilityStatuses(
      rpc_port::impliot::TizenEntityDevice device,
      std::optional<std::vector<std::string>> capabilities,
      std::optional<std::string> component,
      std::vector<rpc_port::impliot::TizenEntityDeviceCapabilityStatus>& result)
      override {
    result.clear();
    const auto rows = model_.GetCapabilityStatuses(
        device.GetId().value_or(""),
        capabilities.value_or(std::vector<std::string>{}),
        component.value_or(""));
    for (const auto& c : rows) {
      rpc_port::impliot::TizenEntityDeviceCapabilityStatus ec;
      ec.SetComponent(c.component);
      ec.SetCapability(c.capability);
      ec.SetAttribute(c.attribute);
      ec.SetValue(c.value);
      if (!c.unit.empty()) ec.SetUnit(c.unit);
      if (!c.timestamp.empty()) ec.SetTimestamp(c.timestamp);
      result.push_back(std::move(ec));
    }
    model_.RecordAction("IoT_GetDeviceCapabilityStatuses",
                        device.GetId().value_or("") + " (" +
                            std::to_string(result.size()) + ")");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetDevices(
      rpc_port::impliot::TizenEntityDeviceQuery query,
      std::vector<rpc_port::impliot::TizenEntityDevice>& result) override {
    result.clear();
    std::string loc_id, loc_name, room_id, room_name;
    if (query.GetLocation().has_value()) {
      loc_id = query.GetLocation()->GetId().value_or("");
      loc_name = query.GetLocation()->GetName().value_or("");
    }
    if (query.GetRoom().has_value()) {
      room_id = query.GetRoom()->GetId().value_or("");
      room_name = query.GetRoom()->GetName().value_or("");
    }
    const auto devs = model_.GetDevices(loc_id, loc_name, room_id, room_name,
                                        query.GetHealth(),
                                        query.GetDeviceCategory().value_or(""),
                                        query.GetKeyword().value_or(""));
    for (const auto& d : devs) result.push_back(ToEntityDevice(d));
    model_.RecordAction("IoT_GetDevices",
                        std::to_string(result.size()) + " devices");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetLocations(
      std::vector<rpc_port::impliot::TizenEntityIoTLocation>& result) override {
    result.clear();
    for (const auto& l : model_.GetLocations()) {
      result.push_back(ToEntityLocation(l));
    }
    model_.RecordAction("IoT_GetLocations",
                        std::to_string(result.size()) + " locations");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetRooms(
      rpc_port::impliot::TizenEntityIoTLocation loc,
      std::vector<rpc_port::impliot::TizenEntityIoTRoom>& result) override {
    result.clear();
    for (const auto& r : model_.GetRooms(loc.GetId().value_or(""),
                                         loc.GetName().value_or(""))) {
      result.push_back(ToEntityRoom(r));
    }
    model_.RecordAction("IoT_GetRooms",
                        std::to_string(result.size()) + " rooms");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetScenes(
      rpc_port::impliot::TizenEntityIoTLocation loc,
      std::vector<rpc_port::impliot::TizenEntityIoTScene>& result) override {
    result.clear();
    for (const auto& sc : model_.GetScenes(loc.GetId().value_or(""),
                                           loc.GetName().value_or(""))) {
      result.push_back(ToEntityScene(sc));
    }
    model_.RecordAction("IoT_GetScenes",
                        std::to_string(result.size()) + " scenes");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetSupportedCommands(
      rpc_port::impliot::TizenEntityDevice device,
      std::vector<rpc_port::impliot::TizenEntitySupportedDeviceCommand>& result)
      override {
    result.clear();
    for (const auto& sc :
         model_.GetSupportedCommands(device.GetId().value_or(""))) {
      rpc_port::impliot::TizenEntitySupportedDeviceCommand ec;
      ec.SetComponent(sc.component);
      ec.SetCapability(sc.capability);
      ec.SetCommandName(sc.command_name);
      ec.SetArgumentsSchema(sc.arguments_schema);
      result.push_back(std::move(ec));
    }
    model_.RecordAction("IoT_GetSupportedCommands",
                        device.GetId().value_or("") + " (" +
                            std::to_string(result.size()) + ")");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus RunScene(
      rpc_port::impliot::TizenEntityIoTScene scene) override {
    const auto res =
        model_.RunScene(scene.GetId().value_or(""), scene.GetName());
    if (res.success && on_change_) on_change_("RunScene:" + scene.GetName());
    return {res.success, res.reason};
  }

  rpc_port::impliot::TizenEntityStatus GetSelfLocation(
      rpc_port::impliot::TizenEntityIoTSelfLocation& result) override {
    const auto self_loc = model_.GetSelfLocation();
    if (!self_loc.has_value()) {
      return {false, "not-found: no registered self location"};
    }
    result.SetId(self_loc->id);
    result.SetName(self_loc->name);
    result.SetLatitude(self_loc->latitude);
    result.SetLongitude(self_loc->longitude);
    result.SetRadius(self_loc->radius);
    std::vector<rpc_port::impliot::TizenEntityIoTRoom> rooms;
    for (const auto& r : model_.GetRooms(self_loc->id)) {
      rooms.push_back(ToEntityRoom(r));
    }
    result.SetRooms(std::move(rooms));
    model_.RecordAction("IoT_GetSelfLocation", self_loc->name);
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus GetSelfDevices(
      std::vector<rpc_port::impliot::TizenEntityDevice>& result) override {
    result.clear();
    for (const auto& d : model_.GetSelfDevices()) {
      result.push_back(ToEntityDevice(d));
    }
    model_.RecordAction("IoT_GetSelfDevices",
                        std::to_string(result.size()) + " devices");
    return {true, ""};
  }

  rpc_port::impliot::TizenEntityStatus ShowCamera(
      rpc_port::impliot::TizenEntityDevice) override {
    return {false, "Handled by org.tizen.dali.iot"};
  }
  rpc_port::impliot::TizenEntityStatus ShowMapView() override {
    return {false, "Handled by org.tizen.dali.iot"};
  }
  rpc_port::impliot::TizenEntityStatus ShowDevices() override {
    return {false, "Handled by org.tizen.dali.iot"};
  }
  rpc_port::impliot::TizenEntityStatus ShowFavorites() override {
    return {false, "Handled by org.tizen.dali.iot"};
  }
  rpc_port::impliot::TizenEntityStatus ShowRoutines() override {
    return {false, "Handled by org.tizen.dali.iot"};
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class IotBgFactory final
    : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase::Factory {
 public:
  explicit IotBgFactory(IotModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::impliot::stub::TizenActionIoT::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<IotBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace iot_domain
