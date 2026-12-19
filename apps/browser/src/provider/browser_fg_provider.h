#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplBrowser.h"
#include "model/browser_model.h"

namespace browser_domain {

class BrowserFgActionService final : public rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase {
 public:
  BrowserFgActionService(std::string sender, std::string instance,
                          BrowserModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implbrowser::TizenEntityStatus ControlMedia(rpc_port::implbrowser::TizenEntityBrowserMediaCommand /*browserMediaCommand*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus ControlTab(rpc_port::implbrowser::TizenEntityTabCommand /*tabCommand*/, std::optional<rpc_port::implbrowser::TizenEntityTab>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus Exit() override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetCurrentPage(std::optional<rpc_port::implbrowser::TizenEntityWebPageInfo>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetMedia(std::optional<rpc_port::implbrowser::TizenEntityBrowserMedia>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetTabs(std::vector<rpc_port::implbrowser::TizenEntityTab>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus GoToScreen(rpc_port::implbrowser::TizenEntityBrowserScreen /*browserScreen*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus Navigate(rpc_port::implbrowser::TizenEntityNavigationCommand /*navigationCommand*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus OpenPage(rpc_port::implbrowser::TizenEntityWebPageInfo /*webPageInfo*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus Search(rpc_port::implbrowser::TizenEntityQuery /*query*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus SetScreenOption(rpc_port::implbrowser::TizenEntityBrowserScreenOption /*browserScreenOption*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus UpdatePageList(rpc_port::implbrowser::TizenEntityPageListCommand /*pageListCommand*/, std::optional<rpc_port::implbrowser::TizenEntityPageListItem>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }
  rpc_port::implbrowser::TizenEntityStatus SearchPageList(rpc_port::implbrowser::TizenEntityQuery /*query*/, std::vector<rpc_port::implbrowser::TizenEntityPageListItem>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BrowserFgFactory final : public rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase::Factory {
 public:
  explicit BrowserFgFactory(BrowserModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<BrowserFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace browser_domain
