// LES GESTES QUE LE SERVEUR REFUSERA : quand le client le dit d'avance, et ce
// qu'il dit.

#include "items/item_move_refusal.h"

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/item_trade_rules.h"

using moonclient::ItemMove;
using moonclient::ItemMoveRefusalOf;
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

TEST_CASE("un objet sans règle part où l'on veut", "[app][item_move_refusal]") {
  for (const ItemMove move :
       {ItemMove::kStorage, ItemMove::kCart, ItemMove::kDrop, ItemMove::kTrade, ItemMove::kMail}) {
    CHECK_FALSE(ItemMoveRefusalOf(nullptr, move, kPlayerGroup, "Potion").has_value());
  }
}

TEST_CASE("un objet de quête se refuse partout, en disant comment s'en séparer",
          "[app][item_move_refusal]") {
  const ItemTradeRules rules = QuestBound();
  const auto stored = ItemMoveRefusalOf(&rules, ItemMove::kStorage, kPlayerGroup, "Rgan Scroll");
  REQUIRE(stored.has_value());
  CHECK(
      stored->starts_with("Rgan Scroll ne peut pas être déposé au storage. C'est un item de "
                          "quête"));
  CHECK(stored->find("vendu à un PNJ") != std::string::npos);
  const auto dropped = ItemMoveRefusalOf(&rules, ItemMove::kDrop, kPlayerGroup, "Rgan Scroll");
  REQUIRE(dropped.has_value());
  CHECK(dropped->starts_with("Rgan Scroll ne peut pas être jeté. C'est un item de quête"));
  CHECK(ItemMoveRefusalOf(&rules, ItemMove::kCart, kPlayerGroup, "Rgan Scroll").has_value());
  CHECK(ItemMoveRefusalOf(&rules, ItemMove::kTrade, kPlayerGroup, "Rgan Scroll").has_value());
  CHECK(ItemMoveRefusalOf(&rules, ItemMove::kMail, kPlayerGroup, "Rgan Scroll").has_value());
}

TEST_CASE("un objet de quête invendable ne propose pas la vente", "[app][item_move_refusal]") {
  ItemTradeRules rules = QuestBound();
  rules.no_sell = true;
  const auto said = ItemMoveRefusalOf(&rules, ItemMove::kStorage, kPlayerGroup, "Box");
  REQUIRE(said.has_value());
  CHECK(said->find("PNJ") == std::string::npos);
}

TEST_CASE("un objet interdit à un geste seul se refuse simplement", "[app][item_move_refusal]") {
  ItemTradeRules rules;
  rules.no_drop = true;
  const auto said = ItemMoveRefusalOf(&rules, ItemMove::kDrop, kPlayerGroup, "Clé");
  REQUIRE(said.has_value());
  CHECK(*said == "Clé ne peut pas être jeté.");
  CHECK_FALSE(ItemMoveRefusalOf(&rules, ItemMove::kCart, kPlayerGroup, "Clé").has_value());
}

TEST_CASE("un objet interdit à un seul coffre part, le serveur jugera",
          "[app][item_move_refusal]") {
  ItemTradeRules rules;
  rules.no_storage = true;
  CHECK_FALSE(ItemMoveRefusalOf(&rules, ItemMove::kStorage, kPlayerGroup, "Clé").has_value());
}

TEST_CASE("un objet échangeable avec le conjoint n'est pas retenu", "[app][item_move_refusal]") {
  ItemTradeRules rules;
  rules.no_trade = true;
  rules.trade_partner = true;
  CHECK_FALSE(ItemMoveRefusalOf(&rules, ItemMove::kTrade, kPlayerGroup, "Bague").has_value());
}

TEST_CASE("le niveau de groupe qui passe outre n'est pas refusé", "[app][item_move_refusal]") {
  const ItemTradeRules rules = QuestBound();
  CHECK_FALSE(ItemMoveRefusalOf(&rules, ItemMove::kDrop, kAdminGroup, "Rgan Scroll").has_value());
}
