#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplView.h"
#include "action_common/annotated_view_registry.h"

namespace action_common {

// Serves the Common_Tizen.Action.View_* actions of one client from the
// registry of the application.
class AnnotatedViewService final
    : public rpc_port::implview::stub::TizenActionView::ServiceBase {
 public:
  AnnotatedViewService(std::string sender, std::string instance,
                       const AnnotatedViewRegistry& registry);

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implview::TizenEntityStatus FindById(
      std::string id, rpc_port::implview::TizenEntityView& view) override;
  rpc_port::implview::TizenEntityStatus GetAnnotatedViews(
      std::vector<rpc_port::implview::TizenEntityView>& views) override;
  rpc_port::implview::TizenEntityStatus GetFocusedView(
      rpc_port::implview::TizenEntityView& view) override;
  rpc_port::implview::TizenEntityStatus GetScreenSummary(
      std::optional<rpc_port::implview::TizenEntityScreenSummary>& screen)
      override;

 private:
  const AnnotatedViewRegistry& registry_;
};

// Creates an AnnotatedViewService for each client of a TizenActionView stub.
// The registry must outlive the stub.
class AnnotatedViewProvider final
    : public rpc_port::implview::stub::TizenActionView::ServiceBase::Factory {
 public:
  explicit AnnotatedViewProvider(const AnnotatedViewRegistry& registry)
      : registry_(registry) {}

  std::unique_ptr<rpc_port::implview::stub::TizenActionView::ServiceBase>
  CreateService(std::string sender, std::string instance) override;

 private:
  const AnnotatedViewRegistry& registry_;
};

}  // namespace action_common
