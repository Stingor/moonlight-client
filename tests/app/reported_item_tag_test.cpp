// LE LIEN D'UN JOURNAL D'OBJET : la ligne « Vous avez obtenu » porte une balise
// d'objet, et la conversation y relit le nom même que le bandeau écrit.

#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"
#include "ro/vfs/item_link.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"

#include "chat/chat_item_link.h"
#include "items/creator_names.h"
#include "items/reported_item.h"

using moonclient::CreatorNames;
using moonclient::DecorateChatLine;
using moonclient::DecoratedChatLine;
using moonclient::ReportedItemName;
using moonclient::ReportedItemTag;
using ro::sim::InventoryItem;

namespace {

constexpr std::uint32_t kKnifeId = 1201;
constexpr std::uint8_t kKnifeSlots = 3;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kKnifeRefine = 7;

[[nodiscard]] ro::vfs::ItemTable SmallTable() {
  ro::vfs::ItemTable table;
  table.Put(kKnifeId, ro::vfs::ItemEntry{.name = "Knife", .card_slots = kKnifeSlots});
  return table;
}

[[nodiscard]] ro::vfs::ItemWords SmallWords() {
  ro::vfs::ItemWords words;
  words.pickup.got_item = "Vous avez obtenu %s (%d).";
  words.pickup.damaged_mark = "(cassé)";
  return words;
}

[[nodiscard]] InventoryItem RefinedKnife() {
  InventoryItem knife;
  knife.item_id = kKnifeId;
  knife.type = kWeaponType;
  knife.refine_level = kKnifeRefine;
  knife.amount = 1;
  knife.identified = true;
  return knife;
}

}  // namespace

TEST_CASE("Journal d'objet : le gain est un lien, au nom du bandeau", "[app][items]") {
  const ro::vfs::ItemTable table = SmallTable();
  const ro::vfs::ItemWords words = SmallWords();
  const InventoryItem knife = RefinedKnife();

  DecoratedChatLine out;
  REQUIRE(DecorateChatLine(ro::vfs::GotItemText(words, ReportedItemTag(knife, table, words), 1),
                           table, words, &out));
  const std::string banner_name = ReportedItemName(knife, CreatorNames{}, table, words);
  CHECK(banner_name == "+7 Knife [3]");
  CHECK(out.text == "Vous avez obtenu <" + banner_name + "> (1).");
  REQUIRE(out.links.size() == 1);
  // ⚠ LE LIEN EST CELUI DE CET OBJET, pas de sa base : le clic ouvre le +7.
  CHECK(out.carried[0].item.item_id == kKnifeId);
  CHECK(out.carried[0].item.refine_level == kKnifeRefine);
}

TEST_CASE("Journal d'objet : un objet cassé le dit après le lien", "[app][items]") {
  const ro::vfs::ItemTable table = SmallTable();
  const ro::vfs::ItemWords words = SmallWords();
  InventoryItem knife = RefinedKnife();
  knife.damaged = true;

  DecoratedChatLine out;
  REQUIRE(DecorateChatLine(ro::vfs::GotItemText(words, ReportedItemTag(knife, table, words), 1),
                           table, words, &out));
  CHECK(out.text == "Vous avez obtenu <+7 Knife [3]> (cassé) (1).");
  REQUIRE(out.links.size() == 1);
  CHECK(out.links[0].damaged);
  CHECK(ReportedItemName(knife, CreatorNames{}, table, words) == "+7 Knife [3] (cassé)");
}

TEST_CASE("Journal d'objet : un objet non identifié ne se lie pas", "[app][items]") {
  const ro::vfs::ItemTable table = SmallTable();
  const ro::vfs::ItemWords words = SmallWords();
  InventoryItem knife = RefinedKnife();
  knife.identified = false;

  // 🔴 LA BALISE SE COMPOSE IDENTIFIÉE : posée ici, elle dirait « +7 Knife [3] »
  // d'un objet que le sac nomme seulement par sa base.
  const std::string said = ro::vfs::GotItemText(words, ReportedItemTag(knife, table, words), 1);
  CHECK(said.find(ro::vfs::kItemLinkOpen) == std::string::npos);
  CHECK(said ==
        "Vous avez obtenu " + ReportedItemName(knife, CreatorNames{}, table, words) + " (1).");
}
