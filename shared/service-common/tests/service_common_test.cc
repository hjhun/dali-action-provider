#include <gtest/gtest.h>

#include <filesystem>
#include <stdexcept>

#include "service_common/service_app_base.h"

namespace service_common {
namespace {

class DummyService : public ServiceAppBase {
 public:
  explicit DummyService(bool should_succeed)
      : ServiceAppBase("org.tizen.dali.test"), succeed_(should_succeed) {}

  bool created = false;
  bool terminated = false;

 protected:
  bool OnServiceCreate() override {
    created = true;
    if (succeed_) {
      Store().SetValue("svc.ready", "true");
    }
    return succeed_;
  }
  void OnServiceTerminate() override { terminated = true; }

 private:
  bool succeed_;
};

TEST(ServiceAppBaseTest, LifecycleSuccessAndPersistence) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_svc_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  DummyService svc(true);
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kIdle);
  ASSERT_TRUE(svc.HandleCreate(db));
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kCreated);
  EXPECT_TRUE(svc.created);
  EXPECT_EQ(svc.Store().GetValue("svc.ready"), "true");

  // Duplicate HandleCreate is idempotent.
  EXPECT_TRUE(svc.HandleCreate(db));
  svc.HandleTerminate();
  EXPECT_EQ(svc.State(), ServiceLifecycleState::kTerminated);
  EXPECT_TRUE(svc.terminated);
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
