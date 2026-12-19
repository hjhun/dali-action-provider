#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplMultiView.h"
#include "model/multiview_model.h"

namespace multiview_domain {

class MultiviewFgActionService final : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase {
 public:
  MultiviewFgActionService(std::string sender, std::string instance,
                          MultiviewModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implmultiview::TizenEntityStatus AddApp(rpc_port::implmultiview::TizenEntityApp /*App*/, rpc_port::implmultiview::TizenEntityMultiViewSlot /*MultiViewSlot*/, std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus Close() override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus GetModeInfo(std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus GetRunningApps(std::vector<rpc_port::implmultiview::TizenEntityApp>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus Launch(std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus LaunchSplit(std::string /*LayoutType*/, std::vector<rpc_port::implmultiview::TizenEntityMultiViewSplitScreen> /*Screens*/, std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus OpenPip(rpc_port::implmultiview::TizenEntityApp /*app*/, std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus RemoveApp(rpc_port::implmultiview::TizenEntityMultiViewSlot /*multiViewSlot*/, std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetFocus(rpc_port::implmultiview::TizenEntityMultiViewSlot /*multiViewSlot*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetFullscreen(rpc_port::implmultiview::TizenEntityMultiViewSlot /*multiViewSlot*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetPipPosition(rpc_port::implmultiview::TizenEntityPipPosition /*pipPosition*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus SetScreenSize(rpc_port::implmultiview::TizenEntityMultiViewSlot /*MultiViewSlot*/, rpc_port::implmultiview::TizenEntitySizeLevel /*SizeLevel*/, std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus SwapPip(std::optional<rpc_port::implmultiview::TizenEntityMultiViewLayout>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }
  rpc_port::implmultiview::TizenEntityStatus GetSupportedApps(rpc_port::implmultiview::TizenEntityMultiViewSlot /*multiViewSlot*/, std::vector<rpc_port::implmultiview::TizenEntityApp>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.multiview.service"};
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class MultiviewFgFactory final : public rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase::Factory {
 public:
  explicit MultiviewFgFactory(MultiviewModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implmultiview::stub::TizenActionMultiView::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<MultiviewFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  MultiviewModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace multiview_domain
