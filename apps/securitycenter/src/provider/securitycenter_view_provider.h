#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplView.h"
#include "action_common/annotated_view_registry.h"

namespace securitycenter_domain {

inline rpc_port::implview::TizenEntityView ToEntityView(
    const action_common::AnnotatedViewEntry& e) {
  rpc_port::implview::TizenEntityView v;
  v.SetId(e.id);
  if (!e.extra.empty()) {
    v.SetExtra(e.extra);
  }
  v.SetType(e.type);
  v.SetDescription(e.description);
  v.SetScreenBounds(rpc_port::implview::ScreenBounds(
      e.screen_bounds.x, e.screen_bounds.y, e.screen_bounds.width,
      e.screen_bounds.height));
  v.SetWindowBounds(rpc_port::implview::WindowBounds(
      e.window_bounds.x, e.window_bounds.y, e.window_bounds.width,
      e.window_bounds.height));
  v.SetIsFocused(e.is_focused);
  v.SetIsEnabled(e.is_enabled);
  v.SetAnnotation(rpc_port::implview::Annotation(
      e.annotation_name, e.annotation_role, e.annotation_value));
  return v;
}

class SecuritycenterViewService final : public rpc_port::implview::stub::TizenActionView::ServiceBase {
 public:
  SecuritycenterViewService(std::string sender, std::string instance,
               action_common::AnnotatedViewRegistry& registry)
      : rpc_port::implview::stub::TizenActionView::ServiceBase(
            std::move(sender), std::move(instance)),
        registry_(registry) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implview::TizenEntityStatus FindById(
      std::string id, rpc_port::implview::TizenEntityView& view) override {
    const auto res = registry_.FindById(id);
    if (!res.success || !res.view.has_value()) {
      return {false, res.reason};
    }
    view = ToEntityView(*res.view);
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetAnnotatedViews(
      std::vector<rpc_port::implview::TizenEntityView>& views) override {
    views.clear();
    for (const auto& e : registry_.GetAnnotatedViews()) {
      views.push_back(ToEntityView(e));
    }
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetFocusedView(
      rpc_port::implview::TizenEntityView& view) override {
    const auto res = registry_.GetFocusedView();
    if (!res.success || !res.view.has_value()) {
      return {false, res.reason};
    }
    view = ToEntityView(*res.view);
    return {true, ""};
  }

  rpc_port::implview::TizenEntityStatus GetScreenSummary(
      std::optional<rpc_port::implview::TizenEntityScreenSummary>& screen) override {
    screen.reset();
    return {false, "GetScreenSummary is not enabled"};
  }

 private:
  action_common::AnnotatedViewRegistry& registry_;
};

class SecuritycenterViewFactory final : public rpc_port::implview::stub::TizenActionView::ServiceBase::Factory {
 public:
  explicit SecuritycenterViewFactory(action_common::AnnotatedViewRegistry& registry)
      : registry_(registry) {}

  std::unique_ptr<rpc_port::implview::stub::TizenActionView::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<SecuritycenterViewService>(
        std::move(sender), std::move(instance), registry_);
  }

 private:
  action_common::AnnotatedViewRegistry& registry_;
};

}  // namespace securitycenter_domain
