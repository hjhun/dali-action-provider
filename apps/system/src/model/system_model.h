#pragma once

#include <optional>
#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace system_domain {

struct VolumeOutput {
  std::string id;
  std::string name;
  std::string kind;  // master, bt, wifi, receiver, usb
  int level = 0;     // 0..100
  bool muted = false;
  bool active = true;
};

struct VolumeOpResult {
  bool success = false;
  std::string
      reason;  // empty, clamped:..., invalid:..., unavailable:..., noop:...
  std::optional<VolumeOutput> output;
};

class SystemModel {
 public:
  explicit SystemModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::optional<VolumeOutput> GetOutput(const std::string& id) const;
  std::vector<VolumeOutput> ListOutputs() const;

  VolumeOpResult SetVolume(const std::string& id, int level);
  VolumeOpResult RaiseVolume(const std::string& id, int step);
  VolumeOpResult LowerVolume(const std::string& id, int step);
  VolumeOpResult Mute(const std::string& id);
  VolumeOpResult Unmute(const std::string& id);
  VolumeOpResult SetActive(const std::string& id, bool active);

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  bool UpsertOutput(const VolumeOutput& out);

  action_common::StateStore& store_;
};

}  // namespace system_domain
