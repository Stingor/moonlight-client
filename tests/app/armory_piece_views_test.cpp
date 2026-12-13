#include "items/armory_piece_views.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/inventory.h"
#include "ro/ui/armory_window.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/random_option_names.h"
#include "ro/vfs/server_db.h"

namespace {

constexpr std::uint32_t kDagger = 1201;
constexpr std::uint32_t kKatar = 1250;
constexpr std::uint32_t kUnknown = 9999;
constexpr std::uint16_t kFirstSlot = 30;
constexpr std::uint16_t kSecondSlot = 31;
constexpr std::uint16_t kMovedSlot = 44;
constexpr std::uint8_t kRefined = 7;

[[nodiscard]] ro::sim::InventoryItem Dagger(std::uint16_t slot, std::uint32_t worn_at) {
  ro::sim::InventoryItem item;
  item.client_slot = slot;
  item.item_id = kDagger;
  item.amount = 1;
  item.wearable_at = ro::sim::kEquipWeapon;
  item.worn_at = worn_at;
  item.identified = true;
  return item;
}

[[nodiscard]] ro::sim::ArmoryPiece OnMe(std::uint32_t piece_no, std::uint16_t photo_slot) {
  ro::sim::ArmoryPiece piece;
  piece.piece_no = piece_no;
  piece.where = ro::sim::ArmoryWhere::kOnMe;
  piece.item = Dagger(photo_slot, 0);
  return piece;
}

}  // namespace

TEST_CASE("Armurerie : les deux mains se lisent dans la base, pas dans le masque du porteur",
          "[app][armory]") {
  // Une dague tenue par un métier à deux armes : le serveur lui envoie les deux
  // mains, sa fiche n'en déclare qu'une. La règle ne lit que la fiche.
  const ro::vfs::ServerDb unread;
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&unread, kKatar));
  CHECK_FALSE(moonclient::ArmoryTwoHanded(nullptr, kKatar));
  const ro::vfs::ServerDb db =
      ro::vfs::ServerDb::Known({{.item_id = kDagger, .locations = {"Right_Hand"}},
                                {.item_id = kKatar, .locations = {"Both_Hand"}}},
                               {}, {});
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&db, kDagger));
  CHECK(moonclient::ArmoryTwoHanded(&db, kKatar));
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&db, kUnknown));
}

TEST_CASE("Armurerie : les places d'un set se lisent dans les emplacements de l'objet",
          "[app][armory]") {
  using namespace ro::sim;
  using moonclient::ArmorySetPlacesOf;
  constexpr auto kBit = [](unsigned place) { return static_cast<std::uint16_t>(1U << place); };
  // Une cape costume ne tient que la cape costume.
  CHECK(ArmorySetPlacesOf(kEquipCostumeGarment, false).costume == kBit(2));
  CHECK(ArmorySetPlacesOf(kEquipCostumeGarment, false).general == 0);
  // Une coiffe haute ne tient que la coiffe haute ; une coiffe sur deux étages,
  // les deux.
  CHECK(ArmorySetPlacesOf(kEquipHeadTop, false).general == kBit(8));
  CHECK(ArmorySetPlacesOf(kEquipHeadTop | kEquipHeadMid, false).general == (kBit(8) | kBit(9)));
  CHECK(ArmorySetPlacesOf(kEquipCostumeHeadTop | kEquipCostumeHeadLow, false).costume ==
        (kBit(8) | kBit(0)));
  // Une arme d'une main tient aussi la main gauche ; une arme à deux mains,
  // la droite seule, quelle que soit la main gauche que déclare son masque.
  CHECK(ArmorySetPlacesOf(kEquipWeapon, false).general == (kBit(1) | kBit(5)));
  CHECK(ArmorySetPlacesOf(kEquipWeapon | kEquipShield, true).general == kBit(1));
  CHECK(ArmorySetPlacesOf(kEquipWeapon | kEquipShield, false).general == (kBit(1) | kBit(5)));
  CHECK(ArmorySetPlacesOf(kEquipShield, false).general == kBit(5));
  // Un accessoire des deux côtés tient les deux places ; d'un seul, une.
  CHECK(ArmorySetPlacesOf(kEquipAccessoryLeft | kEquipAccessoryRight, false).general ==
        (kBit(3) | kBit(7)));
  CHECK(ArmorySetPlacesOf(kEquipAccessoryLeft, false).general == kBit(7));
  // Ni l'ombre ni le costume au sol ne tiennent de place.
  CHECK(ArmorySetPlacesOf(kEquipShadowArmor | kEquipCostumeFloor, false).general == 0);
  CHECK(ArmorySetPlacesOf(kEquipShadowArmor | kEquipCostumeFloor, false).costume == 0);
}

TEST_CASE("Armurerie : un objet du sac ne répond que d'une pièce sur moi", "[app][armory]") {
  // Deux dagues identiques sorties, photographiées aux places 30 et 31.
  const std::vector<ro::sim::ArmoryPiece> pieces = {OnMe(1, kFirstSlot), OnMe(2, kSecondSlot)};
  ro::sim::Inventory bag;
  SECTION("chacune à sa photo") {
    bag.Put(Dagger(kFirstSlot, ro::sim::kEquipWeapon));
    bag.Put(Dagger(kSecondSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    REQUIRE(found.size() == 2);
    REQUIRE(found[0] != nullptr);
    REQUIRE(found[1] != nullptr);
    CHECK(found[0]->client_slot == kFirstSlot);
    CHECK(found[1]->client_slot == kSecondSlot);
  }
  SECTION("l'une jetée : sa jumelle portée ne la dit pas équipée") {
    // Il ne reste qu'un exemplaire, porté, et déplacé : la première le prend,
    // la seconde n'est plus dans le sac.
    bag.Put(Dagger(kMovedSlot, ro::sim::kEquipWeapon));
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    REQUIRE(found.size() == 2);
    REQUIRE(found[0] != nullptr);
    CHECK(found[0]->client_slot == kMovedSlot);
    CHECK(found[1] == nullptr);
  }
  SECTION("une photo prise passe avant la recherche") {
    // La seconde garde sa place ; la première, déplacée, ne la lui vole pas.
    bag.Put(Dagger(kSecondSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    CHECK(found[0] == nullptr);
    REQUIRE(found[1] != nullptr);
    CHECK(found[1]->client_slot == kSecondSlot);
  }
  SECTION("raffinée à sa place, elle reste la pièce sur moi") {
    // La photo dit +0 ; la dague de la place 30 est montée à +7, et sa
    // jumelle de la place 31 n'a pas bougé.
    ro::sim::InventoryItem refined = Dagger(kFirstSlot, 0);
    refined.refine_level = kRefined;
    bag.Put(refined);
    bag.Put(Dagger(kSecondSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    REQUIRE(found[0] != nullptr);
    CHECK(found[0]->client_slot == kFirstSlot);
    REQUIRE(found[1] != nullptr);
    CHECK(found[1]->client_slot == kSecondSlot);
  }
  SECTION("un exemplaire identique à la photo, ailleurs, passe avant la sorte à la photo") {
    // La pièce a pu quitter sa place et revenir ailleurs : identique, elle se
    // reconnaît mieux qu'un objet de la même sorte qui a pris sa place.
    ro::sim::InventoryItem refined = Dagger(kFirstSlot, 0);
    refined.refine_level = kRefined;
    bag.Put(refined);
    bag.Put(Dagger(kMovedSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    REQUIRE(found[0] != nullptr);
    CHECK(found[0]->client_slot == kMovedSlot);
  }
  SECTION("une autre sorte à la place de la photo ne la prend pas") {
    ro::sim::InventoryItem other = Dagger(kFirstSlot, 0);
    other.item_id = kKatar;
    bag.Put(other);
    const auto found = moonclient::ArmoryPiecesInBag(pieces, bag);
    CHECK(found[0] == nullptr);
  }
  SECTION("une pièce rangée ne se cherche pas") {
    std::vector<ro::sim::ArmoryPiece> stored = pieces;
    stored[0].where = ro::sim::ArmoryWhere::kStored;
    bag.Put(Dagger(kFirstSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(stored, bag);
    CHECK(found[0] == nullptr);
    CHECK(found[1] != nullptr);
  }
}

TEST_CASE("Armurerie : un skin neuf efface les icônes des pièces, qui se relisent",
          "[app][armory]") {
  ro::sim::Armory armory;
  armory.NoteSent(ro::sim::ArmoryCommand::kOpen, 0, 0);
  armory.BeginList(1, 1, 1, {});
  const std::array<ro::sim::ArmoryPiece, 1> pieces = {OnMe(1, kFirstSlot)};
  armory.ReceiveListChunk(pieces);
  armory.EndList(1);
  armory.ReceiveVerdict(ro::sim::ArmoryVerdict{.command = ro::sim::ArmoryCommand::kOpen});
  const ro::sim::Inventory bag;
  moonclient::ArmoryPieceViews views;
  views.Refresh(armory, bag, moonclient::ArmoryTables{});
  REQUIRE(views.pieces().size() == 1);
  const std::array<std::uint32_t, 1> drawn = {1};
  // Chaque lecture rend une image plus large que la précédente.
  int reads = 0;
  const auto read = [&reads](std::uint32_t) {
    ++reads;
    return ro::ui::SkinImage{.width = static_cast<float>(reads), .height = 1.0F};
  };
  views.LoadIcons(drawn, {.generation = 0, .read = read});
  CHECK(views.pieces()[0].icon.width == 1.0F);
  // Le même skin : l'icône posée reste.
  views.LoadIcons(drawn, {.generation = 0, .read = read});
  CHECK(reads == 1);
  // Un skin neuf : l'icône morte s'efface, la nouvelle se lit.
  views.LoadIcons(drawn, {.generation = 1, .read = read});
  CHECK(reads == 2);
  CHECK(views.pieces()[0].icon.width == 2.0F);
  // Sans lecture, un skin neuf efface quand même.
  views.LoadIcons(drawn, {.generation = 2});
  CHECK_FALSE(views.pieces()[0].icon.usable());
}

TEST_CASE("Armurerie : ce que l'armurerie prend, et ce que le rangement en masse laisse",
          "[app][armory]") {
  constexpr std::uint8_t kWeaponType = 5;
  constexpr std::uint8_t kAmmoType = 10;
  ro::sim::InventoryItem dagger = Dagger(kFirstSlot, 0);
  dagger.type = kWeaponType;
  CHECK(moonclient::ArmoryTakes(dagger));
  CHECK(moonclient::ArmoryTakesUnworn(dagger));
  SECTION("portée ou favorite : elle se dépose, le rangement en masse la laisse") {
    ro::sim::InventoryItem worn = dagger;
    worn.worn_at = ro::sim::kEquipWeapon;
    CHECK(moonclient::ArmoryTakes(worn));
    CHECK_FALSE(moonclient::ArmoryTakesUnworn(worn));
    ro::sim::InventoryItem favorite = dagger;
    favorite.favorite = true;
    CHECK(moonclient::ArmoryTakes(favorite));
    CHECK_FALSE(moonclient::ArmoryTakesUnworn(favorite));
  }
  SECTION("une location, une munition, l'équipement d'ombre n'y entrent pas") {
    ro::sim::InventoryItem rented = dagger;
    rented.rental_until_unix_s = 1;
    CHECK_FALSE(moonclient::ArmoryTakes(rented));
    ro::sim::InventoryItem arrow = dagger;
    arrow.type = kAmmoType;
    arrow.wearable_at = ro::sim::kEquipAmmo;
    CHECK_FALSE(moonclient::ArmoryTakes(arrow));
    ro::sim::InventoryItem shadow = dagger;
    shadow.wearable_at = ro::sim::kEquipShadowWeapon;
    CHECK_FALSE(moonclient::ArmoryTakes(shadow));
    ro::sim::InventoryItem pile = dagger;
    pile.amount = 2;
    CHECK_FALSE(moonclient::ArmoryTakes(pile));
  }
}

namespace {

constexpr std::uint32_t kPoringCard = 4001;
constexpr std::uint32_t kStrengthEnchant = 4700;
constexpr std::uint16_t kMaxHpOption = 1;
constexpr std::int16_t kMaxHpValue = 250;
constexpr std::uint32_t kSearchedPiece = 12;
// Le plafond de la liste d'essai, sans effet ici.
constexpr std::uint16_t kListRoom = 100;
// Le dernier emplacement de card : celui d'un enchantement.
constexpr std::size_t kEnchantSlot = 3;
constexpr std::string_view kOptionNames = R"yaml(version: 1
options:
  1: {option: VAR_MAXHPAMOUNT, name: "MaxHP +%d"}
)yaml";

}  // namespace

TEST_CASE("Armurerie : la recherche trouve une pièce par sa card, son enchantement et son option",
          "[app][armory]") {
  ro::vfs::ItemTable items;
  items.Put(kDagger, ro::vfs::ItemEntry{.name = "Dagger", .card_slots = 1});
  items.Put(kPoringCard, ro::vfs::ItemEntry{.name = "Poring Card"});
  items.Put(kStrengthEnchant, ro::vfs::ItemEntry{.name = "Strength 1"});
  const auto option_names = ro::vfs::ParseRandomOptionNames(kOptionNames);
  REQUIRE(option_names.has_value());

  ro::sim::ArmoryPiece stored;
  stored.piece_no = kSearchedPiece;
  stored.where = ro::sim::ArmoryWhere::kStored;
  stored.item = Dagger(0, 0);
  stored.item.cards[0] = kPoringCard;
  stored.item.cards[kEnchantSlot] = kStrengthEnchant;
  stored.item.options[0] = ro::sim::ItemOption{.id = kMaxHpOption, .value = kMaxHpValue};
  ro::sim::Armory armory;
  armory.BeginList(1, kListRoom, kListRoom, {});
  armory.ReceiveListChunk(std::span<const ro::sim::ArmoryPiece>(&stored, 1));
  armory.EndList(1);

  moonclient::ArmoryPieceViews views;
  static_cast<void>(
      views.Refresh(armory, ro::sim::Inventory{},
                    moonclient::ArmoryTables{.items = &items, .option_names = &*option_names}));
  REQUIRE(views.pieces().size() == 1);
  const ro::ui::ArmoryPieceView& piece = views.pieces()[0];
  // LA CARD TIENT L'EMPLACEMENT DE LA DAGUE ; l'enchant, au-delà, n'en prend
  // aucun : la dague n'a plus de place libre.
  REQUIRE(piece.cards.size() == 1);
  CHECK(piece.cards[0] == "Poring Card");
  REQUIRE(piece.enchants.size() == 1);
  CHECK(piece.enchants[0] == "Strength 1");
  CHECK(piece.free_card_slots == 0);
  for (const std::string_view needle : {"poring", "strength", "maxhp +250"}) {
    INFO(needle);
    CHECK(ro::ui::ArmoryPieceMatches(piece, {}, needle));
  }
  CHECK_FALSE(ro::ui::ArmoryPieceMatches(piece, {}, "fabre"));
}

TEST_CASE("Armurerie : deux exemplaires identiques ont la même sorte, l'étoile n'y compte pas",
          "[app][armory]") {
  constexpr std::uint16_t kThirdSlot = 32;
  constexpr std::uint8_t kWeaponType = 5;
  // TROIS DAGUES RANGÉES : deux jumelles, l'une étoilée, et une raffinée. PUIS
  // UNE SUR MOI, photographiée à +3 et raffinée depuis à sa place : le sac,
  // plus frais que la photo, la dit raffinée.
  constexpr std::uint32_t kRefinedOnMe = 4;
  constexpr std::uint8_t kPhotoRefine = 3;
  std::vector<ro::sim::ArmoryPiece> stored(3);
  for (std::size_t rank = 0; rank < stored.size(); ++rank) {
    stored[rank].piece_no = static_cast<std::uint32_t>(rank + 1);
    stored[rank].where = ro::sim::ArmoryWhere::kStored;
    stored[rank].item = Dagger(0, 0);
  }
  stored[1].item.favorite = true;
  stored[2].item.refine_level = kRefined;
  stored.push_back(OnMe(kRefinedOnMe, kSecondSlot));
  stored.back().item.refine_level = kPhotoRefine;
  ro::sim::Armory armory;
  armory.BeginList(static_cast<std::uint16_t>(stored.size()), kListRoom, kListRoom, {});
  armory.ReceiveListChunk(stored);
  armory.EndList(static_cast<std::uint16_t>(stored.size()));
  // ET DANS LE SAC, deux dagues sans ligne : une jumelle des rangées, et une
  // qui n'est pas identifiée.
  ro::sim::Inventory bag;
  ro::sim::InventoryItem twin = Dagger(kFirstSlot, 0);
  twin.type = kWeaponType;
  bag.Put(twin);
  ro::sim::InventoryItem unidentified = Dagger(kThirdSlot, 0);
  unidentified.type = kWeaponType;
  unidentified.identified = false;
  bag.Put(unidentified);
  ro::sim::InventoryItem refined = Dagger(kSecondSlot, 0);
  refined.type = kWeaponType;
  refined.refine_level = kRefined;
  bag.Put(refined);

  moonclient::ArmoryPieceViews views;
  static_cast<void>(views.Refresh(armory, bag, moonclient::ArmoryTables{}));
  REQUIRE(views.pieces().size() == 4);
  REQUIRE(views.bag_items().size() == 2);
  const auto pieces = views.pieces();
  const auto loose = views.bag_items();
  CHECK(pieces[0].alike != 0);
  CHECK(pieces[1].alike == pieces[0].alike);
  CHECK(pieces[2].alike != pieces[0].alike);
  CHECK(loose[0].alike == pieces[0].alike);
  CHECK(loose[1].alike != pieces[0].alike);
  CHECK(loose[1].alike != pieces[2].alike);
  CHECK(pieces[3].alike == pieces[2].alike);
  // LE RAFFINEMENT QUE LA CASE DE LA GRILLE ÉCRIT : celui de l'exemplaire,
  // le sac d'abord pour une pièce sur moi.
  CHECK(pieces[0].refine_level == 0);
  CHECK(pieces[2].refine_level == kRefined);
  CHECK(pieces[3].refine_level == kRefined);
  CHECK(loose[0].refine_level == 0);
}
