// LE REFUS DU STORAGE : quand le client le dit d'avance, et ce qu'il dit.

#include "items/storage_refusal.h"

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/item_trade_rules.h"

using moonclient::StorageRefusalOf;
using ro::vfs::ItemTradeRules;

namespace {

constexpr std::uint8_t kPlayerGroup = 0;
constexpr std::uint8_t kAdminGroup = 100;

[[nodiscard]] ItemTradeRules QuestBound() {
  ItemTradeRules rules;
  rules.no_drop = true;
  rules.no_trade = true;
  rules.no_cart = true;
  rules.no_storage = true;
  rules.no_guild_storage = true;
  rules.no_mail = true;
  rules.no_auction = true;
  return rules;
}

}  // namespace

TEST_CASE("un objet sans règle part au storage", "[app][storage_refusal]") {
  CHECK_FALSE(StorageRefusalOf(nullptr, kPlayerGroup, "Potion").has_value());
}

TEST_CASE("un objet de quête se refuse en disant comment s'en séparer", "[app][storage_refusal]") {
  const ItemTradeRules rules = QuestBound();
  const auto said = StorageRefusalOf(&rules, kPlayerGroup, "Rgan Transformation Scroll");
  REQUIRE(said.has_value());
  CHECK(said->starts_with("Rgan Transformation Scroll est un item de quête"));
  CHECK(said->find("vendu à un PNJ") != std::string::npos);
}

TEST_CASE("un objet de quête invendable ne propose pas la vente", "[app][storage_refusal]") {
  ItemTradeRules rules = QuestBound();
  rules.no_sell = true;
  const auto said = StorageRefusalOf(&rules, kPlayerGroup, "Ice Magic Stone Box 2");
  REQUIRE(said.has_value());
  CHECK(said->find("PNJ") == std::string::npos);
}

TEST_CASE("un objet interdit aux deux coffres se refuse simplement", "[app][storage_refusal]") {
  ItemTradeRules rules;
  rules.no_storage = true;
  rules.no_guild_storage = true;
  const auto said = StorageRefusalOf(&rules, kPlayerGroup, "Clé");
  REQUIRE(said.has_value());
  CHECK(*said == "Clé ne peut pas être déposé au storage.");
}

TEST_CASE("un objet interdit à un seul coffre part, le serveur jugera", "[app][storage_refusal]") {
  ItemTradeRules rules;
  rules.no_storage = true;
  CHECK_FALSE(StorageRefusalOf(&rules, kPlayerGroup, "Clé").has_value());
}

TEST_CASE("le niveau de groupe qui passe outre n'est pas refusé", "[app][storage_refusal]") {
  const ItemTradeRules rules = QuestBound();
  CHECK_FALSE(StorageRefusalOf(&rules, kAdminGroup, "Rgan Transformation Scroll").has_value());
}
