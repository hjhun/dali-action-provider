#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include "action_common/trace_log.h"
#include "service_common/service_app_base.h"

namespace service_common {
namespace {

class DummyService : public ServiceAppBase {
 public:
  explicit DummyService(bool should_succeed, bool with_bridge = false)
      : ServiceAppBase("org.tizen.test"),
        succeed_(should_succeed),
        with_bridge_(with_bridge) {}

  bool created = false;
  bool terminated = false;
  std::thread::id stub_thread;
  std::thread::id bridge_factory_thread;
  std::string bridge_seen_state;

 protected:
  bool OnServiceCreate() override {
    created = true;
    InstallTidlBindings([this](action_common::StateStore& store) {
      stub_thread = std::this_thread::get_id();
      store.SetValue("svc.worker", "ready");
      return std::make_shared<int>(1);
    });
    if (with_bridge_) {
      EnablePluginBridge([this](action_common::StateStore& store) {
        bridge_factory_thread = std::this_thread::get_id();
        bridge_seen_state = store.GetValue("svc.worker").value_or("");
        return plugin_common::PluginDispatchFn(
            [](const plugin_common::PluginRequest&) {
              return plugin_common::PluginResponse::Ok();
            });
      });
    }
    if (succeed_) {
      Store().SetValue("svc.ready", "true");
    }
    return succeed_;
  }
  void OnServiceTerminate() override { terminated = true; }

 private:
  bool succeed_;
  bool with_bridge_;
};

TEST(ServiceAppBaseTest, LifecycleSuccessAndPersistence) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_svc_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  std::vector<std::string> events;
  action_common::SetTraceSink(
      [&](action_common::TraceLevel, const std::string&,
          const std::string& line) { events.push_back(line); });
  DummyService svc(true);
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kIdle);
  ASSERT_TRUE(svc.HandleCreate(db));
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kCreated);
  EXPECT_TRUE(svc.created);
  EXPECT_EQ(svc.Store().GetValue("svc.ready"), "true");
  bool saw_svc_created = false;
  for (const auto& line : events) {
    if (line.find("evt=svc_created") != std::string::npos &&
        line.find("status=ok") != std::string::npos) {
      saw_svc_created = true;
    }
  }
  EXPECT_TRUE(saw_svc_created);
  action_common::ResetTraceSink();

  // TIDL bindings ran on the IPC worker thread with its own connection.
  EXPECT_NE(svc.stub_thread, std::thread::id());
  EXPECT_NE(svc.stub_thread, std::this_thread::get_id());
  EXPECT_EQ(svc.Store().GetValue("svc.worker"), "ready");
  EXPECT_TRUE(svc.IsIpcWorkerRunning());

  // Duplicate HandleCreate is idempotent.
  EXPECT_TRUE(svc.HandleCreate(db));
  svc.HandleTerminate();
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kTerminated);
  EXPECT_TRUE(svc.terminated);
  EXPECT_FALSE(svc.Store().IsOpen());
  EXPECT_FALSE(svc.IsIpcWorkerRunning());

  std::filesystem::remove_all(dir);
}

TEST(ServiceAppBaseTest, CreateFailureStopsWorkerAndPluginBridge) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_svc_bridge_fail";
  std::filesystem::remove_all(dir);
  DummyService svc(false, true);
  EXPECT_FALSE(svc.HandleCreate((dir / "state.db").string()));
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kFailed);
  EXPECT_NE(svc.bridge_factory_thread, std::thread::id());
  EXPECT_NE(svc.bridge_factory_thread, std::this_thread::get_id());
  EXPECT_FALSE(svc.IsPluginBridgeEnabled());
  EXPECT_FALSE(svc.IsIpcWorkerRunning());
  EXPECT_FALSE(svc.Store().IsOpen());
  std::filesystem::remove_all(dir);
}

TEST(ServiceAppBaseTest, PluginBridgeRunsOnItsOwnWorker) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_svc_bridge_worker";
  std::filesystem::remove_all(dir);
  DummyService svc(true, true);
  ASSERT_TRUE(svc.HandleCreate((dir / "state.db").string()));
  EXPECT_TRUE(svc.IsPluginBridgeEnabled());
  // A slow bridge caller must not block the TIDL stubs of the IPC worker.
  EXPECT_NE(svc.bridge_factory_thread, std::thread::id());
  EXPECT_NE(svc.bridge_factory_thread, svc.stub_thread);
  // Both workers share the package state through their own connections.
  EXPECT_EQ(svc.bridge_seen_state, "ready");
  svc.HandleTerminate();
  EXPECT_FALSE(svc.IsPluginBridgeEnabled());
  EXPECT_FALSE(svc.IsIpcWorkerRunning());
  std::filesystem::remove_all(dir);
}

TEST(ServiceAppBaseTest, CreateFailureClosesStore) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_svc_fail_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  DummyService svc(false);
  EXPECT_FALSE(svc.HandleCreate(db));
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kFailed);
  EXPECT_FALSE(svc.Store().IsOpen());
  EXPECT_FALSE(svc.terminated);

  std::filesystem::remove_all(dir);
}

BridgePeer Peer(uid_t uid) {
  BridgePeer peer;
  peer.known = true;
  peer.pid = 4242;
  peer.uid = uid;
  peer.socket_fd = 7;
  return peer;
}

BridgePeerVerifier VerifierWithLabel(std::string label) {
  return BridgePeerVerifier(
      [label](const BridgePeer&) -> std::string { return label; });
}

constexpr uid_t kAppFwUid = 301;

TEST(BridgePeerVerifierTest, RejectsAnotherAppOfTheSameUser) {
  const auto app = VerifierWithLabel("User::Pkg::org.example.other");
  std::string reason;
  EXPECT_FALSE(app.IsTrusted(Peer(getuid()), &reason));
  EXPECT_FALSE(reason.empty());
  EXPECT_FALSE(app.IsTrusted(Peer(5001)));
}

TEST(BridgePeerVerifierTest, RejectsRegularUserEvenWithSystemLabel) {
  const auto system = VerifierWithLabel("System");
  EXPECT_FALSE(system.IsTrusted(Peer(5001)));
  EXPECT_FALSE(system.IsTrusted(Peer(getuid() == 0 ? 5001 : getuid())));
}

TEST(BridgePeerVerifierTest, AcceptsSystemLabeledLauncher) {
  const auto system = VerifierWithLabel("System");
  EXPECT_TRUE(system.IsTrusted(Peer(kAppFwUid)));
  EXPECT_TRUE(system.IsTrusted(Peer(0)));
}

TEST(BridgePeerVerifierTest, RejectsLauncherUidWithoutExactSystemLabel) {
  for (const char* label :
       {"", "User", "System::Privileged", "SystemX", "User::Shell"}) {
    EXPECT_FALSE(VerifierWithLabel(label).IsTrusted(Peer(kAppFwUid)))
        << "label=" << label;
  }
  EXPECT_FALSE(BridgePeerVerifier(nullptr).IsTrusted(Peer(kAppFwUid)));
}

TEST(BridgePeerVerifierTest, RejectsUnknownCredentials) {
  // rpc_port_get_peer_info() failure must not bypass the policy.
  BridgePeer unknown = Peer(kAppFwUid);
  unknown.known = false;
  EXPECT_FALSE(VerifierWithLabel("System").IsTrusted(unknown));
}

TEST(BridgePeerVerifierTest, MissingSocketHasNoLabel) {
  EXPECT_EQ(ReadSocketPeerLabel(BridgePeer{}), "");
}

TEST(PluginBridgeServerTest, AuthorizesThroughItsVerifier) {
  const PluginBridgeServer trusted({}, kDefaultPluginBridgePort,
                                   VerifierWithLabel("System"));
  EXPECT_TRUE(trusted.AuthorizePeer(Peer(kAppFwUid)));
  const PluginBridgeServer untrusted({}, kDefaultPluginBridgePort,
                                     VerifierWithLabel("User::Pkg::other"));
  EXPECT_FALSE(untrusted.AuthorizePeer(Peer(getuid())));
  EXPECT_FALSE(untrusted.AuthorizePeer(Peer(kAppFwUid)));
}

TEST(PluginBridgeServerTest, RejectsOversizedPayloadBeforeDispatch) {
  int calls = 0;
  const PluginBridgeServer server(
      [&calls](const plugin_common::PluginRequest&) {
        ++calls;
        return plugin_common::PluginResponse::Ok();
      });
  const std::string action = "echo";
  const std::string prefix = R"({"v":")";
  const std::string suffix = R"("})";
  const auto args_of_size = [&](std::size_t size) {
    return prefix + std::string(size - prefix.size() - suffix.size(), 'a') +
           suffix;
  };

  // Exactly at the limit is accepted; the limit covers all three fields.
  const std::size_t room = kMaxBridgePayloadBytes - action.size();
  EXPECT_TRUE(server.HandlePayload(action, args_of_size(room), "").success);
  EXPECT_EQ(calls, 1);

  const auto over = server.HandlePayload(action, args_of_size(room + 1), "");
  EXPECT_FALSE(over.success);
  EXPECT_NE(over.reason.find("too large"), std::string::npos);
  EXPECT_FALSE(server.HandlePayload(action, args_of_size(room), "{}").success);
  EXPECT_FALSE(
      server.HandlePayload(std::string(kMaxBridgePayloadBytes + 1, 'n'), "", "")
          .success);
  EXPECT_EQ(calls, 1);
}

TEST(PluginBridgeServerTest, ChecksTheParcelBeforeReadingItsStrings) {
  // Three strings of 256 KiB in total, each with a 32-bit length and a NUL.
  constexpr std::size_t kLargest = 256 * 1024 + 3 * (4 + 1);
  EXPECT_TRUE(PluginBridgeServer::AcceptsParcelSize(0));
  EXPECT_TRUE(PluginBridgeServer::AcceptsParcelSize(kLargest));
  EXPECT_FALSE(PluginBridgeServer::AcceptsParcelSize(kLargest + 1));
}

TEST(PluginBridgeServerTest, RejectsMalformedAndDeeplyNestedJson) {
  int calls = 0;
  const PluginBridgeServer server(
      [&calls](const plugin_common::PluginRequest&) {
        ++calls;
        return plugin_common::PluginResponse::Ok();
      });
  EXPECT_FALSE(server.HandlePayload("", "{}", "").success);
  EXPECT_FALSE(server.HandlePayload("echo", "{", "").success);
  // jsoncpp throws past its nesting limit; that must not escape to rpc-port.
  EXPECT_NO_THROW({
    EXPECT_FALSE(
        server.HandlePayload("echo", std::string(5000, '['), "").success);
  });
  EXPECT_EQ(calls, 0);
}

TEST(PluginBridgeServerTest, DispatchSuccessAndException) {
  PluginBridgeServer server([](const plugin_common::PluginRequest& req) {
    if (req.action_name == "throw") {
      throw std::runtime_error("bridge boom");
    }
    Json::Value out(Json::objectValue);
    out["echo"] = req.arguments.get("v", "").asString();
    return plugin_common::PluginResponse::Ok(out);
  });

  plugin_common::PluginRequest ok_req;
  ok_req.action_name = "echo";
  ok_req.arguments["v"] = "hello";
  const auto ok_resp = server.Dispatch(ok_req);
  EXPECT_TRUE(ok_resp.success);
  EXPECT_EQ(ok_resp.payload["echo"].asString(), "hello");

  plugin_common::PluginRequest err_req;
  err_req.action_name = "throw";
  const auto err_resp = server.Dispatch(err_req);
  EXPECT_FALSE(err_resp.success);
  EXPECT_EQ(err_resp.reason, "bridge boom");

  PluginBridgeServer empty_server({});
  EXPECT_FALSE(empty_server.Dispatch(ok_req).success);
}

}  // namespace
}  // namespace service_common
