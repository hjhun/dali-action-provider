#include "model/home_model.h"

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

TEST(HomeModelTest, SwitchPagesAndPersistence) {
  TempDb db("home_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    home_domain::HomeModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    EXPECT_EQ(model.GetCurrentPage(), "recommend");
    EXPECT_EQ(model.WidgetsForPage("recommend").size(), 4u);

    EXPECT_TRUE(model.SwitchPage("Game").success);
    EXPECT_EQ(model.GetCurrentPage(), "game");
    EXPECT_TRUE(model.SwitchPage("live").success);
    EXPECT_EQ(model.GetCurrentPage(), "live");
    EXPECT_FALSE(model.SwitchPage("invalid_tab").success);
    EXPECT_EQ(model.GetCurrentPage(), "live");
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  home_domain::HomeModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetCurrentPage(), "live");
}

}  // namespace
