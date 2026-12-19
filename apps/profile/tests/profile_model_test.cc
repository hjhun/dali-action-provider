#include "model/profile_model.h"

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

TEST(ProfileModelTest, SwitchProfileAndGoToScreenPersistence) {
  TempDb db("profile_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    profile_domain::ProfileModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.GetProfiles().size(), 4u);
    EXPECT_EQ(model.GetCurrentProfile()->name, "Minho");
    EXPECT_EQ(model.ActiveScreen(), "list");

    EXPECT_TRUE(model.SwitchProfile("family").success);
    EXPECT_EQ(model.GetCurrentProfile()->name, "Family");
    EXPECT_FALSE(model.SwitchProfile("NonExistent").success);

    EXPECT_TRUE(model.GoToScreen("manage").success);
    EXPECT_EQ(model.ActiveScreen(), "manage");
    EXPECT_TRUE(model.GoToScreen("info").success);
    EXPECT_EQ(model.ActiveScreen(), "info");
    EXPECT_FALSE(model.GoToScreen("bogus_screen").success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  profile_domain::ProfileModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetCurrentProfile()->name, "Family");
  EXPECT_EQ(model2.ActiveScreen(), "info");
}

}  // namespace
