#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplGaming.h"
#include "model/gaming_model.h"
#include "provider/gaming_fg_provider.h"

namespace gaming_domain {

class GamingBgActionService final
    : public rpc_port::implgaming::stub::TizenActionGaming::ServiceBase {
 public:
  GamingBgActionService(std::string sender, std::string instance,
                        GamingModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : rpc_port::implgaming::stub::TizenActionGaming::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implgaming::TizenEntityStatus CheckGameBarGenreEnable(
      rpc_port::implgaming::TizenEntityGameBarGenreEnabled& result) override {
    result.SetEnabled(model_.IsGenreEnabled());
    model_.RecordAction("Gaming_CheckGameBarGenreEnable",
                        model_.IsGenreEnabled() ? "enabled" : "disabled");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus CloseGameBar() override {
    return {false, "Handled by org.tizen.dali.gaming"};
  }

  rpc_port::implgaming::TizenEntityStatus GetBookmarks(
      std::vector<rpc_port::implgaming::TizenEntityGame>& result) override {
    result.clear();
    for (const auto& g : model_.GetBookmarks()) {
      result.push_back(ToEntityGame(g));
    }
    model_.RecordAction("Gaming_GetBookmarks",
                        std::to_string(result.size()) + " bookmarks");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetConnectedConsoles(
      std::vector<rpc_port::implgaming::TizenEntityBroadcastSource>& result)
      override {
    result.clear();
    for (const auto& c : model_.GetConnectedConsoles()) {
      rpc_port::implgaming::TizenEntityBroadcastSource src;
      src.SetSourceType(c.source_type);
      src.SetDetectedName(c.detected_name);
      src.SetIsCurrent(c.is_current);
      result.push_back(std::move(src));
    }
    model_.RecordAction("Gaming_GetConnectedConsoles",
                        std::to_string(result.size()) + " consoles");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetGameBarGenre(
      std::optional<rpc_port::implgaming::TizenEntityGameBarGenre>& result)
      override {
    rpc_port::implgaming::TizenEntityGameBarGenre g;
    g.SetValue(model_.CurrentGenre());
    result = g;
    model_.RecordAction("Gaming_GetGameBarGenre", model_.CurrentGenre());
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetGameBarGenreOptions(
      std::vector<rpc_port::implgaming::TizenEntityGameBarGenre>& result)
      override {
    result.clear();
    for (const auto& opt : model_.GenreOptions()) {
      rpc_port::implgaming::TizenEntityGameBarGenre g;
      g.SetValue(opt);
      result.push_back(std::move(g));
    }
    model_.RecordAction("Gaming_GetGameBarGenreOptions",
                        std::to_string(result.size()) + " options");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetLastPlayed(
      std::optional<rpc_port::implgaming::TizenEntityGame>& result) override {
    const auto last = model_.GetLastPlayed();
    if (!last.has_value()) {
      result.reset();
    } else {
      result = ToEntityGame(*last);
    }
    model_.RecordAction("Gaming_GetLastPlayed", last ? last->name : "none");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetRecentlyPlayed(
      std::vector<rpc_port::implgaming::TizenEntityGame>& result) override {
    result.clear();
    for (const auto& g : model_.GetRecentlyPlayed()) {
      result.push_back(ToEntityGame(g));
    }
    model_.RecordAction("Gaming_GetRecentlyPlayed",
                        std::to_string(result.size()) + " games");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus GetSubscriptions(
      std::vector<rpc_port::implgaming::TizenEntitySubscription>& result)
      override {
    result.clear();
    for (const auto& sub : model_.GetSubscriptions()) {
      rpc_port::implgaming::TizenEntitySubscription es;
      es.SetId(sub.id);
      es.SetState(sub.state);
      es.SetPlanId(sub.plan_id);
      es.SetPlanName(sub.plan_name);
      es.SetAutoRenew(sub.auto_renew);
      es.SetPrice(sub.price);
      es.SetCurrency(sub.currency);
      es.SetBillingPeriod(sub.billing_period);
      result.push_back(std::move(es));
    }
    model_.RecordAction("Gaming_GetSubscriptions",
                        std::to_string(result.size()) + " plans");
    return {true, ""};
  }

  rpc_port::implgaming::TizenEntityStatus Launch(
      rpc_port::implgaming::TizenEntityGame,
      std::optional<std::string>) override {
    return {false, "Handled by org.tizen.dali.gaming"};
  }

  rpc_port::implgaming::TizenEntityStatus OpenGameBar() override {
    return {false, "Handled by org.tizen.dali.gaming"};
  }

  rpc_port::implgaming::TizenEntityStatus SetGameBarGenre(
      rpc_port::implgaming::TizenEntityGameBarGenre genre) override {
    const auto res = model_.SetGameBarGenre(genre.GetValue());
    if (res.success && on_change_) on_change_("SetGenre:" + genre.GetValue());
    return {res.success, res.reason};
  }

  rpc_port::implgaming::TizenEntityStatus AddBookmark(
      rpc_port::implgaming::TizenEntityGame game) override {
    const auto res =
        model_.AddBookmark(game.GetId().value_or(""), game.GetName());
    if (res.success && on_change_) on_change_("AddBookmark:" + game.GetName());
    return {res.success, res.reason};
  }

  rpc_port::implgaming::TizenEntityStatus RemoveBookmark(
      rpc_port::implgaming::TizenEntityGame game) override {
    const auto res =
        model_.RemoveBookmark(game.GetId().value_or(""), game.GetName());
    if (res.success && on_change_) {
      on_change_("RemoveBookmark:" + game.GetName());
    }
    return {res.success, res.reason};
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class GamingBgFactory final : public rpc_port::implgaming::stub::
                                  TizenActionGaming::ServiceBase::Factory {
 public:
  explicit GamingBgFactory(
      GamingModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implgaming::stub::TizenActionGaming::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<GamingBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  GamingModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace gaming_domain
