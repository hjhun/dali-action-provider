#pragma once

#include <sys/types.h>

#include <functional>
#include <string>

namespace service_common {

// Kernel-reported credentials of a plugin bridge caller. known is false when
// rpc-port could not report them.
struct BridgePeer {
  bool known = false;
  pid_t pid = -1;
  uid_t uid = static_cast<uid_t>(-1);
  int socket_fd = -1;
};

// Returns the SMACK label the kernel recorded for the peer when it connected
// (SO_PEERSEC), or an empty string when it is unavailable. Unlike
// /proc/<pid>/attr/current this cannot be confused by PID reuse and needs no
// SMACK access to the peer process.
std::string ReadSocketPeerLabel(const BridgePeer& peer);

// Decides who may call the plugin bridge: only the platform plugin launcher,
// i.e. a root or app_fw process labeled "System". Every app of a user session
// shares one uid, so a uid equal to our own proves nothing and is rejected.
class BridgePeerVerifier {
 public:
  using LabelReader = std::function<std::string(const BridgePeer&)>;

  explicit BridgePeerVerifier(LabelReader label_reader = ReadSocketPeerLabel);

  // Fails closed. On rejection, reason (optional) receives a trace detail.
  bool IsTrusted(const BridgePeer& peer, std::string* reason = nullptr) const;

 private:
  LabelReader label_reader_;
};

}  // namespace service_common
