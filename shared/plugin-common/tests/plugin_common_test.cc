#include <dlfcn.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>

#include "action_common/trace_log.h"
#include "plugin_common/plugin_abi.h"
#include "plugin_common/plugin_bridge_client.h"

namespace {
bool strdup_fails = false;
}  // namespace

// Fault injection for the statically linked plugin ABI helper under test.
extern "C" char* strdup(const char* text) noexcept {
  if (strdup_fails) return nullptr;
  static auto* real =
      reinterpret_cast<char* (*)(const char*)>(dlsym(RTLD_NEXT, "strdup"));
  return real(text);
}

namespace plugin_common {
namespace {

Json::Value ParseJson(const char* raw) {
  Json::CharReaderBuilder b;
  Json::Value root;
  std::string errs;
  std::istringstream iss(raw);
  EXPECT_TRUE(Json::parseFromStream(b, iss, &root, &errs));
  return root;
}

TEST(PluginAbiTest, ValidRequestAndResponseEnvelope) {
  const char* req = R"({
    "jsonrpc": "2.0",
    "id": 1,
    "params": {
      "name": "Tv_Tizen.Action.Plugin.Settings_GetValue",
      "arguments": { "menuId": "picture.brightness" }
    },
    "__K_ACTION_CALLER": { "appid": "org.tizen.test", "pid": 42, "uid": 5001 }
  })";

  char* result = nullptr;
  const int rc = ExecutePluginAction(req, &result, [](const PluginRequest& r) {
    EXPECT_EQ(r.action_name, "Tv_Tizen.Action.Plugin.Settings_GetValue");
    EXPECT_EQ(r.arguments["menuId"].asString(), "picture.brightness");
    EXPECT_EQ(r.caller["appid"].asString(), "org.tizen.test");
    Json::Value payload(Json::objectValue);
    payload["value"] = "50";
    payload["valueName"] = "50";
    return PluginResponse::Ok(payload);
  });
  EXPECT_EQ(rc, 0);
  ASSERT_NE(result, nullptr);
  const Json::Value json = ParseJson(result);
  std::free(result);

  EXPECT_TRUE(json["return"]["Success"].asBool());
  EXPECT_EQ(json["return"]["Reason"].asString(), "");
  EXPECT_EQ(json["result"]["value"].asString(), "50");
}

TEST(PluginAbiTest, NegativeInputsAndExceptionHandling) {
  char* result = nullptr;
  EXPECT_EQ(ExecutePluginAction(nullptr, &result, {}), -1);
  ASSERT_NE(result, nullptr);
  EXPECT_FALSE(ParseJson(result)["return"]["Success"].asBool());
  std::free(result);

  result = nullptr;
  EXPECT_EQ(ExecutePluginAction("{not json", &result, {}), -1);
  ASSERT_NE(result, nullptr);
  EXPECT_FALSE(ParseJson(result)["return"]["Success"].asBool());
  std::free(result);

  result = nullptr;
  EXPECT_EQ(ExecutePluginAction(R"({"params":{}})", &result, {}), -1);
  ASSERT_NE(result, nullptr);
  EXPECT_FALSE(ParseJson(result)["return"]["Success"].asBool());
  std::free(result);

  result = nullptr;
  const int rc =
      ExecutePluginAction(R"({"params":{"name":"boom","arguments":{}}})",
                          &result, [](const PluginRequest&) -> PluginResponse {
                            throw std::runtime_error("kaboom");
                          });
  EXPECT_EQ(rc, -1);
  ASSERT_NE(result, nullptr);
  const Json::Value err = ParseJson(result);
  std::free(result);
  EXPECT_FALSE(err["return"]["Success"].asBool());
  EXPECT_EQ(err["return"]["Reason"].asString(), "kaboom");
}

TEST(PluginAbiTest, ResultAllocationFailureIsReported) {
  char* result = nullptr;
  strdup_fails = true;
  const int rc = ExecutePluginAction(
      R"({"params":{"name":"ok","arguments":{}}})", &result,
      [](const PluginRequest&) { return PluginResponse::Ok(); });
  strdup_fails = false;
  EXPECT_EQ(rc, -1);
  EXPECT_EQ(result, nullptr);
}

TEST(PluginBridgeClientTest, ResponseWaitIsBoundedPerRequest) {
  int fds[2];
  ASSERT_EQ(pipe(fds), 0);
  const auto start = std::chrono::steady_clock::now();
  EXPECT_FALSE(WaitForResponse(fds[0], 50));
  const auto waited = std::chrono::steady_clock::now() - start;
  EXPECT_GE(waited, std::chrono::milliseconds(45));
  EXPECT_LT(waited, std::chrono::seconds(5));

  ASSERT_EQ(write(fds[1], "x", 1), 1);
  EXPECT_TRUE(WaitForResponse(fds[0], 50));
  char byte;
  ASSERT_EQ(read(fds[0], &byte, 1), 1);
  // A closed peer is readable: the parcel read reports the disconnection.
  close(fds[1]);
  EXPECT_TRUE(WaitForResponse(fds[0], 50));
  close(fds[0]);
  EXPECT_FALSE(WaitForResponse(-1, 50));
}

TEST(PluginBridgeClientTest, RejectsAnOversizedRequestBeforeSendingIt) {
  const auto call = [](std::size_t argument, std::size_t caller) {
    PluginRequest req;
    req.action_name = "echo";
    req.arguments = std::string(argument, 'a');
    req.caller = std::string(caller, 'c');
    return InvokeServicePluginBridge("org.tizen.test", req).reason;
  };
  constexpr std::size_t kLimit = 256 * 1024;
  constexpr std::size_t kOther = 4 + 2 + 2;  // "echo" and two pairs of quotes.
  EXPECT_NE(call(kLimit, 0).find("too large"), std::string::npos);
  EXPECT_NE(call(0, kLimit).find("too large"), std::string::npos);
  // The limit covers all three strings together.
  const std::size_t half = (kLimit - kOther) / 2;
  EXPECT_NE(call(half, half + 1).find("too large"), std::string::npos);
  EXPECT_EQ(call(half, half).find("too large"), std::string::npos);
}

TEST(PluginBridgeClientTest, RejectsEmptyServiceAppId) {
  std::vector<std::string> events;
  action_common::SetTraceSink(
      [&](action_common::TraceLevel, const std::string&,
          const std::string& line) { events.push_back(line); });
  PluginRequest req;
  req.action_name = "test";
  const PluginResponse resp = InvokeServicePluginBridge("", req);
  EXPECT_FALSE(resp.success);
  ASSERT_FALSE(events.empty());
  EXPECT_NE(events.back().find("evt=plugin_ipc_err"), std::string::npos);
  action_common::ResetTraceSink();
}

}  // namespace
}  // namespace plugin_common
