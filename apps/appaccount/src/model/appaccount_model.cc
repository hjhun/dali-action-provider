#include "model/appaccount_model.h"

#include <sqlite3.h>

namespace appaccount_domain {
namespace {

std::string ColText(sqlite3_stmt* stmt, int col) {
  const auto* s = sqlite3_column_text(stmt, col);
  return s ? reinterpret_cast<const char*>(s) : "";
}

AppProfile RowToProfile(sqlite3_stmt* stmt) {
  AppProfile p;
  p.name = ColText(stmt, 0);
  p.image_url = ColText(stmt, 1);
  p.rating_system = ColText(stmt, 2);
  p.max_rating = ColText(stmt, 3);
  p.is_current = sqlite3_column_int(stmt, 4) != 0;
  return p;
}

SubscriptionPlan RowToPlan(sqlite3_stmt* stmt) {
  SubscriptionPlan p;
  p.id = ColText(stmt, 0);
  p.name = ColText(stmt, 1);
  p.billing_period = ColText(stmt, 2);
  p.price = sqlite3_column_double(stmt, 3);
  p.currency = ColText(stmt, 4);
  p.has_ads = sqlite3_column_int(stmt, 5) != 0;
  p.trial_period = ColText(stmt, 6);
  if (sqlite3_column_int(stmt, 7) != 0) {
    SubscriptionPromotion promo;
    promo.price = sqlite3_column_double(stmt, 8);
    promo.ends_on = ColText(stmt, 9);
    promo.duration = ColText(stmt, 10);
    promo.description = ColText(stmt, 11);
    p.promotion = std::move(promo);
  }
  return p;
}

}  // namespace

AppaccountModel::AppaccountModel(action_common::StateStore& store)
    : store_(store) {}

bool AppaccountModel::InitTables() {
  return store_.Exec(
      "CREATE TABLE IF NOT EXISTS app_profiles ("
      "  name TEXT PRIMARY KEY,"
      "  image_url TEXT,"
      "  rating_system TEXT,"
      "  max_rating TEXT,"
      "  is_current INTEGER NOT NULL DEFAULT 0,"
      "  sort_order INTEGER NOT NULL DEFAULT 0"
      ");"
      "CREATE TABLE IF NOT EXISTS subscription_plans ("
      "  id TEXT PRIMARY KEY,"
      "  name TEXT NOT NULL,"
      "  billing_period TEXT NOT NULL,"
      "  price REAL NOT NULL,"
      "  currency TEXT NOT NULL,"
      "  has_ads INTEGER NOT NULL DEFAULT 0,"
      "  trial_period TEXT,"
      "  has_promo INTEGER NOT NULL DEFAULT 0,"
      "  promo_price REAL DEFAULT 0,"
      "  promo_ends_on TEXT,"
      "  promo_duration TEXT,"
      "  promo_description TEXT,"
      "  sort_order INTEGER NOT NULL DEFAULT 0"
      ");");
}

bool AppaccountModel::InsertProfile(const AppProfile& p) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT OR REPLACE INTO app_profiles "
      "(name, image_url, rating_system, max_rating, is_current, sort_order) "
      "VALUES (?, ?, ?, ?, ?, (SELECT COALESCE(MAX(sort_order), -1) + 1 FROM "
      "app_profiles));";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, p.name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, p.image_url.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, p.rating_system.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, p.max_rating.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 5, p.is_current ? 1 : 0);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool AppaccountModel::InsertPlan(const SubscriptionPlan& p) {
  sqlite3* db = store_.Handle();
  if (!db) return false;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "INSERT OR REPLACE INTO subscription_plans "
      "(id, name, billing_period, price, currency, has_ads, trial_period, "
      " has_promo, promo_price, promo_ends_on, promo_duration, "
      "promo_description, sort_order) "
      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
      " (SELECT COALESCE(MAX(sort_order), -1) + 1 FROM subscription_plans));";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return false;
  sqlite3_bind_text(stmt, 1, p.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, p.name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, p.billing_period.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_double(stmt, 4, p.price);
  sqlite3_bind_text(stmt, 5, p.currency.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 6, p.has_ads ? 1 : 0);
  sqlite3_bind_text(stmt, 7, p.trial_period.c_str(), -1, SQLITE_TRANSIENT);
  if (p.promotion.has_value()) {
    sqlite3_bind_int(stmt, 8, 1);
    sqlite3_bind_double(stmt, 9, p.promotion->price);
    sqlite3_bind_text(stmt, 10, p.promotion->ends_on.c_str(), -1,
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 11, p.promotion->duration.c_str(), -1,
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 12, p.promotion->description.c_str(), -1,
                      SQLITE_TRANSIENT);
  } else {
    sqlite3_bind_int(stmt, 8, 0);
    sqlite3_bind_double(stmt, 9, 0.0);
    sqlite3_bind_text(stmt, 10, "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 11, "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 12, "", -1, SQLITE_TRANSIENT);
  }
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

bool AppaccountModel::EnsureSeeded() {
  if (!store_.IsOpen()) return false;
  return store_.RunInTransaction([this](action_common::StateStore&) {
    if (!InitTables()) return false;
    if (store_.GetValue("appaccount.seeded").has_value()) return true;

    const std::vector<AppProfile> profiles = {
        {"Alex", "https://cdn.samsung.local/avatars/alex.png", "MPAA", "R",
         true},
        {"Sarah", "https://cdn.samsung.local/avatars/sarah.png", "MPAA",
         "PG-13", false},
        {"Kids", "https://cdn.samsung.local/avatars/kids.png", "TV", "TV-Y7",
         false},
        {"Guest", "https://cdn.samsung.local/avatars/guest.png", "MPAA", "PG",
         false},
    };
    for (const auto& p : profiles) {
      if (!InsertProfile(p)) return false;
    }

    const std::vector<SubscriptionPlan> plans = {
        {"plan-basic", "Basic with Ads", "monthly", 6.99, "USD", true, "7d",
         std::nullopt},
        {"plan-standard", "Standard HD", "monthly", 14.99, "USD", false, "14d",
         std::nullopt},
        {"plan-premium", "Premium 4K HDR", "monthly", 19.99, "USD", false,
         "30d",
         SubscriptionPromotion{15.99, "2027-03-31", "3 months",
                               "Samsung TV Launch Offer"}},
        {"plan-family", "Family Annual 4K", "yearly", 179.99, "USD", false,
         "30d",
         SubscriptionPromotion{149.99, "2027-01-31", "1 year",
                               "Save 16% on annual billing"}},
    };
    for (const auto& pl : plans) {
      if (!InsertPlan(pl)) return false;
    }

    if (!store_.SetValue("appaccount.signed_in", "1")) return false;
    if (!store_.SetValue("appaccount.active_plan_id", "plan-premium"))
      return false;
    if (!store_.SetValue("appaccount.seeded", "1")) return false;
    if (!store_.SetValue("appaccount.last_action", "Ready")) return false;
    if (!store_.SetValue("appaccount.action_count", "0")) return false;
    return true;
  });
}

std::vector<AppProfile> AppaccountModel::GetProfiles() const {
  std::vector<AppProfile> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT name, image_url, rating_system, max_rating, is_current "
      "FROM app_profiles ORDER BY sort_order, name;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    items.push_back(RowToProfile(stmt));
  }
  sqlite3_finalize(stmt);
  return items;
}

std::optional<AppProfile> AppaccountModel::GetCurrentProfile() const {
  for (const auto& p : GetProfiles()) {
    if (p.is_current) return p;
  }
  return std::nullopt;
}

OpResult AppaccountModel::SwitchProfile(const std::string& name) {
  if (name.empty()) {
    return {false, "invalid: profile name must not be empty"};
  }
  const auto profiles = GetProfiles();
  bool found = false;
  bool already = false;
  for (const auto& p : profiles) {
    if (p.name == name) {
      found = true;
      already = p.is_current;
      break;
    }
  }
  if (!found) {
    return {false, "unavailable: profile '" + name + "' not found"};
  }
  if (already) {
    return {true, "noop: already on profile '" + name + "'"};
  }
  const bool ok =
      store_.RunInTransaction([this, &name](action_common::StateStore&) {
        sqlite3* db = store_.Handle();
        if (!db) return false;
        if (!store_.Exec("UPDATE app_profiles SET is_current = 0;"))
          return false;
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "UPDATE app_profiles SET is_current = 1 WHERE name = ?;";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
          return false;
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        const bool updated = sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        return updated;
      });
  return ok ? OpResult{true, ""} : OpResult{false, "unavailable: db error"};
}

std::vector<SubscriptionPlan> AppaccountModel::GetSubscriptionPlans() const {
  std::vector<SubscriptionPlan> items;
  sqlite3* db = store_.Handle();
  if (!db) return items;
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT id, name, billing_period, price, currency, has_ads, "
      "trial_period, "
      " has_promo, promo_price, promo_ends_on, promo_duration, "
      "promo_description "
      "FROM subscription_plans ORDER BY sort_order, id;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
    return items;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    items.push_back(RowToPlan(stmt));
  }
  sqlite3_finalize(stmt);
  return items;
}

OpResult AppaccountModel::SelectPlan(const std::string& plan_id) {
  const auto plans = GetSubscriptionPlans();
  bool found = false;
  for (const auto& pl : plans) {
    if (pl.id == plan_id) {
      found = true;
      break;
    }
  }
  if (!found) {
    return {false, "unavailable: plan '" + plan_id + "' not found"};
  }
  return store_.SetValue("appaccount.active_plan_id", plan_id)
             ? OpResult{true, ""}
             : OpResult{false, "unavailable: db error"};
}

OpResult AppaccountModel::SetSignedIn(bool signed_in) {
  return store_.SetValue("appaccount.signed_in", signed_in ? "1" : "0")
             ? OpResult{true, ""}
             : OpResult{false, "unavailable: db error"};
}

AppAccountInfo AppaccountModel::GetAccount() const {
  AppAccountInfo info;
  info.signed_in = store_.GetValue("appaccount.signed_in").value_or("1") == "1";
  if (!info.signed_in) {
    return info;
  }
  info.current_profile = GetCurrentProfile();
  const std::string active_id =
      store_.GetValue("appaccount.active_plan_id").value_or("plan-premium");
  for (const auto& pl : GetSubscriptionPlans()) {
    if (pl.id == active_id) {
      SubscriptionInfo sub;
      sub.state = "active";
      sub.plan_id = pl.id;
      sub.plan_name = pl.name;
      sub.has_ads = pl.has_ads;
      sub.started_on = "2026-11-01";
      sub.expires_on =
          pl.billing_period == "yearly" ? "2027-11-01" : "2027-01-01";
      sub.auto_renew = true;
      sub.price = pl.price;
      sub.currency = pl.currency;
      sub.billing_period = pl.billing_period;
      sub.promotion = pl.promotion;
      info.subscription = std::move(sub);
      break;
    }
  }
  return info;
}

bool AppaccountModel::RecordAction(const std::string& action,
                                   const std::string& summary) {
  return store_.RunInTransaction(
      [this, &action, &summary](action_common::StateStore&) {
        const std::string entry =
            summary.empty() ? action : (action + ": " + summary);
        if (!store_.SetValue("appaccount.last_action", entry)) return false;
        return store_.SetValue("appaccount.action_count",
                               std::to_string(ActionCount() + 1));
      });
}

std::string AppaccountModel::LastAction() const {
  return store_.GetValue("appaccount.last_action").value_or("Ready");
}

int AppaccountModel::ActionCount() const {
  const auto val = store_.GetValue("appaccount.action_count");
  if (!val.has_value()) return 0;
  try {
    return std::stoi(*val);
  } catch (...) {
    return 0;
  }
}

}  // namespace appaccount_domain
