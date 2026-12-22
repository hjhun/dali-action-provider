#include "plugin_common/plugin_abi.h"

#include <cstring>
#include <exception>
#include <sstream>

#include "action_common/trace_log.h"

namespace plugin_common {

PluginResponse PluginResponse::Ok(Json::Value payload, bool wrap_return) {
  PluginResponse r;
  r.success = true;
  r.reason.clear();
  r.payload = std::move(payload);
  r.wrap_return = wrap_return;
  return r;
}

PluginResponse PluginResponse::Error(std::string reason,
                                     Json::Value empty_payload,
                                     bool wrap_return) {
  PluginResponse r;
  r.success = false;
  r.reason = std::move(reason);
  r.payload = std::move(empty_payload);
  r.wrap_return = wrap_return;
  return r;
}

bool ParsePluginRequest(const char* action_model_json, PluginRequest& out,
                        std::string& error_out) {
  if (action_model_json == nullptr || action_model_json[0] == '\0') {
    error_out = "Empty plugin request JSON";
    return false;
  }
  Json::CharReaderBuilder builder;
  Json::Value root;
  std::string errs;
  std::istringstream iss(action_model_json);
  if (!Json::parseFromStream(builder, iss, &root, &errs) || !root.isObject()) {
    error_out = "Invalid JSON: " + errs;
    return false;
  }

  const Json::Value& params = root["params"];
  if (!params.isObject()) {
    error_out = "Missing 'params' object";
    return false;
  }
  if (!params.isMember("name") || !params["name"].isString() ||
      params["name"].asString().empty()) {
    error_out = "Missing 'params.name'";
    return false;
  }

  out.action_name = params["name"].asString();
  out.arguments = params.isMember("arguments") && params["arguments"].isObject()
                      ? params["arguments"]
                      : Json::Value(Json::objectValue);
  out.caller = root.isMember("__K_ACTION_CALLER")
                   ? root["__K_ACTION_CALLER"]
                   : Json::Value(Json::objectValue);
  return true;
}

std::string SerializePluginResponse(const PluginResponse& response) {
  Json::Value root(Json::objectValue);
  if (response.wrap_return) {
    Json::Value ret(Json::objectValue);
    ret["Success"] = response.success;
    ret["Reason"] = response.reason;
    root["return"] = std::move(ret);
    if (!response.payload.isNull()) {
      root["result"] = response.payload;
    }
  } else if (response.payload.isObject()) {
    root = response.payload;
  } else {
    root["Success"] = response.success;
    root["Reason"] = response.reason;
  }

  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  return Json::writeString(writer, root);
}

namespace {

// Hands the serialized response to the C caller, which frees it with free().
// Returns rc, or -1 when there is no memory for the response.
int ReturnResponse(const PluginResponse& response, int rc, char** result) {
  *result = strdup(SerializePluginResponse(response).c_str());
  if (*result != nullptr) return rc;
  action_common::TraceErr("action_err", "plugin", "result_alloc_failed");
  return -1;
}

}  // namespace

int ExecutePluginAction(const char* action_model_json, char** result,
                        const PluginDispatchFn& handler) {
  if (result == nullptr) {
    action_common::TraceWarnErr("action_err", "plugin", "null_result_pointer");
    return -1;
  }
  *result = nullptr;
  try {
    PluginRequest req;
    std::string parse_err;
    if (!ParsePluginRequest(action_model_json, req, parse_err)) {
      action_common::TraceWarnErr("action_err", "plugin", parse_err);
      return ReturnResponse(PluginResponse::Error(parse_err), -1, result);
    }
    action_common::TraceOk("action_in", req.action_name, "source=plugin");
    if (!handler) {
      action_common::TraceWarnErr("action_err", req.action_name,
                                  "no_plugin_handler");
      return ReturnResponse(PluginResponse::Error("No plugin handler"), -1,
                            result);
    }
    const PluginResponse resp = handler(req);
    if (resp.success) {
      action_common::TraceOk("action_out", req.action_name, "source=plugin");
    } else {
      action_common::TraceWarnErr(
          "action_err", req.action_name,
          resp.reason.empty() ? "handler_error" : resp.reason);
    }
    return ReturnResponse(resp, 0, result);
  } catch (const std::exception& e) {
    action_common::TraceErr("action_err", "plugin", e.what());
    return ReturnResponse(PluginResponse::Error(e.what()), -1, result);
  } catch (...) {
    action_common::TraceErr("action_err", "plugin", "unknown_plugin_error");
    return ReturnResponse(PluginResponse::Error("Unknown plugin error"), -1,
                          result);
  }
}

}  // namespace plugin_common
