#include <gtest/gtest.h>

#include <filesystem>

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

}  // namespace
}  // namespace service_common
