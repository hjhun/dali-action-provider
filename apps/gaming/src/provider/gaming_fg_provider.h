#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplGaming.h"
#include "model/gaming_model.h"

namespace gaming_domain {

class GamingFgActionService final : public rpc_port::implgaming::stub::TizenActionGaming::ServiceBase {
 public:
  GamingFgActionService(std::string sender, std::string instance,
                          GamingModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implgaming::stub::TizenActionGaming::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implgaming::TizenEntityStatus CheckGameBarGenreEnable(rpc_port::implgaming::TizenEntityGameBarGenreEnabled& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus CloseGameBar() override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetBookmarks(std::vector<rpc_port::implgaming::TizenEntityGame>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetConnectedConsoles(std::vector<rpc_port::implgaming::TizenEntityBroadcastSource>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetGameBarGenre(std::optional<rpc_port::implgaming::TizenEntityGameBarGenre>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetGameBarGenreOptions(std::vector<rpc_port::implgaming::TizenEntityGameBarGenre>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetLastPlayed(std::optional<rpc_port::implgaming::TizenEntityGame>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetRecentlyPlayed(std::vector<rpc_port::implgaming::TizenEntityGame>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetSubscriptions(std::vector<rpc_port::implgaming::TizenEntitySubscription>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus Launch(rpc_port::implgaming::TizenEntityGame /*game*/, std::optional<std::string> /*service*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus OpenGameBar() override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus SetGameBarGenre(rpc_port::implgaming::TizenEntityGameBarGenre /*gameBarGenre*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus AddBookmark(rpc_port::implgaming::TizenEntityGame /*game*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus RemoveBookmark(rpc_port::implgaming::TizenEntityGame /*game*/) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class GamingFgFactory final : public rpc_port::implgaming::stub::TizenActionGaming::ServiceBase::Factory {
 public:
  explicit GamingFgFactory(GamingModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implgaming::stub::TizenActionGaming::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<GamingFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace gaming_domain
