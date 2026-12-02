// LES GESTES QUE LE SERVEUR REFUSERA : quand le client le dit d'avance, et ce
// qu'il dit.

#include "items/item_move_refusal.h"

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/item_trade_rules.h"

using moonclient::ItemMove;
using moonclient::ItemMoveRefusalOf;
using moonclient::ItemTradeNoticeOf;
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

TEST_CASE("la fiche ne dit rien d'un objet sans interdiction", "[app][item_move_refusal]") {
  CHECK_FALSE(ItemTradeNoticeOf(nullptr, kPlayerGroup).has_value());
  const ItemTradeRules none;
  CHECK_FALSE(ItemTradeNoticeOf(&none, kPlayerGroup).has_value());
}

TEST_CASE("la fiche dit « Non échangeable » et détaille chaque geste", "[app][item_move_refusal]") {
  ItemTradeRules rules;
  rules.no_trade = true;
  rules.no_mail = true;
  const auto notice = ItemTradeNoticeOf(&rules, kPlayerGroup);
  REQUIRE(notice.has_value());
  CHECK(notice->label == "Non échangeable");
  CHECK(notice->details.starts_with("Échanger : interdit\nJeter au sol : permis\n"));
  CHECK(notice->details.find("Envoyer par courrier : interdit") != std::string::npos);
  CHECK(notice->details.find("Déposer au storage : permis") != std::string::npos);
  CHECK(notice->details.find("passe outre") == std::string::npos);
}

TEST_CASE("la fiche nomme la restriction quand l'objet reste échangeable",
          "[app][item_move_refusal]") {
  ItemTradeRules storage_only;
  storage_only.no_storage = true;
  const auto restricted = ItemTradeNoticeOf(&storage_only, kPlayerGroup);
  REQUIRE(restricted.has_value());
  CHECK(restricted->label == "Usage restreint");

  ItemTradeRules partner;
  partner.no_trade = true;
  partner.trade_partner = true;
  const auto married = ItemTradeNoticeOf(&partner, kPlayerGroup);
  REQUIRE(married.has_value());
  CHECK(married->label == "Échangeable avec le conjoint seulement");
}

TEST_CASE("la fiche d'un objet de quête le dit, et le compte qui passe outre aussi",
          "[app][item_move_refusal]") {
  const ItemTradeRules rules = QuestBound();
  const auto player = ItemTradeNoticeOf(&rules, kPlayerGroup);
  REQUIRE(player.has_value());
  CHECK(player->details.find("item de quête") != std::string::npos);
  const auto admin = ItemTradeNoticeOf(&rules, kAdminGroup);
  REQUIRE(admin.has_value());
  CHECK(admin->details.ends_with("Ton compte passe outre ces interdictions."));
}
