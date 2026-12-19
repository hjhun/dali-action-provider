#include "model/multiview_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class MultiviewModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_multiview_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(MultiviewModelTest, SplitPipSwapFocusAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    multiview_domain::MultiviewModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    auto info = model.GetModeInfo();
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->layout_type, "split2");
    EXPECT_EQ(model.GetRunningApps().size(), 2u);

    std::optional<multiview_domain::MultiViewLayout> out;
    ASSERT_TRUE(model
                    .LaunchSplit("split3",
                                 {{"slot1", "org.tizen.dali.broadcast"},
                                  {"slot2", "org.tizen.dali.browser"},
                                  {"slot3", "org.tizen.dali.gaming"}},
                                 &out)
                    .success);
    ASSERT_TRUE(out.has_value());
    EXPECT_EQ(out->screens.size(), 3u);

    ASSERT_TRUE(model.SetFocus("slot2").success);
    ASSERT_TRUE(model.OpenPip("org.tizen.dali.video", &out).success);
    EXPECT_EQ(out->layout_type, "pip");
    ASSERT_TRUE(model.SetPipPosition("top_left").success);
    ASSERT_TRUE(model.SwapPip(&out).success);
    EXPECT_EQ(out->screens[0].app_id, "org.tizen.dali.video");
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  multiview_domain::MultiviewModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  auto info2 = model2.GetModeInfo();
  ASSERT_TRUE(info2.has_value());
  EXPECT_EQ(info2->layout_type, "pip");
  EXPECT_EQ(info2->pip_corner, "top_left");
  EXPECT_EQ(info2->screens[0].app_id, "org.tizen.dali.video");
}

TEST_F(MultiviewModelTest, FullscreenGuardsAndOccupiedSlotRejection) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  multiview_domain::MultiviewModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  // Cannot add into occupied slot
  EXPECT_FALSE(model.AddApp("slot1", "org.tizen.dali.gaming", nullptr).success);

  // Fullscreen blocks mutating actions until SetScreenSize equal restores
  ASSERT_TRUE(model.SetFullscreen("slot1").success);
  EXPECT_FALSE(model.RemoveApp("slot2", nullptr).success);
  EXPECT_FALSE(model.SetFocus("slot2").success);
  EXPECT_FALSE(model.OpenPip("org.tizen.dali.video", nullptr).success);
  EXPECT_FALSE(model.SetScreenSize("slot1", "large", nullptr).success);

  // Restore succeeds
  EXPECT_TRUE(model.SetScreenSize("slot1", "equal", nullptr).success);
  EXPECT_TRUE(model.GetModeInfo()->fullscreen_slot.empty());

  // Remove + Add works on empty slot
  EXPECT_TRUE(model.RemoveApp("slot2", nullptr).success);
  EXPECT_TRUE(model.AddApp("slot2", "org.tizen.dali.gaming", nullptr).success);
  EXPECT_EQ(model.GetModeInfo()->screens[1].app_id, "org.tizen.dali.gaming");

  // Close turns multiview off; second Close fails
  EXPECT_TRUE(model.Close().success);
  EXPECT_FALSE(model.GetModeInfo().has_value());
  EXPECT_FALSE(model.Close().success);
}

}  // namespace
