#include "service_common/bridge_peer_verifier.h"

#include <sys/socket.h>

#include <cerrno>
#include <cstring>
#include <utility>

#include "action_common/trace_log.h"

namespace service_common {
namespace {

// tizen-action-plugin-launcher.service: User=app_fw, SmackProcessLabel=System.
constexpr uid_t kRootUid = 0;
constexpr uid_t kAppFwUid = 301;
constexpr const char* kLauncherLabel = "System";
constexpr std::size_t kSmackLabelMax = 255;

bool Reject(std::string* reason, std::string why) {
  if (reason != nullptr) *reason = std::move(why);
  return false;
}

}  // namespace

std::string ReadSocketPeerLabel(const BridgePeer& peer) {
  char label[kSmackLabelMax + 1] = {};
  socklen_t len = kSmackLabelMax;
  if (getsockopt(peer.socket_fd, SOL_SOCKET, SO_PEERSEC, label, &len) != 0) {
    const int error = errno;
    action_common::TraceErr("plugin_ipc_err", "bridge",
                            "so_peersec_errno=" + std::to_string(error));
    return {};
  }
  // The kernel may or may not count a terminating NUL in len.
  return std::string(label, strnlen(label, len));
}

BridgePeerVerifier::BridgePeerVerifier(LabelReader label_reader)
    : label_reader_(std::move(label_reader)) {}

bool BridgePeerVerifier::IsTrusted(const BridgePeer& peer,
                                   std::string* reason) const {
  if (!peer.known) return Reject(reason, "unknown_peer");
  const std::string who =
      "pid=" + std::to_string(peer.pid) + ",uid=" + std::to_string(peer.uid);
  if (peer.uid != kRootUid && peer.uid != kAppFwUid) {
    return Reject(reason, "unauthorized_uid," + who);
  }
  const std::string label = label_reader_ ? label_reader_(peer) : std::string();
  if (label != kLauncherLabel) {
    return Reject(reason, "unauthorized_label=" + label + "," + who);
  }
  return true;
}

}  // namespace service_common
