#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplContext.h"
#include "model/context_model.h"

namespace context_domain {

inline rpc_port::implcontext::TizenEntityContextCatalogItem ToCatalogEntity(
    const ContextCatalogEntry& e) {
  rpc_port::implcontext::TizenEntityContextCatalogItem item;
  item.SetDataKey(e.data_key);
  item.SetType(e.type);
  item.SetScope(e.scope);
  item.SetDescription(e.description);
  item.SetSensitive(e.sensitive);
  item.SetPiiLevel(e.pii_level);
  return item;
}

inline rpc_port::implcontext::TizenEntityContextChange ToChangeEntity(
    const ContextRecord& r) {
  rpc_port::implcontext::TizenEntityContextChange ch;
  ch.SetDataKey(r.data_key);
  ch.SetTimestamp(r.timestamp);
  ch.SetDataValue(r.data_value);
  if (!r.puid.empty()) ch.SetPuid(r.puid);
  ch.SetPiiLevel(r.pii_level);
  return ch;
}

class ContextBgActionService final
    : public rpc_port::implcontext::stub::TizenActionContext::ServiceBase {
 public:
  ContextBgActionService(std::string sender, std::string instance,
                         ContextModel& model,
                         std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcontext::stub::TizenActionContext::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcontext::TizenEntityStatus GetEventCatalog(
      std::vector<rpc_port::implcontext::TizenEntityContextCatalogItem>& result)
      override {
    result.clear();
    for (const auto& e : model_.GetCatalog()) {
      result.push_back(ToCatalogEntity(e));
    }
    model_.RecordAction("BG.GetEventCatalog", std::to_string(result.size()));
    return {true, ""};
  }

  rpc_port::implcontext::TizenEntityStatus Subscribe(
      std::vector<std::string> dataKeys,
      std::optional<std::vector<std::string>> /*puids*/,
      std::unique_ptr<
          rpc_port::implcontext::stub::TizenActionContext::SubscribeEvent>
      /*event*/) override {
    if (dataKeys.empty()) {
      return {false, "invalid: dataKeys must not be empty"};
    }
    model_.RecordAction("BG.Subscribe", std::to_string(dataKeys.size()));
    return {true, ""};
  }

  rpc_port::implcontext::TizenEntityStatus GetCatalog(
      std::vector<rpc_port::implcontext::TizenEntityContextCatalogItem>& items)
      override {
    items.clear();
    for (const auto& e : model_.GetCatalog()) {
      items.push_back(ToCatalogEntity(e));
    }
    model_.RecordAction("BG.GetCatalog", std::to_string(items.size()));
    if (on_change_) on_change_("GetCatalog");
    return {true, ""};
  }

  rpc_port::implcontext::TizenEntityStatus GetSensitiveContext(
      std::vector<std::string> keys,
      std::optional<std::vector<std::string>> puids,
      std::optional<rpc_port::implcontext::TizenEntityContextQuery> query,
      std::optional<
          std::vector<rpc_port::implcontext::TizenEntityContextChange>>&
          contexts) override {
    if (keys.empty()) {
      return {false, "invalid: keys must not be empty"};
    }
    std::vector<std::string> pvec = puids.value_or(std::vector<std::string>{});
    std::optional<int> count;
    std::string start_t, end_t;
    if (query.has_value()) {
      count = query->GetCount();
      start_t = query->GetStartTime().value_or("");
      end_t = query->GetEndTime().value_or("");
    }
    std::vector<rpc_port::implcontext::TizenEntityContextChange> out;
    for (const auto& r :
         model_.GetData(keys, pvec, count, start_t, end_t, true)) {
      out.push_back(ToChangeEntity(r));
    }
    contexts = std::move(out);
    model_.RecordAction("BG.GetSensitiveContext",
                        std::to_string(contexts->size()));
    if (on_change_) on_change_("GetSensitiveContext");
    return {true, ""};
  }

  rpc_port::implcontext::TizenEntityStatus GetWeatherForecast(
      std::optional<std::string> latitude, std::optional<std::string> longitude,
      std::optional<rpc_port::implcontext::TizenEntityWeatherForecast>& weather)
      override {
    const auto wf = model_.GetWeatherForecast(latitude.value_or(""),
                                              longitude.value_or(""));
    rpc_port::implcontext::TizenEntityWeatherForecast e;
    e.SetForecast(wf.forecast_json);
    e.SetCpName(wf.cp_name);
    e.SetCpIcon(wf.cp_icon);
    e.SetCpLink(wf.cp_link);
    weather = std::move(e);
    model_.RecordAction("BG.GetWeatherForecast", wf.cp_name);
    if (on_change_) on_change_("GetWeatherForecast");
    return {true, ""};
  }

  rpc_port::implcontext::TizenEntityStatus GetData(
      std::vector<std::string> keys,
      std::optional<std::vector<std::string>> puids,
      std::optional<rpc_port::implcontext::TizenEntityContextQuery> query,
      std::optional<
          std::vector<rpc_port::implcontext::TizenEntityContextChange>>&
          contexts) override {
    if (keys.empty()) {
      return {false, "invalid: keys must not be empty"};
    }
    std::vector<std::string> pvec = puids.value_or(std::vector<std::string>{});
    std::optional<int> count;
    std::string start_t, end_t;
    if (query.has_value()) {
      count = query->GetCount();
      start_t = query->GetStartTime().value_or("");
      end_t = query->GetEndTime().value_or("");
    }
    std::vector<rpc_port::implcontext::TizenEntityContextChange> out;
    for (const auto& r :
         model_.GetData(keys, pvec, count, start_t, end_t, false)) {
      out.push_back(ToChangeEntity(r));
    }
    contexts = std::move(out);
    model_.RecordAction("BG.GetData", std::to_string(contexts->size()));
    if (on_change_) on_change_("GetData");
    return {true, ""};
  }

 private:
  ContextModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ContextBgFactory final : public rpc_port::implcontext::stub::
                                   TizenActionContext::ServiceBase::Factory {
 public:
  explicit ContextBgFactory(
      ContextModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implcontext::stub::TizenActionContext::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ContextBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ContextModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace context_domain
