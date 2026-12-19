#include "model/app_catalog_handler.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace plugin_app {
namespace {

struct InstalledApp {
  std::string app_id;
  std::string label;
  std::string type;  // ui, service, widget
  std::string package_id;
  std::string version;
  bool hidden = false;
  bool preload = false;
  bool running = false;
  bool foreground = false;
  int pid = 0;
  std::string state;
};

struct StoreApp {
  std::string store_id;
  std::string app_id;
  std::string title;
  std::string version;
  std::string category;
  bool installed = false;
};

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

bool ContainsCi(const std::string& hay, const std::string& needle) {
  if (needle.empty()) return true;
  return Lower(hay).find(Lower(needle)) != std::string::npos;
}

bool IsProtectedSystemApp(const std::string& app_id) {
  const std::string id = Lower(app_id);
  static const std::vector<std::string> kProtected = {
      "org.tizen.homescreen",
      "org.tizen.system",
      "systemd",
      "aul",
      "dbus",
      "app_fw",
      "tizen-action",
      "tizen.shell",
  };
  for (const auto& p : kProtected) {
    if (id.find(p) != std::string::npos) return true;
  }
  return false;
}

std::mutex& RegistryMutex() {
  static std::mutex mu;
  return mu;
}

std::vector<InstalledApp>& AppRegistry() {
  static std::vector<InstalledApp> apps = {
      {"org.tizen.dali.home", "One UI Home", "ui", "org.tizen.dali.home",
       "0.1.0", false, true, true, true, 1201, "foreground"},
      {"org.tizen.dali.settings", "Settings", "ui", "org.tizen.dali.settings",
       "0.1.0", false, true, false, false, 0, "stopped"},
      {"org.tizen.dali.system", "Sound & Volume", "ui", "org.tizen.dali.system",
       "0.1.0", false, true, false, false, 0, "stopped"},
      {"org.tizen.dali.system.service", "System Service", "service",
       "org.tizen.dali.system", "0.1.0", true, true, true, false, 1244,
       "service"},
      {"org.tizen.dali.context.service", "Context Service", "service",
       "org.tizen.dali.context", "0.1.0", true, true, true, false, 1250,
       "service"},
      {"org.tizen.dali.music", "Samsung Music", "ui", "org.tizen.dali.music",
       "0.1.0", false, false, true, false, 1302, "background"},
      {"org.tizen.dali.video", "Samsung Video", "ui", "org.tizen.dali.video",
       "0.1.0", false, false, false, false, 0, "stopped"},
      {"org.tizen.dali.browser", "Samsung Internet", "ui",
       "org.tizen.dali.browser", "0.1.0", false, false, false, false, 0,
       "stopped"},
      {"org.tizen.dali.gaming", "Gaming Hub", "ui", "org.tizen.dali.gaming",
       "0.1.0", false, false, false, false, 0, "stopped"},
      {"org.tizen.dali.iot", "SmartThings", "ui", "org.tizen.dali.iot", "0.1.0",
       false, false, false, false, 0, "stopped"},
      {"org.tizen.dali.securitycenter", "SecurityCenter", "ui",
       "org.tizen.dali.securitycenter", "0.1.0", false, true, false, false, 0,
       "stopped"},
      {"org.tizen.homescreen", "Tizen Homescreen", "ui", "org.tizen.homescreen",
       "10.0.0", false, true, true, false, 900, "background"},
  };
  return apps;
}

std::vector<StoreApp>& StoreRegistry() {
  static std::vector<StoreApp> store = {
      {"111399000128", "com.netflix.tv", "Netflix", "8.4.2", "Video", false},
      {"111399000256", "com.google.youtube.tv", "YouTube", "4.12.0", "Video",
       false},
      {"111399000512", "com.spotify.tv", "Spotify", "3.9.1", "Music", false},
      {"111399001024", "org.tizen.dali.gaming", "Gaming Hub", "0.1.0", "Games",
       true},
  };
  return store;
}

InstalledApp* FindApp(const std::string& query) {
  auto& apps = AppRegistry();
  for (auto& a : apps) {
    if (Lower(a.app_id) == Lower(query)) return &a;
  }
  for (auto& a : apps) {
    if (ContainsCi(a.label, query) || ContainsCi(a.app_id, query)) return &a;
  }
  return nullptr;
}

plugin_common::PluginResponse JsonStatus(bool ok, const std::string& msg,
                                         Json::Value data) {
  Json::Value root(Json::objectValue);
  root["status"] = ok ? "success" : "error";
  if (!msg.empty()) root["message"] = msg;
  if (!data.isNull()) root["data"] = std::move(data);
  if (!ok) {
    Json::Value err(Json::objectValue);
    err["code"] = "app_action_error";
    err["message"] = msg;
    root["error"] = std::move(err);
  }
  return plugin_common::PluginResponse::Ok(root, false);
}

plugin_common::PluginResponse SimpleError(const std::string& error_msg) {
  Json::Value root(Json::objectValue);
  root["error"] = error_msg;
  return plugin_common::PluginResponse::Ok(root, false);
}

Json::Value AppToJson(const InstalledApp& a) {
  Json::Value o(Json::objectValue);
  o["app_id"] = a.app_id;
  o["label"] = a.label;
  o["type"] = a.type;
  o["enabled"] = true;
  o["hidden"] = a.hidden;
  o["preload"] = a.preload;
  o["package_id"] = a.package_id;
  o["installed_from"] = a.preload ? "platform" : "store";
  o["version"] = a.version;
  o["locked"] = false;
  o["removable"] = !a.preload;
  o["runs_as_id"] = Json::Value(Json::nullValue);
  o["running"] = a.running;
  o["pid"] = a.running ? Json::Value(a.pid) : Json::Value(Json::nullValue);
  o["state"] = a.running ? Json::Value(a.state) : Json::Value(Json::nullValue);
  return o;
}

}  // namespace

plugin_common::PluginResponse HandleAppPluginAction(
    const plugin_common::PluginRequest& req) {
  std::lock_guard<std::mutex> lock(RegistryMutex());
  const std::string& n = req.action_name;
  const auto& args = req.arguments;

  if (n == "Tv_Tizen.Action.Plugin.App_List") {
    const std::string query = args.isMember("query") && args["query"].isString()
                                  ? args["query"].asString()
                                  : "";
    const std::string type = args.isMember("type") && args["type"].isString()
                                 ? args["type"].asString()
                                 : "all";
    const bool include_hidden =
        args.isMember("include_hidden") && args["include_hidden"].isBool()
            ? args["include_hidden"].asBool()
            : false;
    int limit = 50;
    if (args.isMember("limit") && args["limit"].isInt()) {
      limit = std::clamp(args["limit"].asInt(), 1, 200);
    }

    Json::Value list(Json::arrayValue);
    int total = 0;
    for (const auto& a : AppRegistry()) {
      if (!include_hidden && a.hidden) continue;
      if (type != "all" && a.type != type) continue;
      if (!query.empty() && !ContainsCi(a.label, query) &&
          !ContainsCi(a.app_id, query)) {
        continue;
      }
      ++total;
      if (static_cast<int>(list.size()) < limit) {
        list.append(AppToJson(a));
      }
    }
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(list.size());
    data["total"] = total;
    data["apps"] = std::move(list);
    return JsonStatus(true, "", std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_ListRunning") {
    const bool include_service =
        args.isMember("include_service") && args["include_service"].isBool()
            ? args["include_service"].asBool()
            : false;
    Json::Value list(Json::arrayValue);
    for (const auto& a : AppRegistry()) {
      if (!a.running) continue;
      if (!include_service && a.type == "service") continue;
      list.append(AppToJson(a));
    }
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(list.size());
    data["apps"] = std::move(list);
    return JsonStatus(true, "", std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_Get") {
    const std::string q = args.isMember("app") && args["app"].isString()
                              ? args["app"].asString()
                              : "";
    if (q.empty()) {
      return JsonStatus(false, "Missing required 'app' parameter",
                        Json::Value(Json::nullValue));
    }
    const auto* a = FindApp(q);
    if (!a) {
      return JsonStatus(false, "App not found: " + q,
                        Json::Value(Json::nullValue));
    }
    return JsonStatus(true, "", AppToJson(*a));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_GetForeground") {
    for (const auto& a : AppRegistry()) {
      if (a.foreground) {
        Json::Value data(Json::objectValue);
        data["app_id"] = a.app_id;
        data["label"] = a.label;
        data["pid"] = a.pid;
        return JsonStatus(true, "", std::move(data));
      }
    }
    return JsonStatus(false, "No foreground app", Json::Value(Json::nullValue));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_Launch") {
    const std::string q = args.isMember("app") && args["app"].isString()
                              ? args["app"].asString()
                              : "";
    if (q.empty()) {
      return JsonStatus(false, "Missing required 'app' parameter",
                        Json::Value(Json::nullValue));
    }
    auto* a = FindApp(q);
    if (!a) {
      return JsonStatus(false, "App not found: " + q,
                        Json::Value(Json::nullValue));
    }
    for (auto& other : AppRegistry()) other.foreground = false;
    a->running = true;
    a->foreground = true;
    if (a->pid == 0) a->pid = 2100;
    a->state = "foreground";
    Json::Value data(Json::objectValue);
    data["app_id"] = a->app_id;
    data["runs_as_id"] = Json::Value(Json::nullValue);
    data["action"] = "launched";
    data["pid"] = a->pid;
    return JsonStatus(true, "Launched " + a->label, std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_Terminate") {
    const std::string q = args.isMember("app") && args["app"].isString()
                              ? args["app"].asString()
                              : "";
    if (q.empty()) {
      return JsonStatus(false, "Missing required 'app' parameter",
                        Json::Value(Json::nullValue));
    }
    auto* a = FindApp(q);
    if (!a) {
      return JsonStatus(false, "App not found: " + q,
                        Json::Value(Json::nullValue));
    }
    if (IsProtectedSystemApp(a->app_id) || a->type == "service") {
      return JsonStatus(
          false,
          "Refused to terminate protected system/service app: " + a->app_id,
          Json::Value(Json::nullValue));
    }
    const bool was_running = a->running;
    a->running = false;
    a->foreground = false;
    a->pid = 0;
    a->state = "stopped";
    Json::Value data(Json::objectValue);
    data["app_id"] = a->app_id;
    data["runs_as_id"] = a->app_id;
    data["was_running"] = was_running;
    data["terminated"] = true;
    return JsonStatus(true, "Terminated " + a->label, std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_FindStoreApps") {
    std::vector<std::string> queries;
    if (args.isMember("query") && args["query"].isArray()) {
      for (const auto& item : args["query"]) {
        if (item.isString() && !item.asString().empty()) {
          queries.push_back(item.asString());
        }
      }
    } else if (args.isMember("query") && args["query"].isString() &&
               !args["query"].asString().empty()) {
      queries.push_back(args["query"].asString());
    }
    if (queries.empty()) {
      return JsonStatus(false, "Missing required 'query' parameter",
                        Json::Value(Json::nullValue));
    }
    int limit = 20;
    if (args.isMember("limit") && args["limit"].isInt()) {
      limit = std::clamp(args["limit"].asInt(), 1, 50);
    }
    Json::Value apps(Json::arrayValue);
    int total = 0;
    for (const auto& s : StoreRegistry()) {
      bool match = false;
      for (const auto& q : queries) {
        if (ContainsCi(s.title, q) || ContainsCi(s.category, q) ||
            ContainsCi(s.app_id, q)) {
          match = true;
          break;
        }
      }
      if (!match) {
        continue;
      }
      ++total;
      if (static_cast<int>(apps.size()) < limit) {
        Json::Value o(Json::objectValue);
        o["store_id"] = s.store_id;
        o["app_id"] = s.app_id;
        o["title"] = s.title;
        o["version"] = s.version;
        o["category"] = s.category;
        o["installed"] = s.installed;
        apps.append(std::move(o));
      }
    }
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(apps.size());
    data["total"] = total;
    data["apps"] = std::move(apps);
    return JsonStatus(true, "", std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_Install") {
    const std::string sid =
        args.isMember("store_id") && args["store_id"].isString()
            ? args["store_id"].asString()
            : "";
    if (sid.empty()) {
      return JsonStatus(false, "Missing required 'store_id'",
                        Json::Value(Json::nullValue));
    }
    for (auto& s : StoreRegistry()) {
      if (s.store_id == sid) {
        const bool already = s.installed;
        s.installed = true;
        Json::Value data(Json::objectValue);
        data["store_id"] = s.store_id;
        data["app_id"] = s.app_id;
        data["title"] = s.title;
        data["version"] = s.version;
        data["installed"] = true;
        data["already_installed"] = already;
        return JsonStatus(
            true,
            already ? "Already installed" : ("Simulated install: " + s.title),
            std::move(data));
      }
    }
    return JsonStatus(false, "Unknown store_id: " + sid,
                      Json::Value(Json::nullValue));
  }

  if (n == "Tv_Tizen.Action.Plugin.App_LaunchStoreDetail") {
    const std::string sid =
        args.isMember("storeId") && args["storeId"].isString()
            ? args["storeId"].asString()
            : "";
    if (sid.empty()) return SimpleError("Missing required 'storeId'");
    return SimpleError("");
  }

  if (n == "Tv_Tizen.Action.Plugin.App_LaunchStoreSettings") {
    return SimpleError("");
  }

  if (n == "Tv_Tizen.Action.Plugin.App_LaunchMyContentsUsb") {
    const std::string dev =
        args.isMember("devicePath") && args["devicePath"].isString()
            ? args["devicePath"].asString()
            : "/opt/media/USBDriveA1";
    if (dev.find("..") != std::string::npos) {
      return SimpleError("Invalid USB devicePath");
    }
    return SimpleError("");
  }

  return JsonStatus(false, "Unsupported action: " + n,
                    Json::Value(Json::nullValue));
}

}  // namespace plugin_app
