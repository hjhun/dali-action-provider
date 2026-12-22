#pragma once

#include <cstddef>
#include <string>

namespace plugin_common {

// Upper bound for one request: action name, arguments and caller JSON.
constexpr std::size_t kMaxBridgePayloadBytes = 256 * 1024;

// rpc-port writes a string as a 32-bit length, its bytes and a NUL.
constexpr std::size_t kBridgeStringOverheadBytes = 4 + 1;
constexpr std::size_t kMaxBridgeParcelBytes =
    kMaxBridgePayloadBytes + 3 * kBridgeStringOverheadBytes;

inline std::size_t BridgePayloadSize(const std::string& action_name,
                                     const std::string& arguments_json,
                                     const std::string& caller_json) {
  return action_name.size() + arguments_json.size() + caller_json.size();
}

}  // namespace plugin_common
