#pragma once

#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace presentation_domain {

struct NudgeContentItem {
  std::string type;  // text, tip, action, image, link
  std::string value;
};

struct NudgeCard {
  int id = 0;
  std::string title;
  std::vector<NudgeContentItem> contents;
  std::string created_at;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

class PresentationModel {
 public:
  explicit PresentationModel(action_common::StateStore& store);

  bool EnsureSeeded();

  NudgeCard ActiveNudge() const;
  std::vector<NudgeCard> History(int limit = 8) const;
  OpResult ShowNudge(const std::string& title,
                     const std::vector<NudgeContentItem>& contents);

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  bool InitTables();
  static std::string SerializeContents(
      const std::vector<NudgeContentItem>& items);
  static std::vector<NudgeContentItem> ParseContents(const std::string& raw);

  action_common::StateStore& store_;
};

}  // namespace presentation_domain
