// LE SAC DE QUÊTE : les places que le serveur réserve aux objets de quête, à la
// suite du sac ordinaire, et les deux comptes qu'elles séparent.

#include <cstddef>
#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/inventory.h"

using ro::sim::Inventory;
using ro::sim::InventoryItem;

namespace {

// Le serveur Moonlight : deux cents places ordinaires, numérotées de 2 à 201,
// puis quatre cents places de quête.
constexpr std::uint16_t kFirstOrdinarySlot = 2;
constexpr std::uint16_t kLastOrdinarySlot = 201;
constexpr std::uint16_t kFirstQuestSlot = 202;
constexpr std::uint16_t kLastQuestSlot = 601;
constexpr int kQuestSlots = 400;

constexpr std::uint32_t kJellopyId = 909;
constexpr std::uint8_t kEtcType = 3;

[[nodiscard]] InventoryItem ItemAt(std::uint16_t slot) {
  return InventoryItem{.client_slot = slot, .item_id = kJellopyId, .type = kEtcType, .amount = 1};
}

}  // namespace

TEST_CASE("Sac de quête : sans annonce, tout le sac est ordinaire", "[sim][sac]") {
  Inventory bag;
  bag.Put(ItemAt(kFirstOrdinarySlot));
  bag.Put(ItemAt(kFirstQuestSlot));
  CHECK(bag.quest_capacity() == 0);
  CHECK_FALSE(bag.InQuestBag(kFirstQuestSlot));
  CHECK(bag.ordinary_size() == 2);
  CHECK(bag.quest_size() == 0);
}

TEST_CASE("Sac de quête : la place dit de quel côté l'objet se compte", "[sim][sac]") {
  Inventory bag;
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  bag.Put(ItemAt(kFirstOrdinarySlot));
  bag.Put(ItemAt(kLastOrdinarySlot));
  bag.Put(ItemAt(kFirstQuestSlot));
  bag.Put(ItemAt(kLastQuestSlot));

  CHECK(bag.quest_capacity() == kQuestSlots);
  CHECK_FALSE(bag.InQuestBag(kLastOrdinarySlot));
  CHECK(bag.InQuestBag(kFirstQuestSlot));
  CHECK(bag.InQuestBag(kLastQuestSlot));
  CHECK(bag.ordinary_size() == 2);
  CHECK(bag.quest_size() == 2);
  CHECK(bag.size() == 4);

  // Un objet de quête qui part ne rend aucune place ordinaire, et l'inverse.
  REQUIRE(bag.Take(kFirstQuestSlot, 1));
  CHECK(bag.ordinary_size() == 2);
  CHECK(bag.quest_size() == 1);
  REQUIRE(bag.Take(kFirstOrdinarySlot, 1));
  CHECK(bag.ordinary_size() == 1);
  CHECK(bag.quest_size() == 1);
}

TEST_CASE("Sac de quête : un sac ordinaire vide, ou un sac de quête vide", "[sim][sac]") {
  Inventory bag;
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  CHECK(bag.ordinary_size() == 0);
  CHECK(bag.quest_size() == 0);

  bag.Put(ItemAt(kLastQuestSlot));
  CHECK(bag.ordinary_size() == 0);
  CHECK(bag.quest_size() == 1);

  bag.Clear();
  bag.Put(ItemAt(kLastOrdinarySlot));
  CHECK(bag.ordinary_size() == 1);
  CHECK(bag.quest_size() == 0);
}

TEST_CASE("Sac de quête : son dernier gain se retient à part des autres", "[sim][sac]") {
  constexpr std::uint32_t kNowMs = 1000;
  Inventory bag;
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  CHECK(bag.last_quest_obtained_seq() == 0);

  // Un gain ordinaire ne compte pas.
  bag.RecordObtained(ItemAt(kFirstOrdinarySlot), kNowMs);
  CHECK(bag.last_quest_obtained_seq() == 0);

  // Un gain du sac de quête prend le rang commun des gains.
  bag.RecordObtained(ItemAt(kFirstQuestSlot), kNowMs);
  const std::uint64_t quest_gain = bag.last_obtained_seq();
  CHECK(bag.last_quest_obtained_seq() == quest_gain);

  // 🔴 UNE RAFALE DE GAINS ORDINAIRES LE POUSSE HORS DE L'ANNEAU, pas hors de
  // mémoire : c'est ce qui garde la pastille de son onglet après un tas ramassé.
  for (std::size_t burst = 0; burst < ro::sim::kObtainedItemsKept + 1; ++burst) {
    bag.RecordObtained(ItemAt(kLastOrdinarySlot), kNowMs);
  }
  CHECK(bag.obtained().front().seq > quest_gain);
  CHECK(bag.last_quest_obtained_seq() == quest_gain);

  // Ni un relistage ni la disparition du contenant ne l'effacent.
  bag.Clear();
  bag.Forget();
  CHECK(bag.last_quest_obtained_seq() == quest_gain);
}

TEST_CASE("Sac de quête : zéro place, ou moins, veut dire aucun sac", "[sim][sac]") {
  Inventory bag;
  bag.Put(ItemAt(kFirstQuestSlot));
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  REQUIRE(bag.quest_size() == 1);

  bag.SetQuestBag(kFirstQuestSlot, 0);
  CHECK(bag.quest_capacity() == 0);
  CHECK_FALSE(bag.InQuestBag(kFirstQuestSlot));
  CHECK(bag.ordinary_size() == 1);
  CHECK(bag.quest_size() == 0);

  bag.SetQuestBag(kFirstQuestSlot, -1);
  CHECK(bag.quest_capacity() == 0);
  CHECK_FALSE(bag.InQuestBag(kFirstQuestSlot));
}

TEST_CASE("Sac de quête : il survit au relistage, pas à la disparition du contenant",
          "[sim][sac]") {
  Inventory bag;
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  const std::uint32_t told = bag.revision();
  // La même annonce ne change rien : qui suit la révision n'a rien à refaire.
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);
  CHECK(bag.revision() == told);
  // Une autre, si.
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots - 1);
  CHECK(bag.revision() != told);
  bag.SetQuestBag(kFirstQuestSlot, kQuestSlots);

  // Le serveur reliste le sac à chaque entrée sur une carte : la frontière reste.
  bag.BeginFill("");
  bag.Put(ItemAt(kFirstQuestSlot));
  bag.EndFill();
  CHECK(bag.quest_size() == 1);
  bag.Clear();
  CHECK(bag.quest_capacity() == kQuestSlots);

  bag.Forget();
  CHECK(bag.quest_capacity() == 0);
  CHECK_FALSE(bag.InQuestBag(kFirstQuestSlot));
}
