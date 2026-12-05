#include "items/armory_piece_views.h"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/inventory.h"
#include "ro/vfs/server_db.h"

namespace {

constexpr std::uint32_t kDagger = 1201;
constexpr std::uint32_t kKatar = 1250;
constexpr std::uint32_t kUnknown = 9999;
constexpr std::uint16_t kFirstSlot = 30;
constexpr std::uint16_t kSecondSlot = 31;
constexpr std::uint16_t kMovedSlot = 44;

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
  SECTION("une pièce rangée ne se cherche pas") {
    std::vector<ro::sim::ArmoryPiece> stored = pieces;
    stored[0].where = ro::sim::ArmoryWhere::kStored;
    bag.Put(Dagger(kFirstSlot, 0));
    const auto found = moonclient::ArmoryPiecesInBag(stored, bag);
    CHECK(found[0] == nullptr);
    CHECK(found[1] != nullptr);
  }
}
