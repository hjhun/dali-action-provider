#include "action_common/annotated_view_service.h"

#include <utility>

namespace action_common {

using rpc_port::implview::TizenEntityScreenSummary;
using rpc_port::implview::TizenEntityStatus;
using rpc_port::implview::TizenEntityView;
using ServiceBase = rpc_port::implview::stub::TizenActionView::ServiceBase;

namespace {

TizenEntityView ToEntityView(const AnnotatedViewEntry& entry) {
  TizenEntityView view;
  view.SetId(entry.id);
  if (!entry.extra.empty()) view.SetExtra(entry.extra);
  view.SetType(entry.type);
  view.SetDescription(entry.description);
  const ViewBounds& screen = entry.screen_bounds;
  view.SetScreenBounds(rpc_port::implview::ScreenBounds(
      screen.x, screen.y, screen.width, screen.height));
  const ViewBounds& window = entry.window_bounds;
  view.SetWindowBounds(rpc_port::implview::WindowBounds(
      window.x, window.y, window.width, window.height));
  view.SetIsFocused(entry.is_focused);
  view.SetIsEnabled(entry.is_enabled);
  view.SetAnnotation(
      {entry.annotation_name, entry.annotation_role, entry.annotation_value});
  return view;
}

// Leaves view unchanged when the query failed.
TizenEntityStatus ToStatus(const ViewQueryResult& result,
                           TizenEntityView& view) {
  if (!result.success || !result.view) return {false, result.reason};
  view = ToEntityView(*result.view);
  return {true, ""};
}

}  // namespace

AnnotatedViewService::AnnotatedViewService(
    std::string sender, std::string instance,
    const AnnotatedViewRegistry& registry)
    : ServiceBase(std::move(sender), std::move(instance)),
      registry_(registry) {}

TizenEntityStatus AnnotatedViewService::FindById(std::string id,
                                                 TizenEntityView& view) {
  return ToStatus(registry_.FindById(id), view);
}

TizenEntityStatus AnnotatedViewService::GetAnnotatedViews(
    std::vector<TizenEntityView>& views) {
  views.clear();
  for (const auto& entry : registry_.GetAnnotatedViews()) {
    views.push_back(ToEntityView(entry));
  }
  return {true, ""};
}

TizenEntityStatus AnnotatedViewService::GetFocusedView(TizenEntityView& view) {
  return ToStatus(registry_.GetFocusedView(), view);
}

TizenEntityStatus AnnotatedViewService::GetScreenSummary(
    std::optional<TizenEntityScreenSummary>& screen) {
  screen.reset();
  return {false, "GetScreenSummary is not enabled"};
}

std::unique_ptr<ServiceBase> AnnotatedViewProvider::CreateService(
    std::string sender, std::string instance) {
  return std::make_unique<AnnotatedViewService>(std::move(sender),
                                                std::move(instance), registry_);
}

}  // namespace action_common
