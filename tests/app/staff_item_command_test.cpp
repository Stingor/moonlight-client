// « @item », « @itemreset » et « @monster » : ce que le staff envoie quand il
// se fait donner des items, quand il vide son sac, et quand il fait apparaître
// un monstre.

#include "chat/staff_item_command.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/craft_atlas_window.h"

using moonclient::StaffItemCommand;
using moonclient::StaffItemCommands;
using moonclient::StaffItemResetCommand;
using moonclient::StaffMonsterCommand;
using ro::ui::CraftAtlasGrantKind;
using ro::ui::CraftAtlasRow;
using ro::ui::SessionRights;
using ro::ui::StaffItemGrant;

namespace {

constexpr std::uint32_t kIronOre = 1002;
constexpr std::uint32_t kCoal = 1003;
constexpr std::uint32_t kAnvil = 986;
constexpr SessionRights kStaff{.staff_tools = true};
constexpr SessionRights kPlayer{.staff_tools = false};

// Deux matériaux consommés — le charbon déjà en quantité — et un guide qu'on
// ne possède pas.
[[nodiscard]] std::array<CraftAtlasRow, 3> Recipe() {
  return {CraftAtlasRow{.item_id = kIronOre, .name = "Iron Ore", .owned = 3, .quantity = 2},
          CraftAtlasRow{.item_id = kCoal, .name = "Coal", .owned = 50, .quantity = 1},
          CraftAtlasRow{.item_id = kAnvil, .name = "Anvil", .owned = 0, .kept = true}};
}

}  // namespace

TEST_CASE("@item : l'identifiant, puis la quantité", "[app][chat][staff]") {
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = kIronOre, .amount = 5},
                         ro::ui::kStaffItemMostAmount) == "@item 1002 5");
  // Une pile pleine, pas davantage : au-delà le serveur refuserait tout.
  CHECK(StaffItemCommand(
            StaffItemGrant{.item_id = kIronOre, .amount = ro::ui::kStaffItemMostAmount + 1},
            ro::ui::kStaffItemMostAmount) ==
        "@item 1002 " + std::to_string(ro::ui::kStaffItemMostAmount));
}

TEST_CASE("@item : une demande vide ne se compose pas", "[app][chat][staff]") {
  // Le serveur lirait une quantité nulle comme UN.
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = kIronOre, .amount = 0},
                         ro::ui::kStaffItemMostAmount)
            .empty());
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = kIronOre, .amount = -3},
                         ro::ui::kStaffItemMostAmount)
            .empty());
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = 0, .amount = 1}, ro::ui::kStaffItemMostAmount)
            .empty());
}

TEST_CASE("@item : rien ne part sans le droit du staff", "[app][chat][staff]") {
  const std::array<StaffItemGrant, 2> grants = {StaffItemGrant{.item_id = kIronOre, .amount = 2},
                                                StaffItemGrant{.item_id = kCoal, .amount = 1}};
  CHECK(StaffItemCommands(grants, kPlayer, ro::ui::kStaffItemMostAmount).empty());
  CHECK(StaffItemCommands(grants, kStaff, ro::ui::kStaffItemMostAmount) ==
        std::vector<std::string>{"@item 1002 2", "@item 1003 1"});
}

TEST_CASE("@item : l'Atlas demande tout, pour N fabrications", "[app][chat][staff]") {
  const std::array<CraftAtlasRow, 3> recipe = Recipe();
  constexpr int kCrafts = 3;
  CHECK(StaffItemCommands(ro::ui::CraftAtlasGrants(recipe, kCrafts, CraftAtlasGrantKind::kAll,
                                                   std::nullopt, ro::ui::kStaffItemMostAmount)
                              .grants,
                          kStaff, ro::ui::kStaffItemMostAmount) ==
        std::vector<std::string>{"@item 1002 6", "@item 1003 3", "@item 986 1"});
}

TEST_CASE("@item : l'Atlas ne demande que le manque", "[app][chat][staff]") {
  const std::array<CraftAtlasRow, 3> recipe = Recipe();
  // Une fabrication : le minerai et le charbon suffisent, ils ne partent pas.
  CHECK(StaffItemCommands(ro::ui::CraftAtlasGrants(recipe, 1, CraftAtlasGrantKind::kMissing,
                                                   std::nullopt, ro::ui::kStaffItemMostAmount)
                              .grants,
                          kStaff,
                          ro::ui::kStaffItemMostAmount) == std::vector<std::string>{"@item 986 1"});
  // Cinq : dix minerais exigés, trois tenus ; le charbon suffit encore.
  constexpr int kCrafts = 5;
  CHECK(StaffItemCommands(ro::ui::CraftAtlasGrants(recipe, kCrafts, CraftAtlasGrantKind::kMissing,
                                                   std::nullopt, ro::ui::kStaffItemMostAmount)
                              .grants,
                          kStaff, ro::ui::kStaffItemMostAmount) ==
        std::vector<std::string>{"@item 1002 7", "@item 986 1"});
  // Tout tenu : rien à envoyer.
  std::array<CraftAtlasRow, 3> stocked = recipe;
  for (CraftAtlasRow& row : stocked) {
    row.owned = ro::ui::kStaffItemMostAmount;
  }
  CHECK(StaffItemCommands(ro::ui::CraftAtlasGrants(stocked, kCrafts, CraftAtlasGrantKind::kMissing,
                                                   std::nullopt, ro::ui::kStaffItemMostAmount)
                              .grants,
                          kStaff, ro::ui::kStaffItemMostAmount)
            .empty());
}

TEST_CASE("@itemreset : la commande nue, et seulement pour le staff", "[app][chat][staff]") {
  CHECK(StaffItemResetCommand(kStaff) == "@itemreset");
  // Le bouton a pu être dessiné une image avant que le droit ne tombe.
  CHECK(StaffItemResetCommand(kPlayer).empty());
}

TEST_CASE("@storeall : le bouton Ranger du staff, rien sans le droit", "[app][chat][staff]") {
  CHECK(moonclient::StaffStoreAllCommand(kStaff) == "@storeall");
  CHECK(moonclient::StaffStoreAllCommand(kPlayer).empty());
}

TEST_CASE("@item : la pile du serveur borne la demande", "[app][chat][staff]") {
  constexpr int kMoonlightItemAmountMax = 99'999;
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = kIronOre, .amount = 50'000},
                         kMoonlightItemAmountMax) == "@item 1002 50000");
  CHECK(StaffItemCommand(StaffItemGrant{.item_id = kIronOre, .amount = kMoonlightItemAmountMax + 1},
                         kMoonlightItemAmountMax) == "@item 1002 99999");
}

TEST_CASE("@monster : le monstre, puis le nombre", "[app][chat][staff]") {
  CHECK(StaffMonsterCommand("1988", 5, kStaff) == "@monster 1988 5");
  // Le nom aegis, quand la fiche n'a qu'une classe de sprite.
  CHECK(StaffMonsterCommand("NEPENTHES", 1, kStaff) == "@monster NEPENTHES 1");
}

TEST_CASE("@monster : rien ne part sans droit, sans monstre ni sans nombre", "[app][chat][staff]") {
  CHECK(StaffMonsterCommand("1988", 5, kPlayer).empty());
  CHECK(StaffMonsterCommand("", 5, kStaff).empty());
  // Le serveur lirait un nombre nul comme UN.
  CHECK(StaffMonsterCommand("1988", 0, kStaff).empty());
  CHECK(StaffMonsterCommand("1988", -2, kStaff).empty());
}

TEST_CASE("atlas du staff : la pile du serveur borne chaque ingrédient", "[app][chat][staff]") {
  constexpr int kMoonlightItemAmountMax = 99'999;
  const std::array<CraftAtlasRow, 1> heavy = {
      CraftAtlasRow{.item_id = kIronOre, .name = "Iron Ore", .owned = 0, .quantity = 50'000}};
  CHECK(ro::ui::CraftAtlasGrants(heavy, 1, CraftAtlasGrantKind::kAll, std::nullopt,
                                 kMoonlightItemAmountMax)
            .grants == std::vector<StaffItemGrant>{{kIronOre, 50'000}});
  CHECK(ro::ui::CraftAtlasGrants(heavy, 2, CraftAtlasGrantKind::kAll, std::nullopt,
                                 kMoonlightItemAmountMax)
            .grants == std::vector<StaffItemGrant>{{kIronOre, kMoonlightItemAmountMax}});
}
