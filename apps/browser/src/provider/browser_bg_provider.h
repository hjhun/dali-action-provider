#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplBrowser.h"
#include "model/browser_model.h"
#include "provider/browser_fg_provider.h"

namespace browser_domain {

class BrowserBgActionService final
    : public rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase {
 public:
  BrowserBgActionService(std::string sender, std::string instance,
                         BrowserModel& model,
                         std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implbrowser::TizenEntityStatus ControlMedia(
      rpc_port::implbrowser::TizenEntityBrowserMediaCommand) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus ControlTab(
      rpc_port::implbrowser::TizenEntityTabCommand,
      std::optional<rpc_port::implbrowser::TizenEntityTab>&) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus Exit() override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetCurrentPage(
      std::optional<rpc_port::implbrowser::TizenEntityWebPageInfo>&) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetMedia(
      std::optional<rpc_port::implbrowser::TizenEntityBrowserMedia>&) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus GetTabs(
      std::vector<rpc_port::implbrowser::TizenEntityTab>&) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus GoToScreen(
      rpc_port::implbrowser::TizenEntityBrowserScreen) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus Navigate(
      rpc_port::implbrowser::TizenEntityNavigationCommand) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus OpenPage(
      rpc_port::implbrowser::TizenEntityWebPageInfo) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus Search(
      rpc_port::implbrowser::TizenEntityQuery) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus SetScreenOption(
      rpc_port::implbrowser::TizenEntityBrowserScreenOption) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }
  rpc_port::implbrowser::TizenEntityStatus UpdatePageList(
      rpc_port::implbrowser::TizenEntityPageListCommand,
      std::optional<rpc_port::implbrowser::TizenEntityPageListItem>&) override {
    return {false, "Handled by org.tizen.dali.browser"};
  }

  rpc_port::implbrowser::TizenEntityStatus SearchPageList(
      rpc_port::implbrowser::TizenEntityQuery query,
      std::vector<rpc_port::implbrowser::TizenEntityPageListItem>& result)
      override {
    result.clear();
    const std::string cat = query.GetCategory().value_or("bookmark");
    const std::string kw = query.GetKeyword().value_or("");
    const int limit = query.GetLimit().value_or(20);
    for (const auto& entry : model_.SearchPageList(cat, kw, limit)) {
      result.push_back(ToEntityPageListItem(entry));
    }
    model_.RecordAction("Browser_SearchPageList",
                        cat + " (" + std::to_string(result.size()) + ")");
    if (on_change_) on_change_("SearchPageList:" + cat);
    return {true, ""};
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BrowserBgFactory final : public rpc_port::implbrowser::stub::
                                   TizenActionBrowser::ServiceBase::Factory {
 public:
  explicit BrowserBgFactory(
      BrowserModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<BrowserBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace browser_domain
