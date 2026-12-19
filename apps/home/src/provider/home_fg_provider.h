#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplHome.h"
#include "model/home_model.h"

namespace home_domain {

class HomeFgActionService final : public rpc_port::implhome::stub::TizenActionHome::ServiceBase {
 public:
  HomeFgActionService(std::string sender, std::string instance,
                          HomeModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implhome::stub::TizenActionHome::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implhome::TizenEntityStatus GetCurrentPage(rpc_port::implhome::TizenEntityHomePage& /*result*/) override {
    return {false, "Handled by org.tizen.dali.home.service"};
  }
  rpc_port::implhome::TizenEntityStatus SwitchPage(rpc_port::implhome::TizenEntityHomePage /*homePage*/) override {
    return {false, "Handled by org.tizen.dali.home.service"};
  }

 private:
  HomeModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class HomeFgFactory final : public rpc_port::implhome::stub::TizenActionHome::ServiceBase::Factory {
 public:
  explicit HomeFgFactory(HomeModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implhome::stub::TizenActionHome::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<HomeFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  HomeModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace home_domain
