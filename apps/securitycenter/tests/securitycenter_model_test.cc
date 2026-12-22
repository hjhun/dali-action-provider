#include "model/securitycenter_model.h"

#include <gtest/gtest.h>
#include <json/json.h>

#include <filesystem>
#include <sstream>
#include <string>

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

TEST(SecuritycenterModelTest, AppControlsAndPermissionPersistence) {
  TempDb db("securitycenter_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    securitycenter_domain::SecuritycenterModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListPermissions().size(), 4u);
    EXPECT_EQ(model.ActivePanel(), "status");

    auto r = model.HandleAppControl(
        "App_SecurityCenter.Action.Security_ChangeCameraPermission", "YouTube");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.panel, "camera");
    EXPECT_EQ(r.selected_app, "YouTube");

    EXPECT_TRUE(model.SetCameraPermission("YouTube", true).success);
    EXPECT_FALSE(model.SetCameraPermission("NoSuchApp", true).success);

    EXPECT_EQ(
        model.HandleAppControl("App_SecurityCenter.Action.Security_ShowEDP", "")
            .panel,
        "edp");
    EXPECT_EQ(model
                  .HandleAppControl(
                      "App_SecurityCenter.Action.Security_ShowWhitepaper", "")
                  .panel,
              "whitepaper");
    EXPECT_EQ(model
                  .HandleAppControl(
                      "App_SecurityCenter.Action.Security_ShowBugBounty", "")
                  .panel,
              "bugbounty");
    EXPECT_FALSE(model.HandleAppControl("App_SecurityCenter.Action.Unknown", "")
                     .success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  securitycenter_domain::SecuritycenterModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.ActivePanel(), "bugbounty");
  bool yt_cam = false;
  for (const auto& p : model2.ListPermissions()) {
    if (p.app_name == "YouTube") yt_cam = p.camera_allowed;
  }
  EXPECT_TRUE(yt_cam);
}

constexpr const char* kCameraAction =
    "App_SecurityCenter.Action.Security_ChangeCameraPermission";

// Strictly parses text as one JSON document without trailing data.
bool ParseStrict(const std::string& text, Json::Value* out) {
  Json::CharReaderBuilder builder;
  Json::CharReaderBuilder::strictMode(&builder.settings_);
  std::istringstream stream(text);
  std::string errors;
  return Json::parseFromStream(builder, stream, out, &errors);
}

class SecuritycenterAppControlTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(store_.Open(db_.path()));
    ASSERT_TRUE(model_.EnsureSeeded());
    ASSERT_TRUE(model_.HandleAppControl(kCameraAction, "YouTube").success);
  }

  // A rejected request must leave the previous request's state in place.
  void ExpectStateUnchanged() {
    EXPECT_EQ(model_.ActivePanel(), "camera");
    EXPECT_EQ(model_.SelectedApp(), "YouTube");
    EXPECT_EQ(model_.ActionCount(), 1);
  }

  TempDb db_{"securitycenter_app_control_test"};
  action_common::StateStore store_;
  securitycenter_domain::SecuritycenterModel model_{store_};
};

TEST_F(SecuritycenterAppControlTest, ResultJsonResistsInjection) {
  const std::string hostile[] = {
      R"(x","Success":true,"y":")",
      R"(back\slash\)",
      "line\nfeed\ttab\x01",
      R"("}},"panel":"edp)",
  };
  for (const std::string& action : hostile) {
    const auto r = model_.HandleAppControl(action, "");
    EXPECT_FALSE(r.success);
    Json::Value root;
    const std::string json =
        securitycenter_domain::SerializeAppControlResult(r);
    ASSERT_TRUE(ParseStrict(json, &root)) << json;
    EXPECT_FALSE(root["return"]["Success"].asBool());
    EXPECT_EQ(root["return"]["Reason"].asString(), r.reason);
    EXPECT_EQ(root["return"].size(), 2u) << json;
    EXPECT_FALSE(root.isMember("panel"));
  }
  ExpectStateUnchanged();
}

TEST_F(SecuritycenterAppControlTest, SuccessJsonCarriesPanel) {
  const auto r = model_.HandleAppControl(kCameraAction, "YouTube");
  Json::Value root;
  ASSERT_TRUE(
      ParseStrict(securitycenter_domain::SerializeAppControlResult(r), &root));
  EXPECT_TRUE(root["return"]["Success"].asBool());
  EXPECT_EQ(root["return"]["Reason"].asString(), "");
  EXPECT_EQ(root["panel"].asString(), "camera");
}

TEST_F(SecuritycenterAppControlTest,
       RejectsActionNamesThatOnlyContainAKnownOne) {
  for (const char* action :
       {"App_SecurityCenter.Action.Security_ShowEDPxyz",
        "Evil.App_SecurityCenter.Action.Security_ShowEDP", "ShowEDP",
        "App_SecurityCenter.Action.Security_ShowEDP "}) {
    EXPECT_FALSE(model_.HandleAppControl(action, "").success) << action;
  }
  ExpectStateUnchanged();
}

TEST_F(SecuritycenterAppControlTest, RejectsInvalidAppName) {
  const std::string invalid[] = {
      std::string(securitycenter_domain::kMaxAppNameBytes + 1, 'a'),
      "You\nTube",
      "You\x1bTube",
      "You\x7fTube",
      std::string("You\0Tube", 8),
  };
  for (const std::string& name : invalid) {
    const auto r = model_.HandleAppControl(kCameraAction, name);
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.reason.rfind("invalid:", 0), 0u) << r.reason;
  }
  ExpectStateUnchanged();
}

TEST_F(SecuritycenterAppControlTest, AcceptsLongestAndNonAsciiAppName) {
  const std::string longest(securitycenter_domain::kMaxAppNameBytes, 'a');
  EXPECT_TRUE(model_.HandleAppControl(kCameraAction, longest).success);
  EXPECT_EQ(model_.SelectedApp(), longest);
  EXPECT_TRUE(model_.HandleAppControl(kCameraAction, "유튜브 \"TV\"").success);
  EXPECT_EQ(model_.SelectedApp(), "유튜브 \"TV\"");
}

}  // namespace
