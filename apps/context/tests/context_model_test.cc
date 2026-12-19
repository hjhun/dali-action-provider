#include "model/context_model.h"

#include <gtest/gtest.h>

#include <filesystem>

#include "plugin/context_plugin_handler.h"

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

TEST(ContextModelTest, CatalogDataSensitiveAndWeather) {
  TempDb db("context_model_test");
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db.path()));
  context_domain::ContextModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_EQ(model.GetCatalog().size(), 6u);
  EXPECT_EQ(model.GetCatalog({"Media"}).size(), 1u);

  const auto hist =
      model.GetData({"Media/WatchingHistory"}, {}, 2, "", "", false);
  EXPECT_EQ(hist.size(), 2u);
  EXPECT_EQ(hist[0].timestamp, "2026-12-19 20:45:00");

  const auto sens =
      model.GetData({"Setting/guid"}, {}, std::nullopt, "", "", true);
  EXPECT_EQ(sens.size(), 1u);
  EXPECT_EQ(sens[0].data_value, "sa-guid-9940-dali");

  const auto wf = model.GetWeatherForecast("37.56", "126.97");
  EXPECT_NE(wf.forecast_json.find("Seoul"), std::string::npos);
  EXPECT_FALSE(wf.cp_name.empty());
}

TEST(ContextPluginTest, AllFourContextPluginActions) {
  TempDb db("context_plugin_test");
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db.path()));
  context_domain::ContextModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  auto call = [&](const std::string& name, const Json::Value& args) {
    plugin_common::PluginRequest req;
    req.action_name = name;
    req.arguments = args;
    return context_domain::HandleContextPluginAction(model, req);
  };

  Json::Value empty(Json::objectValue);
  auto cat = call("Tv_Tizen.Action.Plugin.Context_GetCatalog", empty);
  EXPECT_EQ(cat.payload["status"].asString(), "success");
  EXPECT_GE(cat.payload["data"]["items"].size(), 5u);

  Json::Value ctx_args(Json::objectValue);
  ctx_args["plugin"] = "Setting";
  ctx_args["key"] = "Setting/locale";
  auto c = call("Tv_Tizen.Action.Plugin.Context_GetContext", ctx_args);
  EXPECT_EQ(c.payload["status"].asString(), "success");
  EXPECT_EQ(c.payload["data"]["value"].asString(), "ko-KR");

  Json::Value cnt_args(Json::objectValue);
  cnt_args["plugin"] = "Media";
  cnt_args["key"] = "Media/WatchingHistory";
  cnt_args["count"] = 2;
  auto bc = call("Tv_Tizen.Action.Plugin.Context_GetContextByCount", cnt_args);
  EXPECT_EQ(bc.payload["data"]["count"].asInt(), 2);

  Json::Value ts_args(Json::objectValue);
  ts_args["plugin"] = "Media";
  ts_args["key"] = "Media/WatchingHistory";
  ts_args["start_time"] = "2026-12-19 00:00:00";
  ts_args["end_time"] = "2026-12-19 23:59:59";
  auto bt =
      call("Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp", ts_args);
  EXPECT_EQ(bt.payload["data"]["count"].asInt(), 2);

  // Negative: invalid count
  cnt_args["count"] = 0;
  auto bad = call("Tv_Tizen.Action.Plugin.Context_GetContextByCount", cnt_args);
  EXPECT_EQ(bad.payload["status"].asString(), "error");
}

}  // namespace
