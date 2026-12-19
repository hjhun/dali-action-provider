#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplBroadcast.h"
#include "model/broadcast_model.h"
#include "provider/broadcast_fg_provider.h"

namespace broadcast_domain {

class BroadcastBgActionService final
    : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase {
 public:
  BroadcastBgActionService(
      std::string sender, std::string instance, BroadcastModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  // BG Actions (18)
  rpc_port::implbroadcast::TizenEntityStatus AddChannelToFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel Channel,
      rpc_port::implbroadcast::TizenEntityFavoriteList FavoriteList) override {
    const auto res = model_.AddChannelToFavoriteList(
        FavoriteList.GetListId(), Channel.GetMajor().value_or(0),
        Channel.GetMinor().value_or(0), Channel.GetName().value_or(""));
    if (on_change_) on_change_("AddChannelToFavoriteList");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus AddReservation(
      rpc_port::implbroadcast::TizenEntityReservation reservation,
      std::optional<rpc_port::implbroadcast::TizenEntityReservation>& result)
      override {
    ReservationItem r;
    r.channel = FromTidlChannel(reservation.GetChannel());
    if (reservation.GetProgram())
      r.program_title = reservation.GetProgram()->GetTitle();
    r.start_time = reservation.GetStartTime();
    r.end_time = reservation.GetEndTime().value_or("");
    r.repeat = reservation.GetRepeat().value_or("once");
    r.kind = reservation.GetKind();
    ReservationItem saved;
    const auto res = model_.AddReservation(r, &saved);
    if (res.success) result = ToTidlReservation(saved);
    if (on_change_) on_change_("AddReservation");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus CancelReservation(
      rpc_port::implbroadcast::TizenEntityReservation reservation) override {
    const auto res = model_.CancelReservation(reservation.GetId().value_or(""));
    if (on_change_) on_change_("CancelReservation");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus CheckChannelInFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel Channel,
      rpc_port::implbroadcast::TizenEntityFavoriteList FavoriteList,
      std::optional<rpc_port::implbroadcast::TizenEntityFavoriteList>& result)
      override {
    const bool present = model_.IsChannelInFavoriteList(
        FavoriteList.GetListId(), Channel.GetMajor().value_or(0),
        Channel.GetMinor().value_or(0));
    if (present) result = FavoriteList;
    model_.RecordAction("CheckChannelInFavoriteList", present ? "yes" : "no");
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus DeleteChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel> channels)
      override {
    std::vector<ChannelItem> items;
    for (const auto& c : channels) items.push_back(FromTidlChannel(c));
    const auto res = model_.DeleteChannels(items);
    if (on_change_) on_change_("DeleteChannels");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus DeletePvrRecording(
      rpc_port::implbroadcast::TizenEntityRecording recording) override {
    const auto res = model_.DeletePvrRecording(recording.GetPath());
    if (on_change_) on_change_("DeletePvrRecording");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetChannelsFromFavoriteList(
      rpc_port::implbroadcast::TizenEntityFavoriteList favoriteList,
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    result.clear();
    for (const auto& c :
         model_.GetChannelsFromFavoriteList(favoriteList.GetListId())) {
      result.push_back(ToTidlChannel(c));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetCurrentSourceInfo(
      std::optional<rpc_port::implbroadcast::TizenEntityBroadcastSource>&
          result) override {
    if (const auto s = model_.GetCurrentSource()) result = ToTidlSource(*s);
    model_.RecordAction("GetCurrentSourceInfo", "ok");
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetDeletedChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    result.clear();
    for (const auto& c : model_.GetDeletedChannels()) {
      result.push_back(ToTidlChannel(c));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetFavoriteLists(
      std::vector<rpc_port::implbroadcast::TizenEntityFavoriteList>& result)
      override {
    result.clear();
    for (const auto& f : model_.GetFavoriteLists()) {
      rpc_port::implbroadcast::TizenEntityFavoriteList item;
      item.SetListId(f.list_id);
      item.SetName(f.name);
      item.SetChannelCount(f.channel_count);
      result.push_back(std::move(item));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetPvrRecordings(
      std::vector<rpc_port::implbroadcast::TizenEntityRecording>& result)
      override {
    result.clear();
    for (const auto& r : model_.GetPvrRecordings()) {
      result.push_back(ToTidlRecording(r));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetReservations(
      std::vector<rpc_port::implbroadcast::TizenEntityReservation>& result)
      override {
    result.clear();
    for (const auto& r : model_.GetReservations()) {
      result.push_back(ToTidlReservation(r));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetSourceInfo(
      std::vector<rpc_port::implbroadcast::TizenEntityBroadcastSource>& result)
      override {
    result.clear();
    for (const auto& s : model_.GetSources()) result.push_back(ToTidlSource(s));
    model_.RecordAction("GetSourceInfo",
                        std::to_string(result.size()) + " source(s)");
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus RemoveChannelFromFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel Channel,
      rpc_port::implbroadcast::TizenEntityFavoriteList FavoriteList) override {
    const auto res = model_.RemoveChannelFromFavoriteList(
        FavoriteList.GetListId(), Channel.GetMajor().value_or(0),
        Channel.GetMinor().value_or(0), Channel.GetName().value_or(""));
    if (on_change_) on_change_("RemoveChannelFromFavoriteList");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus RestoreAllDeletedChannels()
      override {
    const auto res = model_.RestoreAllDeletedChannels();
    if (on_change_) on_change_("RestoreAllDeletedChannels");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus RestoreDeletedChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel> channels)
      override {
    std::vector<ChannelItem> items;
    for (const auto& c : channels) items.push_back(FromTidlChannel(c));
    const auto res = model_.RestoreDeletedChannels(items);
    if (on_change_) on_change_("RestoreDeletedChannels");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetPrograms(
      rpc_port::implbroadcast::TizenEntityProgramQuery programQuery,
      std::vector<rpc_port::implbroadcast::TizenEntityProgram>& result)
      override {
    result.clear();
    std::optional<int> maj, min;
    std::string nm;
    if (programQuery.GetChannel()) {
      maj = programQuery.GetChannel()->GetMajor();
      min = programQuery.GetChannel()->GetMinor();
      nm = programQuery.GetChannel()->GetName().value_or("");
    }
    for (const auto& p : model_.GetPrograms(
             maj, min, nm, programQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlProgram(p));
    }
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus SearchChannels(
      rpc_port::implbroadcast::TizenEntityChannelQuery channelQuery,
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    result.clear();
    for (const auto& c : model_.SearchChannels(
             channelQuery.GetName(), std::nullopt, std::nullopt,
             channelQuery.GetLimit().value_or(20))) {
      result.push_back(ToTidlChannel(c));
    }
    return {true, ""};
  }

  // FG stubs
  rpc_port::implbroadcast::TizenEntityStatus ControlPvr(
      rpc_port::implbroadcast::TizenEntityPvrCommand) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentProgram(
      std::optional<rpc_port::implbroadcast::TizenEntityProgram>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus LowerChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus PlayPvrRecording(
      rpc_port::implbroadcast::TizenEntityRecording) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RaiseChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus SetSource(
      rpc_port::implbroadcast::TizenEntityBroadcastSource) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StartPvrRecording(
      rpc_port::implbroadcast::TizenEntityChannel,
      std::optional<rpc_port::implbroadcast::TizenEntityRecording>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StartPvrTimeshift(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StopPvrRecording(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus StopPvrTimeshift(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus TuneChannel(
      rpc_port::implbroadcast::TizenEntityChannel,
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }
  rpc_port::implbroadcast::TizenEntityStatus TunePreviousChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast"};
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BroadcastBgFactory final
    : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase::
          Factory {
 public:
  explicit BroadcastBgFactory(
      BroadcastModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<BroadcastBgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace broadcast_domain
