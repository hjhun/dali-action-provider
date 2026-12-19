#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplArt.h"
#include "model/art_model.h"

namespace art_domain {

inline rpc_port::implart::TizenEntityArtwork ToTidlArtwork(
    const ArtworkItem& a) {
  rpc_port::implart::TizenEntityArtwork out;
  out.SetId(a.id);
  out.SetTitle(a.title);
  if (!a.artist.empty()) out.SetArtist(a.artist);
  if (a.year > 0) out.SetYear(a.year);
  if (!a.collection.empty()) out.SetCollection(a.collection);
  if (!a.medium.empty()) out.SetMedium(a.medium);
  if (!a.image_url.empty()) out.SetImageUrl(a.image_url);
  if (!a.music_prompt.empty()) out.SetMusicPrompt(a.music_prompt);
  if (!a.music_prompt_lang.empty())
    out.SetMusicPromptLanguage(a.music_prompt_lang);
  if (!a.description.empty()) out.SetDescription(a.description);
  return out;
}

inline ArtworkItem FromTidlArtwork(
    const rpc_port::implart::TizenEntityArtwork& in) {
  ArtworkItem a;
  if (in.GetId().has_value()) a.id = *in.GetId();
  a.title = in.GetTitle();
  if (in.GetArtist().has_value()) a.artist = *in.GetArtist();
  if (in.GetYear().has_value()) a.year = *in.GetYear();
  if (in.GetCollection().has_value()) a.collection = *in.GetCollection();
  if (in.GetMedium().has_value()) a.medium = *in.GetMedium();
  if (in.GetImageUrl().has_value()) a.image_url = *in.GetImageUrl();
  if (in.GetMusicPrompt().has_value()) a.music_prompt = *in.GetMusicPrompt();
  if (in.GetMusicPromptLanguage().has_value())
    a.music_prompt_lang = *in.GetMusicPromptLanguage();
  if (in.GetDescription().has_value()) a.description = *in.GetDescription();
  return a;
}

class ArtFgActionService final
    : public rpc_port::implart::stub::TizenActionArt::ServiceBase {
 public:
  ArtFgActionService(std::string sender, std::string instance, ArtModel& model,
                     std::function<void(const std::string&)> on_change = {})
      : rpc_port::implart::stub::TizenActionArt::ServiceBase(
            std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implart::TizenEntityStatus GetCurrent(
      std::optional<rpc_port::implart::TizenEntityArtwork>& result) override {
    const auto cur = model_.GetCurrent();
    if (cur.has_value()) {
      result = ToTidlArtwork(*cur);
    } else {
      result.reset();
    }
    model_.RecordAction("GetCurrent", cur ? cur->title : "none");
    if (on_change_) on_change_("GetCurrent");
    return {true, ""};
  }

  rpc_port::implart::TizenEntityStatus Show(
      std::optional<rpc_port::implart::TizenEntityArtwork> artwork) override {
    std::optional<ArtworkItem> item;
    if (artwork.has_value()) item = FromTidlArtwork(*artwork);
    const auto res = model_.Show(item);
    if (on_change_) on_change_("Show");
    return {res.success, res.reason};
  }

  rpc_port::implart::TizenEntityStatus ShowCustom(
      std::string filePath) override {
    const auto res = model_.ShowCustom(filePath);
    if (on_change_) on_change_("ShowCustom");
    return {res.success, res.reason};
  }

  rpc_port::implart::TizenEntityStatus GetFavorites(
      std::vector<rpc_port::implart::TizenEntityArtwork>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }

  rpc_port::implart::TizenEntityStatus AddToFavorites(
      rpc_port::implart::TizenEntityArtwork /*artwork*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }

  rpc_port::implart::TizenEntityStatus RemoveFromFavorites(
      rpc_port::implart::TizenEntityArtwork /*artwork*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }

 private:
  ArtModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ArtFgFactory final
    : public rpc_port::implart::stub::TizenActionArt::ServiceBase::Factory {
 public:
  explicit ArtFgFactory(ArtModel& model,
                        std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implart::stub::TizenActionArt::ServiceBase>
  CreateService(std::string sender, std::string instance) override {
    return std::make_unique<ArtFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ArtModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace art_domain
