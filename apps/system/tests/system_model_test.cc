#include "model/system_model.h"

#include <gtest/gtest.h>

#include <filesystem>

#include "plugin/system_plugin_handler.h"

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

TEST(SystemModelTest, SeedCrudClampAndPersistence) {
  TempDb db("system_model_test_crud");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    system_domain::SystemModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    EXPECT_EQ(model.ListOutputs().size(), 5u);

    auto m = model.GetOutput("master");
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->level, 32);
    EXPECT_FALSE(m->muted);

    auto clamped = model.SetVolume("master", 145);
    EXPECT_TRUE(clamped.success);
    EXPECT_EQ(clamped.output->level, 100);
    EXPECT_NE(clamped.reason.find("clamped:"), std::string::npos);

    auto bad_step = model.RaiseVolume("master", 0);
    EXPECT_FALSE(bad_step.success);
    EXPECT_NE(bad_step.reason.find("invalid:"), std::string::npos);

    EXPECT_TRUE(model.LowerVolume("master", 20).success);
    EXPECT_TRUE(model.Mute("master").success);
    EXPECT_EQ(model.GetOutput("master")->level, 80);
    EXPECT_TRUE(model.GetOutput("master")->muted);

    EXPECT_TRUE(model.SetActive("usb", false).success);
    auto inactive = model.SetVolume("usb", 50);
    EXPECT_FALSE(inactive.success);
    EXPECT_NE(inactive.reason.find("unavailable:"), std::string::npos);
  }

  // Reopen and confirm SQLite WAL persistence.
  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  system_domain::SystemModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetOutput("master")->level, 80);
  EXPECT_TRUE(model2.GetOutput("master")->muted);
  EXPECT_FALSE(model2.GetOutput("usb")->active);
}

TEST(SystemPluginTest, AllTwelveBtAndWifiActionsAndSchemas) {
  TempDb db("system_plugin_test");
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db.path()));
  system_domain::SystemModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  auto call = [&](const std::string& name, const Json::Value& args) {
    plugin_common::PluginRequest req;
    req.action_name = name;
    req.arguments = args;
    return system_domain::HandleSystemPluginAction(model, req);
  };

  Json::Value empty(Json::objectValue);
  // BT volume 6 actions
  auto r = call("Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume", empty);
  EXPECT_TRUE(r.success);
  EXPECT_TRUE(r.wrap_return);
  EXPECT_EQ(r.payload["Level"].asInt(), 45);

  Json::Value set_args(Json::objectValue);
  set_args["level"] = 60;
  r = call("Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume", set_args);
  EXPECT_TRUE(r.success);
  EXPECT_EQ(r.payload["Level"].asInt(), 60);

  Json::Value step_args(Json::objectValue);
  step_args["step"] = 10;
  EXPECT_EQ(
      call("Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume", step_args)
          .payload["Level"]
          .asInt(),
      70);
  EXPECT_EQ(
      call("Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume", step_args)
          .payload["Level"]
          .asInt(),
      60);

  auto bt_mute =
      call("Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume", empty);
  EXPECT_TRUE(bt_mute.success);
  EXPECT_FALSE(bt_mute.wrap_return);  // flat Success/Reason schema
  EXPECT_TRUE(model.GetOutput("bt")->muted);

  auto bt_unmute =
      call("Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume", empty);
  EXPECT_TRUE(bt_unmute.success);
  EXPECT_FALSE(bt_unmute.wrap_return);
  EXPECT_FALSE(model.GetOutput("bt")->muted);

  // Wi-Fi volume 6 actions
  r = call("Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume", empty);
  EXPECT_TRUE(r.success);
  EXPECT_TRUE(r.wrap_return);
  EXPECT_EQ(r.payload["Level"].asInt(), 38);

  set_args["level"] = 55;
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume", set_args)
                .payload["Level"]
                .asInt(),
            55);
  EXPECT_EQ(
      call("Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume", step_args)
          .payload["Level"]
          .asInt(),
      65);
  EXPECT_EQ(
      call("Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume", step_args)
          .payload["Level"]
          .asInt(),
      55);

  auto wf_mute =
      call("Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume", empty);
  EXPECT_TRUE(wf_mute.success);
  EXPECT_TRUE(wf_mute.wrap_return);
  EXPECT_TRUE(model.GetOutput("wifi")->muted);

  auto wf_unmute =
      call("Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume", empty);
  EXPECT_TRUE(wf_unmute.success);
  EXPECT_TRUE(wf_unmute.wrap_return);
  EXPECT_FALSE(model.GetOutput("wifi")->muted);

  // Negative: invalid missing level
  EXPECT_FALSE(
      call("Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume", empty).success);
}

}  // namespace
