#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ImplArt.h"
#include "model/art_model.h"

namespace art_domain {

class ArtFgActionService final : public rpc_port::implart::stub::TizenActionArt::ServiceBase {
 public:
  ArtFgActionService(std::string sender, std::string instance,
                          ArtModel& model,
                          std::function<void(const std::string&)> on_change = {})
      : rpc_port::implart::stub::TizenActionArt::ServiceBase(std::move(sender), std::move(instance)),
        model_(model),
        on_change_(std::move(on_change)) {}

  void OnCreate() override {}
  void OnTerminate() override {}

  rpc_port::implart::TizenEntityStatus GetCurrent(std::optional<rpc_port::implart::TizenEntityArtwork>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }
  rpc_port::implart::TizenEntityStatus Show(std::optional<rpc_port::implart::TizenEntityArtwork> /*artwork*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }
  rpc_port::implart::TizenEntityStatus ShowCustom(std::string /*filePath*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }
  rpc_port::implart::TizenEntityStatus GetFavorites(std::vector<rpc_port::implart::TizenEntityArtwork>& /*result*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }
  rpc_port::implart::TizenEntityStatus AddToFavorites(rpc_port::implart::TizenEntityArtwork /*artwork*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }
  rpc_port::implart::TizenEntityStatus RemoveFromFavorites(rpc_port::implart::TizenEntityArtwork /*artwork*/) override {
    return {false, "Handled by org.tizen.dali.art.service"};
  }

 private:
  ArtModel& model_;
  std::function<void(const std::string&)> on_change_;
};

class ArtFgFactory final : public rpc_port::implart::stub::TizenActionArt::ServiceBase::Factory {
 public:
  explicit ArtFgFactory(ArtModel& model,
                              std::function<void(const std::string&)> on_change = {})
      : model_(model), on_change_(std::move(on_change)) {}

  std::unique_ptr<rpc_port::implart::stub::TizenActionArt::ServiceBase> CreateService(
      std::string sender, std::string instance) override {
    return std::make_unique<ArtFgActionService>(
        std::move(sender), std::move(instance), model_, on_change_);
  }

 private:
  ArtModel& model_;
  std::function<void(const std::string&)> on_change_;
};

}  // namespace art_domain
