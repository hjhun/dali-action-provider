#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplIoT.h"
#include "model/iot_model.h"

namespace iot_domain {

class IotFgActionService final : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase {
 public:
  IotFgActionService(std::string sender, std::string instance,
                          IotModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::impliot::stub::TizenActionIoT::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::impliot::TizenEntityStatus ControlDevice(rpc_port::impliot::TizenEntityDevice /*Device*/, rpc_port::impliot::TizenEntityDeviceCommand /*DeviceCommand*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetDeviceCapabilityStatuses(rpc_port::impliot::TizenEntityDevice /*Device*/, std::optional<std::vector<std::string>> /*Capabilities*/, std::optional<std::string> /*Component*/, std::vector<rpc_port::impliot::TizenEntityDeviceCapabilityStatus>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetDevices(rpc_port::impliot::TizenEntityDeviceQuery /*deviceQuery*/, std::vector<rpc_port::impliot::TizenEntityDevice>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetLocations(std::vector<rpc_port::impliot::TizenEntityIoTLocation>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetRooms(rpc_port::impliot::TizenEntityIoTLocation /*ioTLocation*/, std::vector<rpc_port::impliot::TizenEntityIoTRoom>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetScenes(rpc_port::impliot::TizenEntityIoTLocation /*ioTLocation*/, std::vector<rpc_port::impliot::TizenEntityIoTScene>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSupportedCommands(rpc_port::impliot::TizenEntityDevice /*device*/, std::vector<rpc_port::impliot::TizenEntitySupportedDeviceCommand>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus RunScene(rpc_port::impliot::TizenEntityIoTScene /*ioTScene*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSelfLocation(rpc_port::impliot::TizenEntityIoTSelfLocation& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus GetSelfDevices(std::vector<rpc_port::impliot::TizenEntityDevice>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus ShowCamera(rpc_port::impliot::TizenEntityDevice /*device*/) override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus ShowMapView() override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus ShowDevices() override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus ShowFavorites() override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }
  rpc_port::impliot::TizenEntityStatus ShowRoutines() override {
    return {false, "Handled by org.tizen.dali.iot.service"};
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class IotFgFactory final : public rpc_port::impliot::stub::TizenActionIoT::ServiceBase::Factory {
 public:
  explicit IotFgFactory(IotModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::impliot::stub::TizenActionIoT::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<IotFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  IotModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace iot_domain
