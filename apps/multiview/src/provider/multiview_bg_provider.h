#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplMultiView.h"
#include "model/multiview_model.h"
#include "provider/multiview_fg_provider.h"

namespace multiview_domain {

class MultiviewBgActionService final
    : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase {
 public:
  MultiviewBgActionService(
      std::string sender, std::string instance, MultiviewModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmultiview::TizenEntityStatus AddApp(
      rpc_port::implmultiview::TizenEntityApp,
      rpc_port::implmultiview::TizenEntityMultiViewSlot,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus Close() override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus GetModeInfo(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&
          result) override {
    const auto info = model_.GetModeInfo();
    if (!info.has_value()) {
      result.reset();
    } else {
      result = ToEntityLayout(*info);
    }
    model_.RecordAction("MultiView_GetModeInfo",
                        info ? info->layout_type : "off");
    return {true, ""};
  }
  rpc_port::implmultiview::TizenEntityStatus GetRunningApps(
      std::vector<rpc_port::implmultiview::TizenEntityApp>& result) override {
    result.clear();
    for (const auto& a : model_.GetRunningApps()) {
      result.push_back(ToEntityApp(a));
    }
    model_.RecordAction("MultiView_GetRunningApps",
                        std::to_string(result.size()) + " apps");
    return {true, ""};
  }
  rpc_port::implmultiview::TizenEntityStatus Launch(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus LaunchSplit(
      std::string,
      std::vector<rpc_port::implmultiview::TizenEntityMultiViewSplitScreen>,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus OpenPip(
      rpc_port::implmultiview::TizenEntityApp,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus RemoveApp(
      rpc_port::implmultiview::TizenEntityMultiViewSlot,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetFocus(
      rpc_port::implmultiview::TizenEntityMultiViewSlot) override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetFullscreen(
      rpc_port::implmultiview::TizenEntityMultiViewSlot) override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetPipPosition(
      rpc_port::implmultiview::TizenEntityPipPosition) override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetScreenSize(
      rpc_port::implmultiview::TizenEntityMultiViewSlot,
      rpc_port::implmultiview::TizenEntitySizeLevel,
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus SwapPip(
      std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>&)
      override {
    return {false, "Handled by org.tizen.dali.multiview"};
  }
  rpc_port::implmultiview::TizenEntityStatus GetSupportedApps(
      rpc_port::implmultiview::TizenEntityMultiViewSlot slot,
      std::vector<rpc_port::implmultiview::TizenEntityApp>& result) override {
    result.clear();
    for (const auto& a : model_.GetSupportedApps(slot.GetSlotId())) {
      result.push_back(ToEntityApp(a));
    }
    model_.RecordAction(
        "MultiView_GetSupportedApps",
        slot.GetSlotId() + " (" + std::to_string(result.size()) + ")");
    return {true, ""};
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MultiviewBgFactory final
    : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase::
          Factory {
 public:
  explicit MultiviewBgFactory(
      MultiviewModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<MultiviewBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace multiview_domain
