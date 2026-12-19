#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplBroadcast.h"
#include "model/broadcast_model.h"

namespace broadcast_domain {

inline rpc_port::implbroadcast::TizenEntityChannel ToTidlChannel(
    const ChannelItem& c) {
  rpc_port::implbroadcast::TizenEntityChannel out;
  out.SetId(std::to_string(c.major) + "-" + std::to_string(c.minor));
  out.SetMajor(c.major);
  out.SetMinor(c.minor);
  out.SetName(c.name);
  out.SetServiceId(c.service_id);
  out.SetServiceProvider(c.service_provider);
  out.SetChannelSourceId(c.channel_source_id);
  return out;
}

inline ChannelItem FromTidlChannel(
    const rpc_port::implbroadcast::TizenEntityChannel& c) {
  ChannelItem out;
  out.major = c.GetMajor().value_or(0);
  out.minor = c.GetMinor().value_or(0);
  out.name = c.GetName().value_or("");
  out.service_id = c.GetServiceId().value_or("");
  out.service_provider = c.GetServiceProvider().value_or("");
  out.channel_source_id = c.GetChannelSourceId().value_or(1);
  return out;
}

inline rpc_port::implbroadcast::TizenEntityBroadcastSource ToTidlSource(
    const BroadcastSourceItem& s) {
  rpc_port::implbroadcast::TizenEntityBroadcastSource out;
  out.SetSourceType(s.source_type);
  out.SetDetectedName(s.detected_name);
  out.SetIsCurrent(s.is_current);
  return out;
}

inline rpc_port::implbroadcast::TizenEntityProgram ToTidlProgram(
    const ProgramItem& p) {
  rpc_port::implbroadcast::TizenEntityProgram out;
  out.SetTitle(p.title);
  rpc_port::implbroadcast::TizenEntityChannel ch;
  ch.SetMajor(p.channel_major);
  ch.SetMinor(p.channel_minor);
  ch.SetName(p.channel_name);
  out.SetChannel(ch);
  out.SetStartTime(p.start_time);
  out.SetEndTime(p.end_time);
  if (!p.genre.empty()) out.SetGenre(p.genre);
  if (!p.age_rating.empty()) out.SetAgeRating(p.age_rating);
  if (!p.description.empty()) out.SetDescription(p.description);
  out.SetIsLive(p.is_live);
  return out;
}

inline rpc_port::implbroadcast::TizenEntityRecording ToTidlRecording(
    const RecordingItem& r) {
  rpc_port::implbroadcast::TizenEntityRecording out;
  out.SetPath(r.path);
  out.SetChannelName(r.channel_name);
  out.SetProgramName(r.program_name);
  out.SetSize(r.size_mb);
  out.SetDuration(r.duration_sec);
  out.SetStartTime(r.start_time);
  return out;
}

inline rpc_port::implbroadcast::TizenEntityReservation ToTidlReservation(
    const ReservationItem& r) {
  rpc_port::implbroadcast::TizenEntityReservation out;
  out.SetId(r.id);
  out.SetChannel(ToTidlChannel(r.channel));
  out.SetStartTime(r.start_time);
  if (!r.end_time.empty()) out.SetEndTime(r.end_time);
  if (!r.repeat.empty()) out.SetRepeat(r.repeat);
  out.SetKind(r.kind);
  return out;
}

class BroadcastFgActionService final
    : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase {
 public:
  BroadcastFgActionService(
      std::string sender, std::string instance, BroadcastModel& model,
      std::function<void(const std::string&)> on_change = {})
      : rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  // BG stubs (handled by org.tizen.dali.broadcast.service)
  rpc_port::implbroadcast::TizenEntityStatus AddChannelToFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel,
      rpc_port::implbroadcast::TizenEntityFavoriteList) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus AddReservation(
      rpc_port::implbroadcast::TizenEntityReservation,
      std::optional<rpc_port::implbroadcast::TizenEntityReservation>&)
      override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus CancelReservation(
      rpc_port::implbroadcast::TizenEntityReservation) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus CheckChannelInFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel,
      rpc_port::implbroadcast::TizenEntityFavoriteList,
      std::optional<rpc_port::implbroadcast::TizenEntityFavoriteList>&)
      override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus DeleteChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus DeletePvrRecording(
      rpc_port::implbroadcast::TizenEntityRecording) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetChannelsFromFavoriteList(
      rpc_port::implbroadcast::TizenEntityFavoriteList,
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetCurrentSourceInfo(
      std::optional<rpc_port::implbroadcast::TizenEntityBroadcastSource>&)
      override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetDeletedChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetFavoriteLists(
      std::vector<rpc_port::implbroadcast::TizenEntityFavoriteList>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetPvrRecordings(
      std::vector<rpc_port::implbroadcast::TizenEntityRecording>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetReservations(
      std::vector<rpc_port::implbroadcast::TizenEntityReservation>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetSourceInfo(
      std::vector<rpc_port::implbroadcast::TizenEntityBroadcastSource>&)
      override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RemoveChannelFromFavoriteList(
      rpc_port::implbroadcast::TizenEntityChannel,
      rpc_port::implbroadcast::TizenEntityFavoriteList) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RestoreAllDeletedChannels()
      override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus RestoreDeletedChannels(
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus GetPrograms(
      rpc_port::implbroadcast::TizenEntityProgramQuery,
      std::vector<rpc_port::implbroadcast::TizenEntityProgram>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }
  rpc_port::implbroadcast::TizenEntityStatus SearchChannels(
      rpc_port::implbroadcast::TizenEntityChannelQuery,
      std::vector<rpc_port::implbroadcast::TizenEntityChannel>&) override {
    return {false, "Handled by org.tizen.dali.broadcast.service"};
  }

  // FG Actions (13)
  rpc_port::implbroadcast::TizenEntityStatus ControlPvr(
      rpc_port::implbroadcast::TizenEntityPvrCommand pvrCommand) override {
    const auto res =
        model_.ControlPvr(pvrCommand.GetOperation(), pvrCommand.GetOffset());
    if (on_change_) on_change_("ControlPvr");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetCurrentChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    const auto ch = model_.GetCurrentChannel();
    if (ch) result = ToTidlChannel(*ch);
    model_.RecordAction("GetCurrentChannel", ch ? ch->name : "none");
    if (on_change_) on_change_("GetCurrentChannel");
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus GetCurrentProgram(
      std::optional<rpc_port::implbroadcast::TizenEntityProgram>& result)
      override {
    const auto p = model_.GetCurrentProgram();
    if (p) result = ToTidlProgram(*p);
    model_.RecordAction("GetCurrentProgram", p ? p->title : "none");
    if (on_change_) on_change_("GetCurrentProgram");
    return {true, ""};
  }

  rpc_port::implbroadcast::TizenEntityStatus LowerChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    ChannelItem ch;
    const auto res = model_.LowerChannel(&ch);
    if (res.success) result = ToTidlChannel(ch);
    if (on_change_) on_change_("LowerChannel");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus PlayPvrRecording(
      rpc_port::implbroadcast::TizenEntityRecording recording) override {
    const auto res = model_.PlayPvrRecording(recording.GetPath());
    if (on_change_) on_change_("PlayPvrRecording");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus RaiseChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    ChannelItem ch;
    const auto res = model_.RaiseChannel(&ch);
    if (res.success) result = ToTidlChannel(ch);
    if (on_change_) on_change_("RaiseChannel");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus SetSource(
      rpc_port::implbroadcast::TizenEntityBroadcastSource broadcastSource)
      override {
    const auto res =
        model_.SetSource(broadcastSource.GetSourceType(),
                         broadcastSource.GetDetectedName().value_or(""));
    if (on_change_) on_change_("SetSource");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus StartPvrRecording(
      rpc_port::implbroadcast::TizenEntityChannel channel,
      std::optional<rpc_port::implbroadcast::TizenEntityRecording>& result)
      override {
    RecordingItem rec;
    const auto res = model_.StartPvrRecording(
        channel.GetMajor().value_or(0), channel.GetMinor().value_or(0),
        channel.GetName().value_or(""), &rec);
    if (res.success) result = ToTidlRecording(rec);
    if (on_change_) on_change_("StartPvrRecording");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus StartPvrTimeshift(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    const auto res = model_.StartPvrTimeshift();
    if (on_change_) on_change_("StartPvrTimeshift");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus StopPvrRecording(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    const auto res = model_.StopPvrRecording();
    if (on_change_) on_change_("StopPvrRecording");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus StopPvrTimeshift(
      rpc_port::implbroadcast::TizenEntityChannel) override {
    const auto res = model_.StopPvrTimeshift();
    if (on_change_) on_change_("StopPvrTimeshift");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus TuneChannel(
      rpc_port::implbroadcast::TizenEntityChannel channel,
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    ChannelItem ch;
    const auto res = model_.TuneChannel(channel.GetMajor().value_or(0),
                                        channel.GetMinor().value_or(0),
                                        channel.GetName().value_or(""), &ch);
    if (res.success) result = ToTidlChannel(ch);
    if (on_change_) on_change_("TuneChannel");
    return {res.success, res.reason};
  }

  rpc_port::implbroadcast::TizenEntityStatus TunePreviousChannel(
      std::optional<rpc_port::implbroadcast::TizenEntityChannel>& result)
      override {
    ChannelItem ch;
    const auto res = model_.TunePreviousChannel(&ch);
    if (res.success) result = ToTidlChannel(ch);
    if (on_change_) on_change_("TunePreviousChannel");
    return {res.success, res.reason};
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class BroadcastFgFactory final
    : public rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase::
          Factory {
 public:
  explicit BroadcastFgFactory(
      BroadcastModel& model,
      std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<
      rpc_port::implbroadcast::stub::TizenActionBroadcast::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<BroadcastFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  BroadcastModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace broadcast_domain
