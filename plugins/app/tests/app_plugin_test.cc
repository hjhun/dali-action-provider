#include "model/app_catalog_handler.h"

#include <gtest/gtest.h>

namespace {

TEST(PluginAppTest, SafeReadQueryStoreAndProtectedTerminate) {
  auto call = [](const std::string& name, const Json::Value& args) {
    plugin_common::PluginRequest req;
    req.action_name = name;
    req.arguments = args;
    return plugin_app::HandleAppPluginAction(req);
  };

  Json::Value empty(Json::objectValue);
  auto list = call("Tv_Tizen.Action.Plugin.App_List", empty);
  EXPECT_EQ(list.payload["status"].asString(), "success");
  EXPECT_GE(list.payload["data"]["count"].asInt(), 5);

  auto fg = call("Tv_Tizen.Action.Plugin.App_GetForeground", empty);
  EXPECT_EQ(fg.payload["status"].asString(), "success");
  EXPECT_FALSE(fg.payload["data"]["app_id"].asString().empty());

  auto running = call("Tv_Tizen.Action.Plugin.App_ListRunning", empty);
  EXPECT_EQ(running.payload["status"].asString(), "success");

  Json::Value get_args(Json::objectValue);
  get_args["app"] = "org.tizen.dali.settings";
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_Get", get_args)
                .payload["status"]
                .asString(),
            "success");

  // Launch & terminate normal app succeeds
  Json::Value music(Json::objectValue);
  music["app"] = "music";
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_Launch", music)
                .payload["status"]
                .asString(),
            "success");
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_Terminate", music)
                .payload["status"]
                .asString(),
            "success");

  // Safety guard: terminating system homescreen or service MUST fail
  Json::Value sys(Json::objectValue);
  sys["app"] = "org.tizen.homescreen";
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_Terminate", sys)
                .payload["status"]
                .asString(),
            "error");

  Json::Value q(Json::objectValue);
  Json::Value qarr(Json::arrayValue);
  qarr.append("netflix");
  q["query"] = qarr;
  auto found = call("Tv_Tizen.Action.Plugin.App_FindStoreApps", q);
  EXPECT_EQ(found.payload["data"]["count"].asInt(), 1);

  Json::Value inst(Json::objectValue);
  inst["store_id"] = "111399000128";
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_Install", inst)
                .payload["status"]
                .asString(),
            "success");

  Json::Value detail(Json::objectValue);
  detail["storeId"] = "111399000128";
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_LaunchStoreDetail", detail)
                .payload["error"]
                .asString(),
            "");
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_LaunchStoreSettings", empty)
                .payload["error"]
                .asString(),
            "");
  EXPECT_EQ(call("Tv_Tizen.Action.Plugin.App_LaunchMyContentsUsb", empty)
                .payload["error"]
                .asString(),
            "");
}

}  // namespace
