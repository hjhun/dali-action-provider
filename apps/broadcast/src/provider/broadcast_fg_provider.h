#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplBroadcast.h"
#include "model/broadcast_model.h"

namespace broadcast_domain {

class BroadcastFgActionService final : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase {
 public:
  BroadcastFgActionService(std::string sender, std::string instance,
                          BroadcastModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implbroadcast::TizenEntityStatus AddChannelToFavoriteList(rpc_port::implbroadcast::TizenEntityChannel /*Channel*/, rpc_port::implbroadcast::TizenEntityFavoriteList /*FavoriteList*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus AddReservation(rpc_port::implbroadcast::TizenEntityReservation /*reservation*/, std::optional<rpc_port::implbroadcast::TizenEntityReservation>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus CancelReservation(rpc_port::implbroadcast::TizenEntityReservation /*reservation*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus CheckChannelInFavoriteList(rpc_port::implbroadcast::TizenEntityChannel /*Channel*/, rpc_port::implbroadcast::TizenEntityFavoriteList /*FavoriteList*/, std::optional<rpc_port::implbroadcast::TizenEntityFavoriteList>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus ControlPvr(rpc_port::implbroadcast::TizenEntityPvrCommand /*pvrCommand*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus DeleteChannels(std::vector<rpc_port::implbroadcast::TizenEntityChannel> /*channels*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus DeletePvrRecording(rpc_port::implbroadcast::TizenEntityRecording /*recording*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetChannelsFromFavoriteList(rpc_port::implbroadcast::TizenEntityFavoriteList /*favoriteList*/, std::vector<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentChannel(std::optional<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentProgram(std::optional<rpc_port::implbroadcast::TizenEntityProgram>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentSourceInfo(std::optional<rpc_port::implbroadcast::TizenEntityBroadcastSource>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetDeletedChannels(std::vector<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetFavoriteLists(std::vector<rpc_port::implbroadcast::TizenEntityFavoriteList>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetPvrRecordings(std::vector<rpc_port::implbroadcast::TizenEntityRecording>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetReservations(std::vector<rpc_port::implbroadcast::TizenEntityReservation>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetSourceInfo(std::vector<rpc_port::implbroadcast::TizenEntityBroadcastSource>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus LowerChannel(std::optional<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus PlayPvrRecording(rpc_port::implbroadcast::TizenEntityRecording /*recording*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RaiseChannel(std::optional<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RemoveChannelFromFavoriteList(rpc_port::implbroadcast::TizenEntityChannel /*Channel*/, rpc_port::implbroadcast::TizenEntityFavoriteList /*FavoriteList*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RestoreAllDeletedChannels() override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RestoreDeletedChannels(std::vector<rpc_port::implbroadcast::TizenEntityChannel> /*channels*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus SetSource(rpc_port::implbroadcast::TizenEntityBroadcastSource /*broadcastSource*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StartPvrRecording(rpc_port::implbroadcast::TizenEntityChannel /*channel*/, std::optional<rpc_port::implbroadcast::TizenEntityRecording>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StartPvrTimeshift(rpc_port::implbroadcast::TizenEntityChannel /*channel*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StopPvrRecording(rpc_port::implbroadcast::TizenEntityChannel /*channel*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StopPvrTimeshift(rpc_port::implbroadcast::TizenEntityChannel /*channel*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus TuneChannel(rpc_port::implbroadcast::TizenEntityChannel /*channel*/, std::optional<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus TunePreviousChannel(std::optional<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetPrograms(rpc_port::implbroadcast::TizenEntityProgramQuery /*programQuery*/, std::vector<rpc_port::implbroadcast::TizenEntityProgram>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus SearchChannels(rpc_port::implbroadcast::TizenEntityChannelQuery /*channelQuery*/, std::vector<rpc_port::implbroadcast::TizenEntityChannel>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BroadcastFgFactory final : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase::Factory {
 public:
  explicit BroadcastFgFactory(BroadcastModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<BroadcastFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace broadcast_domain
