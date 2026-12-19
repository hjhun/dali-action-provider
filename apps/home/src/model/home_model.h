#pragma once

#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace home_domain {

struct HomeWidget {
  std::string page;
  std::string title;
  std::string subtitle;
  std::string badge;
  unsigned int accent_hex = 0x2563EB;
};

struct OpResult {
  bool success = false;
  std::string reason;
};

class HomeModel {
 public:
  explicit HomeModel(action_common::StateStore& store);

  bool EnsureSeeded();

  std::string GetCurrentPage() const;
  OpResult SwitchPage(const std::string& page);
  std::vector<std::string> Pages() const;
  std::vector<HomeWidget> WidgetsForPage(const std::string& page) const;

  bool RecordAction(const std::string& action, const std::string& summary);
  std::string LastAction() const;
  int ActionCount() const;

 private:
  action_common::StateStore& store_;
};

}  // namespace home_domain
