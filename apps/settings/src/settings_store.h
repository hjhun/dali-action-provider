#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace settings_domain {

struct BtDevice {
  std::string id;
  std::string address;
  std::string name;
  std::string kind;  // speaker, headphones, buds, soundbar, keyboard
  bool paired = true;
  bool connected = false;
  bool last_connected = false;
};

struct SettingItem {
  std::string menu_id;
  std::string display_name;
  std::string category;
  std::string value;
  std::string value_name;
  std::string help_text;
  std::string kind;  // option, slider, switch
  int min_val = 0;
  int max_val = 100;
  int step_val = 1;
  std::string allowed_values_json;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

constexpr const char* kSetMagnificationZoomAction =
    "Tv_Tizen.Action.AppControl.Settings_SetMagnificationZoom";

// Builds the __K_ACTION_RESULT JSON of SetMagnificationZoom.
std::string SerializeMagnificationResult(const OpResult& result,
                                         int current_zoom);

// Shared SQLite WAL domain store backing org.tizen.settings UI app,
// Service app, and bundled plugin .so libraries.
class SettingsDomainStore {
 public:
  explicit SettingsDomainStore(action_common::StateStore& store);

  bool EnsureSeeded();

  // Bluetooth devices & speakers
  std::vector<BtDevice> GetPairedDevices(bool speakers_only = false) const;
  std::vector<BtDevice> GetConnectedSpeakers() const;
  std::optional<BtDevice> FindDevice(const std::string& address) const;
  OpResult ConnectDevice(const std::string& address,
                         const std::string& mode = "multi");
  OpResult DisconnectDevice(const std::string& address = {});
  OpResult ConnectLastSpeakers();
  OpResult UnpairDevice(const std::string& address);
  std::vector<BtDevice> ScanDevices();

  // Generic Settings search/get/set
  std::vector<SettingItem> SearchItems(const std::string& query) const;
  std::optional<SettingItem> GetItem(const std::string& menu_id) const;
  OpResult SetItemValue(const std::string& menu_id, const std::string& value);

  // Magnification zoom (Plugin + AppControl)
  int GetMagnificationZoom() const;
  bool IsMagnificationEnabled() const;
  OpResult SetMagnificationZoom(int percentage);
  // Entry point for the AppControl action. Both arguments are untrusted text.
  OpResult HandleMagnificationAppControl(const std::string& action_name,
                                         const std::string& percentage);

  // Network / Wi-Fi / Q-Symphony speakers
  OpResult ConnectWifiSpeaker(int speaker_id, std::string& sound_output_out);
  OpResult DisconnectWifiSpeaker(std::string& sound_output_out);
  OpResult ConnectQSymphony();
  OpResult DisconnectQSymphony(std::string& sound_output_out);
  std::string ActiveSoundOutput() const;

  // UI page tracking (for FG TIDL & Settings_Open)
  void SetActivePage(const std::string& page_id);
  std::string ActivePage() const;

 private:
  static bool IsSpeakerKind(const std::string& kind);
  action_common::StateStore& store_;
};

}  // namespace settings_domain
