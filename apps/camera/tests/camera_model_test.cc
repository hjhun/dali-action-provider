#include "model/camera_model.h"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

class CameraModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_camera_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(CameraModelTest, SeedCrudAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    camera_domain::CameraModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());  // idempotent

    EXPECT_EQ(model.CaptureCount(), 3);
    EXPECT_EQ(model.AnalysisCount(), 1);
    const auto st = model.GetStatus();
    EXPECT_EQ(st.power, "on");
    EXPECT_TRUE(st.attached);
    ASSERT_TRUE(st.shutter.has_value());
    EXPECT_EQ(*st.shutter, "open");
    EXPECT_EQ(st.view, "fullscreen");

    EXPECT_TRUE(model.SetMode("Portrait"));
    EXPECT_TRUE(model.SetFlash("on"));
    EXPECT_TRUE(model.SetTimerSec(5));
    EXPECT_TRUE(model.SetZoom("2x"));
    EXPECT_FALSE(model.SetMode("InvalidMode"));
    EXPECT_FALSE(model.SetTimerSec(7));

    camera_domain::CameraCapture cap;
    const auto photo_res = model.TakePhoto(&cap);
    EXPECT_TRUE(photo_res.success);
    EXPECT_EQ(cap.mode, "Portrait");
    EXPECT_EQ(cap.flash, "on");
    EXPECT_EQ(cap.timer_sec, 5);
    EXPECT_EQ(cap.zoom, "2x");
    EXPECT_EQ(model.CaptureCount(), 4);

    camera_domain::SceneAnalysis analysis;
    const auto ana_res = model.AnalyzeView(&analysis);
    EXPECT_TRUE(ana_res.success);
    EXPECT_EQ(analysis.scene, "Indoor Subject Portrait");
    EXPECT_EQ(model.AnalysisCount(), 2);
  }

  // Reopen confirms SQLite WAL persistence.
  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  camera_domain::CameraModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.CaptureCount(), 4);
  EXPECT_EQ(model2.AnalysisCount(), 2);
  EXPECT_EQ(model2.Mode(), "Portrait");
}

TEST_F(CameraModelTest, BlockedStatesPreserveCapturesAndOmitShutter) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  camera_domain::CameraModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  // Closed shutter blocks capture and analysis without mutating state.
  ASSERT_TRUE(model.SetShutter("closed"));
  EXPECT_FALSE(model.TakePhoto().success);
  EXPECT_FALSE(model.AnalyzeView().success);
  EXPECT_EQ(model.CaptureCount(), 3);
  EXPECT_EQ(model.AnalysisCount(), 1);

  // Power off also blocks.
  ASSERT_TRUE(model.SetShutter("open"));
  ASSERT_TRUE(model.SetPower("off"));
  EXPECT_FALSE(model.TakePhoto().success);
  EXPECT_EQ(model.CaptureCount(), 3);

  // Detached module omits Shutter in CameraStatus.
  ASSERT_TRUE(model.SetPower("on"));
  ASSERT_TRUE(model.SetAttached(false));
  const auto st = model.GetStatus();
  EXPECT_FALSE(st.attached);
  EXPECT_FALSE(st.shutter.has_value());
  EXPECT_FALSE(model.TakePhoto().success);
  EXPECT_EQ(model.CaptureCount(), 3);
}

}  // namespace
