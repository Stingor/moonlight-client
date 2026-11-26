// LES INTERDICTIONS DE L'ITEM_DB : ce que le client lit du champ `Trade`.

#include "ro/vfs/item_trade_rules.h"

#include <cstdint>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

using ro::vfs::ItemTradeRules;
using ro::vfs::ParseItemTradeRules;

namespace {

constexpr std::uint32_t kRedPotion = 501;
constexpr std::uint32_t kQuestScroll = 101162;
constexpr std::uint32_t kQuestBox = 101184;
constexpr std::uint32_t kRefineCube = 101187;
constexpr std::uint32_t kGmOnly = 101200;
constexpr std::uint8_t kPlayerGroup = 0;
constexpr std::uint8_t kAdminGroup = 99;

constexpr std::string_view kItemDb = R"yaml(# Les objets du serveur
Header:
  Type: ITEM_DB
  Version: 3

Body:
  - Id: 501
    AegisName: Red_Potion
    Name: Red Potion
    Type: Healing
  - Id: 101162
    AegisName: Ep19_Rgan_Scroll
    Name: Rgan Transformation Scroll
    Type: Usable
    Trade: {NoDrop: true, NoTrade: true, NoCart: true, NoStorage: true, NoGuildStorage: true, NoMail: true, NoAuction: true}
    Script: |
      transform 21530,1200000;
  - Id: 101184
    AegisName: Ice_F_Stone_Box2
    Name: Ice Magic Stone Box 2
    Trade: {NoDrop: true, NoTrade: true, NoSell: true, NoCart: true, NoStorage: true, NoGuildStorage: true, NoMail: true, NoAuction: true}
  - Id: 101187
    AegisName: Snow_F_Refine
    Name: Snow Flower Armor +9 Refinement Cube
    Trade: {NoDrop: true, NoTrade: true, NoCart: true, NoGuildStorage: true, NoMail: true, NoAuction: true}
  - Id: 101200
    AegisName: Gm_Only
    Name: Gm Only
    Trade: {Override: 90, NoStorage: true, NoGuildStorage: true}
)yaml";

}  // namespace

TEST_CASE("un objet sans interdiction n'a pas de règles", "[vfs][item_trade_rules]") {
  const auto table = ParseItemTradeRules(kItemDb);
  REQUIRE(table);
  CHECK(table->Find(kRedPotion) == nullptr);
  CHECK(table->size() == 4);
}

TEST_CASE("les sept interdictions réunies font un objet de quête", "[vfs][item_trade_rules]") {
  const auto table = ParseItemTradeRules(kItemDb);
  REQUIRE(table);
  const ItemTradeRules* scroll = table->Find(kQuestScroll);
  REQUIRE(scroll != nullptr);
  CHECK(scroll->BoundToBag());
  CHECK_FALSE(scroll->no_sell);
  const ItemTradeRules* box = table->Find(kQuestBox);
  REQUIRE(box != nullptr);
  CHECK(box->BoundToBag());
  CHECK(box->no_sell);
  // Le cube va au storage : il n'est pas lié au sac.
  const ItemTradeRules* cube = table->Find(kRefineCube);
  REQUIRE(cube != nullptr);
  CHECK_FALSE(cube->no_storage);
  CHECK_FALSE(cube->BoundToBag());
}

TEST_CASE("le niveau de groupe passe outre à partir d'Override", "[vfs][item_trade_rules]") {
  const auto table = ParseItemTradeRules(kItemDb);
  REQUIRE(table);
  CHECK(table->Find(kQuestScroll)->Binds(kAdminGroup));
  const ItemTradeRules* gm_only = table->Find(kGmOnly);
  REQUIRE(gm_only != nullptr);
  CHECK(gm_only->Binds(kPlayerGroup));
  CHECK_FALSE(gm_only->Binds(kAdminGroup));
}

TEST_CASE("une table absente ne refuse rien", "[vfs][item_trade_rules]") {
  const auto table = ParseItemTradeRules({});
  REQUIRE(table);
  CHECK(table->Find(kQuestScroll) == nullptr);
}

TEST_CASE("une table d'un autre type est refusée", "[vfs][item_trade_rules]") {
  CHECK_FALSE(ParseItemTradeRules("Header:\n  Type: MOB_DB\n  Version: 3\n\nBody:\n"));
}
