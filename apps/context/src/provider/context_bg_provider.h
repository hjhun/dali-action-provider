#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplContext.h"
#include "model/context_model.h"

namespace context_domain {

class ContextBgActionService final : public rpc_port::implcontext::stub::TizenActionContext::ServiceBase {
 public:
  ContextBgActionService(std::string sender, std::string instance,
                          ContextModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implcontext::stub::TizenActionContext::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implcontext::TizenEntityStatus GetEventCatalog(std::vector<rpc_port::implcontext::TizenEntityContextCatalogItem>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }
  rpc_port::implcontext::TizenEntityStatus Subscribe(std::vector<std::string> /*dataKeys*/, std::optional<std::vector<std::string>> /*puids*/, std::unique_ptr<rpc_port::implcontext::stub::TizenActionContext::SubscribeEvent> /*event*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }
  rpc_port::implcontext::TizenEntityStatus GetCatalog(std::vector<rpc_port::implcontext::TizenEntityContextCatalogItem>& /*items*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }
  rpc_port::implcontext::TizenEntityStatus GetSensitiveContext(std::vector<std::string> /*keys*/, std::optional<std::vector<std::string>> /*puids*/, std::optional<rpc_port::implcontext::TizenEntityContextQuery> /*query*/, std::optional<std::vector<rpc_port::implcontext::TizenEntityContextChange>>& /*contexts*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }
  rpc_port::implcontext::TizenEntityStatus GetWeatherForecast(std::optional<std::string> /*latitude*/, std::optional<std::string> /*longitude*/, std::optional<rpc_port::implcontext::TizenEntityWeatherForecast>& /*weather*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }
  rpc_port::implcontext::TizenEntityStatus GetData(std::vector<std::string> /*keys*/, std::optional<std::vector<std::string>> /*puids*/, std::optional<rpc_port::implcontext::TizenEntityContextQuery> /*query*/, std::optional<std::vector<rpc_port::implcontext::TizenEntityContextChange>>& /*contexts*/) override {
    return {false, "Handled by org.tizen.dali.context"};
  }

 private:
  ContextModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ContextBgFactory final : public rpc_port::implcontext::stub::TizenActionContext::ServiceBase::Factory {
 public:
  explicit ContextBgFactory(ContextModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implcontext::stub::TizenActionContext::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<ContextBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ContextModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace context_domain
