#include <dlog.h>

#include <memory>
#include <string>
#include <vector>

#include "ImplSettings.h"
#include "plugin/settings_plugin_handler.h"
#include "service_common/service_app_base.h"
#include "settings_store.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.settings";
constexpr const char* kLogTag = "DALI_SETTINGS_SVC";

using SettingsStub = rpc_port::implsettings::stub::TizenActionSettings;
using BtDeviceMsg = rpc_port::implsettings::TizenEntityBluetoothDevice;
using BtSpeakerMsg = rpc_port::implsettings::TizenEntityBluetoothSpeaker;
using StatusMsg = rpc_port::implsettings::TizenEntityStatus;

std::unique_ptr<BtDeviceMsg> ToDeviceMsg(const settings_domain::BtDevice& d) {
  auto msg = std::make_unique<BtDeviceMsg>();
  msg->SetId(d.id);
  msg->SetAddress(d.address);
  msg->SetName(d.name);
  msg->SetPaired(d.paired);
  msg->SetConnected(d.connected);
  msg->SetKind(d.kind);
  return msg;
}

BtSpeakerMsg ToSpeakerMsg(const settings_domain::BtDevice& d) {
  BtSpeakerMsg msg;
  msg.SetId(d.id);
  msg.SetAddress(d.address);
  msg.SetName(d.name);
  msg.SetPaired(d.paired);
  msg.SetConnected(d.connected);
  msg.SetKind(d.kind);
  msg.SetLastConnected(d.last_connected);
  return msg;
}

class SettingsBgActionService final : public SettingsStub::ServiceBase {
 public:
  SettingsBgActionService(std::string sender, std::string instance,
                          settings_domain::SettingsDomainStore& domain)
      : SettingsStub::ServiceBase(std::move(sender), std::move(instance)),
        domain_(domain) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  StatusMsg GetPairedBluetoothDevices(
      std::vector<std::unique_ptr<BtDeviceMsg>>& result) override {
    result.clear();
    for (const auto& d : domain_.GetPairedDevices(false)) {
      result.push_back(ToDeviceMsg(d));
    }
    dlog_print(DLOG_INFO, kLogTag,
               "BG GetPairedBluetoothDevices -> %zu item(s)", result.size());
    return {true, ""};
  }

  StatusMsg ScanBluetoothDevices(
      std::unique_ptr<SettingsStub::ScanBluetoothDevicesEvent> event) override {
    const auto devices = domain_.ScanDevices();
    if (event) {
      rpc_port::implsettings::TizenEntityBluetoothScanEvent ev;
      ev.SetStatus({true, ""});
      std::vector<std::unique_ptr<BtDeviceMsg>> msgs;
      for (const auto& d : devices) {
        msgs.push_back(ToDeviceMsg(d));
      }
      ev.SetDevices(std::move(msgs));
      event->Invoke(std::move(ev));
    }
    return {true, ""};
  }

  StatusMsg ConnectBluetoothDevice(
      std::unique_ptr<BtDeviceMsg> device, std::optional<std::string> mode,
      std::unique_ptr<SettingsStub::ConnectBluetoothDeviceEvent> event)
      override {
    if (!device) {
      return {false, "Missing Bluetooth device"};
    }
    const std::string addr = device->GetAddress();
    const auto res = domain_.ConnectDevice(addr, mode.value_or("multi"));
    dlog_print(DLOG_INFO, kLogTag, "BG ConnectBluetoothDevice(%s) -> ok=%d",
               addr.c_str(), res.success ? 1 : 0);
    if (event) {
      rpc_port::implsettings::TizenEntityBluetoothConnectEvent ev;
      ev.SetStatus({res.success, res.reason});
      if (const auto updated = domain_.FindDevice(addr)) {
        ev.SetDevice(ToDeviceMsg(*updated));
      }
      std::vector<BtSpeakerMsg> speakers;
      for (const auto& sp : domain_.GetConnectedSpeakers()) {
        speakers.push_back(ToSpeakerMsg(sp));
      }
      ev.SetSpeakers(std::move(speakers));
      event->Invoke(std::move(ev));
    }
    return {res.success, res.reason};
  }

  StatusMsg ConnectLastBluetoothSpeakers(
      std::unique_ptr<SettingsStub::ConnectLastBluetoothSpeakersEvent> event)
      override {
    const auto res = domain_.ConnectLastSpeakers();
    if (event) {
      rpc_port::implsettings::TizenEntityBluetoothConnectEvent ev;
      ev.SetStatus({res.success, res.reason});
      std::vector<BtSpeakerMsg> speakers;
      for (const auto& sp : domain_.GetConnectedSpeakers()) {
        speakers.push_back(ToSpeakerMsg(sp));
      }
      ev.SetSpeakers(std::move(speakers));
      event->Invoke(std::move(ev));
    }
    return {res.success, res.reason};
  }

  StatusMsg DisconnectBluetoothDevice(
      std::optional<std::unique_ptr<BtDeviceMsg>> device,
      std::unique_ptr<SettingsStub::DisconnectBluetoothDeviceEvent> event)
      override {
    std::string addr;
    if (device.has_value() && device->get() != nullptr) {
      addr = (*device)->GetAddress();
    }
    const auto res = domain_.DisconnectDevice(addr);
    if (event) {
      rpc_port::implsettings::TizenEntityBluetoothDisconnectEvent ev;
      ev.SetStatus({res.success, res.reason});
      rpc_port::implsettings::TizenEntitySoundOutput so;
      so.SetName(domain_.ActiveSoundOutput());
      ev.SetSoundOutput(std::move(so));
      event->Invoke(std::move(ev));
    }
    return {res.success, res.reason};
  }

  StatusMsg UnpairBluetoothDevice(
      std::unique_ptr<BtDeviceMsg> device,
      std::unique_ptr<SettingsStub::UnpairBluetoothDeviceEvent> event)
      override {
    if (!device) {
      return {false, "Missing Bluetooth device"};
    }
    const auto res = domain_.UnpairDevice(device->GetAddress());
    if (event) {
      rpc_port::implsettings::TizenEntityBluetoothDisconnectEvent ev;
      ev.SetStatus({res.success, res.reason});
      event->Invoke(std::move(ev));
    }
    return {res.success, res.reason};
  }

  StatusMsg OpenBluetoothSpeakerList() override {
    return {false, "Foreground action handled by org.tizen.dali.settings"};
  }

  StatusMsg OpenBluetoothDeviceList() override {
    return {false, "Foreground action handled by org.tizen.dali.settings"};
  }

 private:
  settings_domain::SettingsDomainStore& domain_;
};

class SettingsBgFactory final : public SettingsStub::ServiceBase::Factory {
 public:
  explicit SettingsBgFactory(settings_domain::SettingsDomainStore& domain)
      : domain_(domain) {}

  std::unique_ptr<SettingsStub::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<SettingsBgActionService>(
        std::move(sender), std::move(instance), domain_);
  }

 private:
  settings_domain::SettingsDomainStore& domain_;
};

class SettingsServiceApp final : public service_common::ServiceAppBase {
 public:
  SettingsServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    domain_ = std::make_unique<settings_domain::SettingsDomainStore>(Store());
    if (!domain_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed SettingsDomainStore");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model =
              set->Keep(std::make_unique<settings_domain::SettingsDomainStore>(
                  worker_store));
          set->Keep(std::make_unique<SettingsStub>())
              .Listen(std::make_shared<SettingsBgFactory>(model));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model = std::make_shared<settings_domain::SettingsDomainStore>(
              worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return settings_domain::HandleSettingsPluginAction(*model, req);
              });
        })) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }
    dlog_print(DLOG_INFO, kLogTag, "org.tizen.dali.settings.service ready");
    return true;
  }

  void OnServiceTerminate() override {
    domain_.reset();
  }

 private:
  std::unique_ptr<settings_domain::SettingsDomainStore> domain_;
};

}  // namespace

int main(int argc, char** argv) {
  SettingsServiceApp svc;
  return svc.Run(argc, argv);
}
