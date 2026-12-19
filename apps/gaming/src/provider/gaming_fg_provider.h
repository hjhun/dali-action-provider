#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplGaming.h"
#include "model/gaming_model.h"

namespace gaming_domain {

inline rpc_port::implgaming::TizenEntityGame ToEntityGame(const GameEntry& g) {
  rpc_port::implgaming::TizenEntityGame out;
  out.SetId(g.id);
  out.SetName(g.name);
  std::vector<rpc_port::implgaming::TizenEntityGameProvider> provs;
  for (const auto& p : g.providers) {
    rpc_port::implgaming::TizenEntityGameProvider ep;
    ep.SetAppId(p.app_id);
    if (!p.deep_link.empty()) ep.SetDeepLink(p.deep_link);
    if (!p.name.empty()) ep.SetName(p.name);
    if (!p.icon_url.empty()) ep.SetIconUrl(p.icon_url);
    provs.push_back(std::move(ep));
  }
  out.SetProviders(std::move(provs));
  if (!g.image_url.empty()) out.SetImageUrl(g.image_url);
  if (!g.last_played_at.empty()) out.SetLastPlayedAt(g.last_played_at);
  return out;
}

class GamingFgActionService final
    : public rpc_port::implgaming::stub::TizenActionGaming::ServiceBase {
 public:
  GamingFgActionService(std::string sender, std::string instance,
                        GamingModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implgaming::stub::TizenActionGaming::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implgaming::TizenEntityStatus CheckGameBarGenreEnable(
      rpc_port::implgaming::TizenEntityGameBarGenreEnabled&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus CloseGameBar() override {
    const auto res = model_.CloseGameBar();
    if (res.success && on_change_) on_change_("CloseGameBar");
    return {res.success, res.reason};
  }
  rpc_port::implgaming::TizenEntityStatus GetBookmarks(
      std::vector<rpc_port::implgaming::TizenEntityGame>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetConnectedConsoles(
      std::vector<rpc_port::implgaming::TizenEntityBroadcastSource>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetGameBarGenre(
      std::optional<rpc_port::implgaming::TizenEntityGameBarGenre>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetGameBarGenreOptions(
      std::vector<rpc_port::implgaming::TizenEntityGameBarGenre>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetLastPlayed(
      std::optional<rpc_port::implgaming::TizenEntityGame>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetRecentlyPlayed(
      std::vector<rpc_port::implgaming::TizenEntityGame>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus GetSubscriptions(
      std::vector<rpc_port::implgaming::TizenEntitySubscription>&) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus Launch(
      rpc_port::implgaming::TizenEntityGame game,
      std::optional<std::string> service) override {
    const auto res =
        model_.LaunchGame(game.GetId().value_or(""), game.GetName(), service);
    if (res.success && on_change_) on_change_("Launch:" + game.GetName());
    return {res.success, res.reason};
  }
  rpc_port::implgaming::TizenEntityStatus OpenGameBar() override {
    const auto res = model_.OpenGameBar();
    if (res.success && on_change_) on_change_("OpenGameBar");
    return {res.success, res.reason};
  }
  rpc_port::implgaming::TizenEntityStatus SetGameBarGenre(
      rpc_port::implgaming::TizenEntityGameBarGenre) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus AddBookmark(
      rpc_port::implgaming::TizenEntityGame) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }
  rpc_port::implgaming::TizenEntityStatus RemoveBookmark(
      rpc_port::implgaming::TizenEntityGame) override {
    return {false, "Handled by org.tizen.dali.gaming.service"};
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class GamingFgFactory final : public rpc_port::implgaming::stub::
                                  TizenActionGaming::ServiceBase::Factory {
 public:
  explicit GamingFgFactory(
      GamingModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implgaming::stub::TizenActionGaming::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<GamingFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace gaming_domain
