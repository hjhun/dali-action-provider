#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ImplMultiView.h"
#include "model/multiview_model.h"

namespace multiview_domain {

inline rpc_port::implmultiview::TizenEntityApp ToEntityApp(const AppInfo& a) {
  rpc_port::implmultiview::TizenEntityApp out;
  out.SetAppId(a.app_id);
  out.SetName(a.name);
  return out;
}

inline rpc_port::implmultiview::TizenEntityMultiViewLayout ToEntityLayout(
    const MultiViewLayout& l) {
  rpc_port::implmultiview::TizenEntityMultiViewLayout out;
  out.SetLayoutType(l.layout_type);
  if (l.layout_type == "pip" && !l.pip_corner.empty()) {
    out.SetPipCorner(l.pip_corner);
  }
  std::vector<rpc_port::implmultiview::TizenEntityMultiViewScreen> screens;
  for (const auto& sc : l.screens) {
    rpc_port::implmultiview::TizenEntityMultiViewScreen es;
    es.SetSlotId(sc.slot_id);
    es.SetApp(sc.app_id);
    es.SetSizeLevel(sc.size_level);
    es.SetPosition(sc.position);
    es.SetIsFocused(sc.is_focused);
    screens.push_back(std::move(es));
  }
  out.SetScreens(std::move(screens));
  return out;
}

class MultiviewFgActionService final
    : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase {
 public:
  MultiviewFgActionService(
      std::string sender, std::string instance, MultiviewModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmultiview::TizenEntityStatus AddApp(
      rpc_port::implmultiview::TizenEntityApp App,
      rpc_port::implmultiview::TizenEntityMultiViewSlot MultiViewSlot,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res =
        model_.AddApp(MultiViewSlot.GetSlotId(), App.GetAppId(), &out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_)
      on_change_("AddApp:" + MultiViewSlot.GetSlotId());
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus Close() override {
    const auto res = model_.Close();
    if (res.success && on_change_) on_change_("Close");
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus GetModeInfo(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }

  rpc_port::implmultiview::TizenEntityStatus GetRunningApps(
      std::vector<rpc_port::implmultiview::TizenEntityApp>&) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }

  rpc_port::implmultiview::TizenEntityStatus GetSupportedApps(
      rpc_port::implmultiview::TizenEntityMultiViewSlot,
      std::vector<rpc_port::implmultiview::TizenEntityApp>&) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }

  rpc_port::implmultiview::TizenEntityStatus Launch(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res = model_.Launch(&out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) on_change_("Launch");
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus LaunchSplit(
      std::string LayoutType,
      std::vector<rpc_port::implmultiview::TizenEntityMultiViewSplitScreen>
          Screens,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::vector<std::pair<std::string, std::string>> pairs;
    for (const auto& s : Screens) {
      pairs.emplace_back(s.GetSlotId(), s.GetApp());
    }
    std::optional<MultiViewLayout> out;
    const auto res = model_.LaunchSplit(LayoutType, pairs, &out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) on_change_("LaunchSplit:" + LayoutType);
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus OpenPip(
      rpc_port::implmultiview::TizenEntityApp app,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res = model_.OpenPip(app.GetAppId(), &out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) on_change_("OpenPip:" + app.GetAppId());
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus RemoveApp(
      rpc_port::implmultiview::TizenEntityMultiViewSlot multiViewSlot,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res = model_.RemoveApp(multiViewSlot.GetSlotId(), &out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) {
      on_change_("RemoveApp:" + multiViewSlot.GetSlotId());
    }
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus SetFocus(
      rpc_port::implmultiview::TizenEntityMultiViewSlot multiViewSlot)
      override {
    const auto res = model_.SetFocus(multiViewSlot.GetSlotId());
    if (res.success && on_change_) {
      on_change_("SetFocus:" + multiViewSlot.GetSlotId());
    }
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus SetFullscreen(
      rpc_port::implmultiview::TizenEntityMultiViewSlot multiViewSlot)
      override {
    const auto res = model_.SetFullscreen(multiViewSlot.GetSlotId());
    if (res.success && on_change_) {
      on_change_("SetFullscreen:" + multiViewSlot.GetSlotId());
    }
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus SetPipPosition(
      rpc_port::implmultiview::TizenEntityPipPosition pipPosition) override {
    const auto res = model_.SetPipPosition(pipPosition.GetCorner());
    if (res.success && on_change_) {
      on_change_("SetPipPosition:" + pipPosition.GetCorner());
    }
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus SetScreenSize(
      rpc_port::implmultiview::TizenEntityMultiViewSlot MultiViewSlot,
      rpc_port::implmultiview::TizenEntitySizeLevel SizeLevel,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res = model_.SetScreenSize(MultiViewSlot.GetSlotId(),
                                          SizeLevel.GetValue(), &out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) {
      on_change_("SetScreenSize:" + SizeLevel.GetValue());
    }
    return {res.success, res.reason};
  }

  rpc_port::implmultiview::TizenEntityStatus SwapPip(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    std::optional<MultiViewLayout> out;
    const auto res = model_.SwapPip(&out);
    if (res.success && out) result = ToEntityLayout(*out);
    if (res.success && on_change_) on_change_("SwapPip");
    return {res.success, res.reason};
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MultiviewFgFactory final
    : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase::
          Factory {
 public:
  explicit MultiviewFgFactory(
      MultiviewModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<MultiviewFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace multiview_domain
