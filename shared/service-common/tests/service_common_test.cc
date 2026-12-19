#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <thread>

#include "action_common/trace_log.h"
#include "service_common/service_app_base.h"

namespace service_common {
namespace {

class DummyService : public ServiceAppBase {
 public:
  explicit DummyService(bool should_succeed, bool with_bridge = false)
      : ServiceAppBase("org.tizen.dali.test"),
        succeed_(should_succeed),
        with_bridge_(with_bridge) {}

  bool created = false;
  bool terminated = false;
  std::thread::id stub_thread;
  std::thread::id bridge_factory_thread;

 protected:
  bool OnServiceCreate() override {
    created = true;
    InstallTidlBindings([this](action_common::StateStore& store) {
      stub_thread = std::this_thread::get_id();
      store.SetValue("svc.worker", "ready");
      return std::make_shared<int>(1);
    });
    if (with_bridge_) {
      EnablePluginBridge([this](action_common::StateStore&) {
        bridge_factory_thread = std::this_thread::get_id();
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

TEST(PluginBridgeServerTest, RejectsCallersWithUnknownCredentials) {
  constexpr unsigned int kSelf = 5001;
  EXPECT_TRUE(IsTrustedBridgePeer(true, 0, kSelf));
  EXPECT_TRUE(IsTrustedBridgePeer(true, 301, kSelf));
  EXPECT_TRUE(IsTrustedBridgePeer(true, kSelf, kSelf));
  EXPECT_FALSE(IsTrustedBridgePeer(true, 5002, kSelf));
  // rpc_port_get_peer_info() failure must not bypass the uid policy.
  EXPECT_FALSE(IsTrustedBridgePeer(false, 0, kSelf));
  EXPECT_FALSE(IsTrustedBridgePeer(false, kSelf, kSelf));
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
