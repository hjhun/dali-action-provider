#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplIoT.h"
#include "model/iot_model.h"

namespace iot_domain {

inline rpc_port::impliot::TizenEntityIoTLocation ToEntityLocation(
    const LocationInfo& l) {
  rpc_port::impliot::TizenEntityIoTLocation out;
  out.SetId(l.id);
  out.SetName(l.name);
  out.SetLatitude(l.latitude);
  out.SetLongitude(l.longitude);
  out.SetRadius(l.radius);
  return out;
}

inline rpc_port::impliot::TizenEntityIoTRoom ToEntityRoom(const RoomInfo& r) {
  rpc_port::impliot::TizenEntityIoTRoom out;
  out.SetId(r.id);
  out.SetName(r.name);
  rpc_port::impliot::TizenEntityIoTLocation loc;
  loc.SetId(r.location_id);
  loc.SetName(r.location_name);
  out.SetLocation(loc);
  return out;
}

inline rpc_port::impliot::TizenEntityDevice ToEntityDevice(
    const DeviceInfo& d) {
  rpc_port::impliot::TizenEntityDevice out;
  out.SetId(d.id);
  out.SetName(d.name);
  rpc_port::impliot::TizenEntityIoTLocation loc;
  loc.SetId(d.location_id);
  loc.SetName(d.location_name);
  out.SetLocation(loc);
  rpc_port::impliot::TizenEntityIoTRoom room;
  room.SetId(d.room_id);
  room.SetName(d.room_name);
  out.SetRoom(room);
  out.SetHealth(d.health);
  out.SetDeviceCategory(d.category);
  return out;
}

inline rpc_port::impliot::TizenEntityIoTScene ToEntityScene(
    const SceneInfo& sc) {
  rpc_port::impliot::TizenEntityIoTScene out;
  out.SetId(sc.id);
  out.SetName(sc.name);
  rpc_port::impliot::TizenEntityIoTLocation loc;
  loc.SetId(sc.location_id);
  loc.SetName(sc.location_name);
  out.SetLocation(loc);
  return out;
}

class IotFgActionService final
    : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase {
 public:
  IotFgActionService(std::string sender, std::string instance, IotModel& model,
                     std::function<void(const std::string&)> on_change = {})
      : rpc_port::impliot::stub::TizenActionIoT::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::impliot::TizenEntityStatus ControlDevice(
      rpc_port::impliot::TizenEntityDevice,
      rpc_port::impliot::TizenEntityDeviceCommand) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetDeviceCapabilityStatuses(
      rpc_port::impliot::TizenEntityDevice,
      std::optional<std::vector<std::string>>, std::optional<std::string>,
      std::vector<rpc_port::impliot::TizenEntityDeviceCapabilityStatus>&)
      override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetDevices(
      rpc_port::impliot::TizenEntityDeviceQuery,
      std::vector<rpc_port::impliot::TizenEntityDevice>&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetLocations(
      std::vector<rpc_port::impliot::TizenEntityIoTLocation>&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetRooms(
      rpc_port::impliot::TizenEntityIoTLocation,
      std::vector<rpc_port::impliot::TizenEntityIoTRoom>&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetScenes(
      rpc_port::impliot::TizenEntityIoTLocation,
      std::vector<rpc_port::impliot::TizenEntityIoTScene>&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSupportedCommands(
      rpc_port::impliot::TizenEntityDevice,
      std::vector<rpc_port::impliot::TizenEntitySupportedDeviceCommand>&)
      override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus RunScene(
      rpc_port::impliot::TizenEntityIoTScene) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSelfLocation(
      rpc_port::impliot::TizenEntityIoTSelfLocation&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSelfDevices(
      std::vector<rpc_port::impliot::TizenEntityDevice>&) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }

  rpc_port::impliot::TizenEntityStatus ShowCamera(
      rpc_port::impliot::TizenEntityDevice device) override {
    const auto res = model_.ShowCamera(device.GetId().value_or(""));
    if (res.success && on_change_) on_change_("ShowCamera:" + device.GetName());
    return {res.success, res.reason};
  }
  // Deprecated in action.seq; implemented cleanly for interface completeness.
  rpc_port::impliot::TizenEntityStatus ShowMapView() override {
    const auto res = model_.ShowScreen("mapview");
    if (res.success && on_change_) on_change_("ShowMapView");
    return {res.success, res.reason};
  }
  rpc_port::impliot::TizenEntityStatus ShowDevices() override {
    const auto res = model_.ShowScreen("devices");
    if (res.success && on_change_) on_change_("ShowDevices");
    return {res.success, res.reason};
  }
  rpc_port::impliot::TizenEntityStatus ShowFavorites() override {
    const auto res = model_.ShowScreen("favorites");
    if (res.success && on_change_) on_change_("ShowFavorites");
    return {res.success, res.reason};
  }
  rpc_port::impliot::TizenEntityStatus ShowRoutines() override {
    const auto res = model_.ShowScreen("routines");
    if (res.success && on_change_) on_change_("ShowRoutines");
    return {res.success, res.reason};
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class IotFgFactory final
    : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase::Factory {
 public:
  explicit IotFgFactory(IotModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::impliot::stub::TizenActionIoT::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<IotFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace iot_domain
