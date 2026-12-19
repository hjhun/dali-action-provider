#include "model/appaccount_model.h"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

class TempDb {
 public:
  explicit TempDb(const char* name)
      : path_((std::filesystem::temp_directory_path() /
               (std::string(name) + ".db"))
                  .string()) {
    std::filesystem::remove(path_);
    std::filesystem::remove(path_ + "-wal");
    std::filesystem::remove(path_ + "-shm");
  }
  ~TempDb() {
    std::filesystem::remove(path_);
    std::filesystem::remove(path_ + "-wal");
    std::filesystem::remove(path_ + "-shm");
  }
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

TEST(AppaccountModelTest, ProfilesPlansAndSwitchPersistence) {
  TempDb db("appaccount_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    appaccount_domain::AppaccountModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());

    auto acct = model.GetAccount();
    EXPECT_TRUE(acct.signed_in);
    ASSERT_TRUE(acct.current_profile.has_value());
    EXPECT_EQ(acct.current_profile->name, "Alex");
    ASSERT_TRUE(acct.subscription.has_value());
    EXPECT_EQ(acct.subscription->plan_id, "plan-premium");

    EXPECT_EQ(model.GetProfiles().size(), 4u);
    EXPECT_EQ(model.GetSubscriptionPlans().size(), 4u);

    EXPECT_TRUE(model.SwitchProfile("Kids").success);
    EXPECT_EQ(model.GetCurrentProfile()->name, "Kids");
    EXPECT_FALSE(model.SwitchProfile("UnknownUser").success);
    EXPECT_TRUE(model.SelectPlan("plan-family").success);
    EXPECT_FALSE(model.SelectPlan("plan-missing").success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  appaccount_domain::AppaccountModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetCurrentProfile()->name, "Kids");
  EXPECT_EQ(model2.GetAccount().subscription->plan_id, "plan-family");
}

}  // namespace
