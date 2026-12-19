#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplBrowser.h"
#include "model/browser_model.h"

namespace browser_domain {

inline rpc_port::implbrowser::TizenEntityWebPageInfo ToEntityPage(
    const WebPage& p) {
  rpc_port::implbrowser::TizenEntityWebPageInfo out;
  out.SetUrl(p.url);
  if (!p.title.empty()) out.SetTitle(p.title);
  if (!p.details.empty()) out.SetDetails(p.details);
  return out;
}

inline rpc_port::implbrowser::TizenEntityTab ToEntityTab(const BrowserTab& t) {
  rpc_port::implbrowser::TizenEntityTab out;
  out.SetId(t.id);
  out.SetOrdinal(t.ordinal);
  out.SetPage(ToEntityPage(t.page));
  out.SetFocused(t.focused);
  out.SetSecret(t.secret);
  return out;
}

inline rpc_port::implbrowser::TizenEntityPageListItem ToEntityPageListItem(
    const PageListEntry& e) {
  rpc_port::implbrowser::TizenEntityPageListItem out;
  out.SetId(e.id);
  out.SetList(e.list);
  out.SetPage(ToEntityPage(e.page));
  if (!e.date.empty()) out.SetDate(e.date);
  if (e.list == "history") out.SetVisitCount(e.visit_count);
  return out;
}

class BrowserFgActionService final
    : public rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase {
 public:
  BrowserFgActionService(std::string sender, std::string instance,
                         BrowserModel& model,
                         std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implbrowser::TizenEntityStatus ControlMedia(
      rpc_port::implbrowser::TizenEntityBrowserMediaCommand cmd) override {
    const auto res = model_.ControlMedia(cmd.GetOperation(), cmd.GetPosition(),
                                         cmd.GetOffset(), cmd.GetOrdinal());
    if (res.success && on_change_)
      on_change_("ControlMedia:" + cmd.GetOperation());
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus ControlTab(
      rpc_port::implbrowser::TizenEntityTabCommand cmd,
      std::optional<rpc_port::implbrowser::TizenEntityTab>& result) override {
    std::optional<WebPage> page;
    if (cmd.GetPage().has_value()) {
      page = WebPage{cmd.GetPage()->GetUrl(),
                     cmd.GetPage()->GetTitle().value_or(""),
                     cmd.GetPage()->GetDetails().value_or("")};
    }
    std::optional<std::string> tab_id;
    std::optional<int> tab_ord;
    if (cmd.GetTab().has_value()) {
      tab_id = cmd.GetTab()->GetId();
      tab_ord = cmd.GetTab()->GetOrdinal();
    }
    std::optional<BrowserTab> tab_out;
    const auto res =
        model_.ControlTab(cmd.GetOperation(), page, tab_id, tab_ord,
                          cmd.GetSecret().value_or(false), &tab_out);
    if (!res.success) {
      result.reset();
      return {false, res.reason};
    }
    if (tab_out.has_value()) {
      result = ToEntityTab(*tab_out);
    } else {
      result.reset();
    }
    if (on_change_) on_change_("ControlTab:" + cmd.GetOperation());
    return {true, ""};
  }

  rpc_port::implbrowser::TizenEntityStatus Exit() override {
    const auto res = model_.Exit();
    if (on_change_) on_change_("Exit");
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus GetCurrentPage(
      std::optional<rpc_port::implbrowser::TizenEntityWebPageInfo>& result)
      override {
    const auto p = model_.GetCurrentPage();
    if (!p.has_value()) {
      result.reset();
    } else {
      result = ToEntityPage(*p);
    }
    model_.RecordAction("Browser_GetCurrentPage", p ? p->url : "none");
    return {true, ""};
  }

  rpc_port::implbrowser::TizenEntityStatus GetMedia(
      std::optional<rpc_port::implbrowser::TizenEntityBrowserMedia>& result)
      override {
    const auto m = model_.GetMedia();
    if (!m.has_value()) {
      result.reset();
    } else {
      rpc_port::implbrowser::TizenEntityBrowserMedia out;
      out.SetTitle(m->title);
      if (m->duration_sec > 0) out.SetDuration(m->duration_sec);
      out.SetPosition(m->position_sec);
      out.SetPlaying(m->playing);
      result = out;
    }
    model_.RecordAction("Browser_GetMedia", m ? m->title : "none");
    return {true, ""};
  }

  rpc_port::implbrowser::TizenEntityStatus GetTabs(
      std::vector<rpc_port::implbrowser::TizenEntityTab>& result) override {
    result.clear();
    for (const auto& t : model_.GetTabs()) result.push_back(ToEntityTab(t));
    model_.RecordAction("Browser_GetTabs",
                        std::to_string(result.size()) + " tabs");
    return {true, ""};
  }

  rpc_port::implbrowser::TizenEntityStatus GoToScreen(
      rpc_port::implbrowser::TizenEntityBrowserScreen screen) override {
    const auto res = model_.GoToScreen(screen.GetName());
    if (res.success && on_change_) on_change_("GoToScreen:" + screen.GetName());
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus Navigate(
      rpc_port::implbrowser::TizenEntityNavigationCommand cmd) override {
    const auto res = model_.Navigate(cmd.GetOperation(), cmd.GetDirection(),
                                     cmd.GetAmount());
    if (res.success && on_change_) on_change_("Navigate:" + cmd.GetOperation());
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus OpenPage(
      rpc_port::implbrowser::TizenEntityWebPageInfo info) override {
    const auto res =
        model_.OpenPage(info.GetUrl(), info.GetTitle().value_or(""),
                        info.GetDetails().value_or(""));
    if (res.success && on_change_) on_change_("OpenPage:" + info.GetUrl());
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus Search(
      rpc_port::implbrowser::TizenEntityQuery query) override {
    const auto res = model_.SearchWeb(query.GetKeyword().value_or(""));
    if (res.success && on_change_) {
      on_change_("Search:" + query.GetKeyword().value_or(""));
    }
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus SetScreenOption(
      rpc_port::implbrowser::TizenEntityBrowserScreenOption opt) override {
    const auto res =
        model_.SetScreenOption(opt.GetName(), opt.GetEnabled(),
                               opt.GetZoomMode(), opt.GetZoomAmount());
    if (res.success && on_change_)
      on_change_("SetScreenOption:" + opt.GetName());
    return {res.success, res.reason};
  }

  rpc_port::implbrowser::TizenEntityStatus UpdatePageList(
      rpc_port::implbrowser::TizenEntityPageListCommand cmd,
      std::optional<rpc_port::implbrowser::TizenEntityPageListItem>& result)
      override {
    std::optional<WebPage> page;
    if (cmd.GetItem().GetPage().has_value()) {
      page = WebPage{cmd.GetItem().GetPage()->GetUrl(),
                     cmd.GetItem().GetPage()->GetTitle().value_or(""),
                     cmd.GetItem().GetPage()->GetDetails().value_or("")};
    }
    std::optional<PageListEntry> out_item;
    const auto res = model_.UpdatePageList(
        cmd.GetOperation(), cmd.GetItem().GetList().value_or("bookmark"),
        cmd.GetItem().GetId(), page, &out_item);
    if (!res.success) {
      result.reset();
      return {false, res.reason};
    }
    if (out_item.has_value()) {
      result = ToEntityPageListItem(*out_item);
    } else {
      result.reset();
    }
    if (on_change_) on_change_("UpdatePageList:" + cmd.GetOperation());
    return {true, ""};
  }

  rpc_port::implbrowser::TizenEntityStatus SearchPageList(
      rpc_port::implbrowser::TizenEntityQuery /*query*/,
      std::vector<rpc_port::implbrowser::TizenEntityPageListItem>& /*result*/)
      override {
    return {false, "Handled by org.tizen.dali.browser.service"};
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BrowserFgFactory final : public rpc_port::implbrowser::stub::
                                   TizenActionBrowser::ServiceBase::Factory {
 public:
  explicit BrowserFgFactory(
      BrowserModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implbrowser::stub::TizenActionBrowser::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<BrowserFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BrowserModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace browser_domain
