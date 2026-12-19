#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplPresentation.h"
#include "model/presentation_model.h"

namespace presentation_domain {

class PresentationFgActionService final
    : public rpc_port::implpresentation::stub::TizenActionPresentation::
          ServiceBase {
 public:
  PresentationFgActionService(
      std::string sender, std::string instance, PresentationModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implpresentation::stub::TizenActionPresentation::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implpresentation::TizenEntityStatus ShowNudge(
      rpc_port::implpresentation::TizenEntityNudge nudge) override {
    const std::string title = nudge.GetTitle().value_or("Assistant Nudge");
    std::vector<NudgeContentItem> items;
    for (const auto& c : nudge.GetContents()) {
      items.push_back({c.GetType(), c.GetValue()});
    }
    const auto r = model_.ShowNudge(title, items);
    if (!r.success) return {false, r.reason};
    model_.RecordAction("FG.ShowNudge", title);
    if (on_change_) on_change_("ShowNudge");
    return {true, ""};
  }

 private:
  PresentationModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class PresentationFgFactory final
    : public rpc_port::implpresentation::stub::TizenActionPresentation::
          ServiceBase::Factory {
 public:
  explicit PresentationFgFactory(
      PresentationModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implpresentation::stub::TizenActionPresentation::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<PresentationFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  PresentationModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace presentation_domain
