// L'AFFINAGE PAR PNJ, DÉCODÉ — et ses verbes, sur le fil. Les trames suivent
// `packets_struct.hpp` du serveur, octet par octet.

#include "ro/net/npc_refine.h"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/sim/inventory.h"
#include "ro/sim/npc_refine.h"

#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/wire_bytes.h"

using ro::net::ApplyNpcRefineFrame;
using ro::net::Frame;
using ro::net::FrameOutcome;
using ro::sim::Inventory;
using ro::sim::InventoryItem;
using ro::sim::NpcRefine;
using ro::sim::NpcRefineResult;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::PutU16;
using ro::test_support::PutU32;
using ro::test_support::ReadU16;
using ro::test_support::ReadU32;

namespace {

constexpr std::uint16_t kOpenOpcode = 0x0AA0;
constexpr std::uint16_t kSelectOpcode = 0x0AA1;
constexpr std::uint16_t kListOpcode = 0x0AA2;
constexpr std::uint16_t kRequestOpcode = 0x0AA3;
constexpr std::uint16_t kCloseOpcode = 0x0AA4;
constexpr std::uint16_t kAckOpcode = 0x0188;
constexpr std::uint16_t kPurchaseOpcode = 0x00CA;
constexpr std::uint16_t kMapMoveOpcode = 0x0091;
constexpr std::uint16_t kSwordSlot = 12;
constexpr std::uint16_t kOreSlot = 20;
constexpr std::uint32_t kSwordId = 1116;
constexpr std::uint32_t kOridecon = 984;
constexpr std::uint32_t kEnriched = 7620;
constexpr std::uint32_t kOreZeny = 20000;
constexpr std::uint8_t kLacksZeny = 1;

[[nodiscard]] Frame Bare(std::uint16_t opcode) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, opcode);
  return Frame{.opcode = opcode, .bytes = bytes};
}

void PutMaterial(std::vector<std::uint8_t>& bytes, std::uint32_t item_id, std::uint8_t chance,
                 std::uint32_t zeny) {
  PutU32(bytes, item_id);
  bytes.push_back(chance);
  PutU32(bytes, zeny);
}

[[nodiscard]] Frame ListFrame(std::uint16_t slot, std::uint8_t blessing, bool with_materials) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kListOpcode);
  PutU16(bytes, 0);
  PutU16(bytes, slot);
  bytes.push_back(blessing);
  if (with_materials) {
    PutMaterial(bytes, kOridecon, 40, kOreZeny);
    PutMaterial(bytes, kEnriched, 90, kOreZeny);
  }
  bytes[2] = static_cast<std::uint8_t>(bytes.size() & 0xFF);
  bytes[3] = static_cast<std::uint8_t>(bytes.size() >> 8);
  return Frame{.opcode = kListOpcode, .bytes = bytes};
}

[[nodiscard]] Frame AckFrame(std::uint16_t result, std::uint16_t slot, std::uint16_t level) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kAckOpcode);
  PutU16(bytes, result);
  PutU16(bytes, slot);
  PutU16(bytes, level);
  return Frame{.opcode = kAckOpcode, .bytes = bytes};
}

[[nodiscard]] Frame PurchaseFrame(std::uint8_t result) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kPurchaseOpcode);
  bytes.push_back(result);
  return Frame{.opcode = kPurchaseOpcode, .bytes = bytes};
}

[[nodiscard]] Inventory Bag() {
  Inventory bag;
  bag.Put(InventoryItem{.client_slot = kSwordSlot,
                        .item_id = kSwordId,
                        .type = ro::sim::kRefineWeaponType,
                        .amount = 1,
                        .wearable_at = 2,
                        .refine_level = 7,
                        .identified = true});
  bag.Put(InventoryItem{.client_slot = kOreSlot, .item_id = kOridecon, .type = 3, .amount = 3});
  return bag;
}

[[nodiscard]] NpcRefine Chosen(Inventory& bag) {
  NpcRefine refine;
  REQUIRE(ApplyNpcRefineFrame(Bare(kOpenOpcode), refine, bag) == FrameOutcome::kApplied);
  REQUIRE(refine.Choose(kSwordSlot));
  static_cast<void>(refine.TakeSelection());
  return refine;
}

}  // namespace

TEST_CASE("Affinage PNJ : l'ouverture et la proposition", "[net][npc_refine]") {
  Inventory bag = Bag();
  NpcRefine refine = Chosen(bag);
  CHECK(refine.open());
  REQUIRE(ApplyNpcRefineFrame(ListFrame(kSwordSlot, 1, true), refine, bag) ==
          FrameOutcome::kApplied);
  REQUIRE(refine.offer().has_value());
  CHECK(refine.offer()->blessing_needed == 1);
  REQUIRE(refine.offer()->materials.size() == 2);
  CHECK(refine.offer()->materials[0].item_id == kOridecon);
  CHECK(refine.offer()->materials[0].chance_percent == 40);
  CHECK(refine.offer()->materials[1].chance_percent == 90);
  CHECK(refine.offer()->materials[1].zeny == kOreZeny);
}

TEST_CASE("Affinage PNJ : une proposition vide dit une pièce qui ne s'affine pas",
          "[net][npc_refine]") {
  Inventory bag = Bag();
  NpcRefine refine = Chosen(bag);
  REQUIRE(ApplyNpcRefineFrame(ListFrame(kSwordSlot, 0, false), refine, bag) ==
          FrameOutcome::kApplied);
  REQUIRE(refine.offer().has_value());
  CHECK(refine.offer()->materials.empty());
}

TEST_CASE("Affinage PNJ : le résultat corrige le sac, fenêtre ouverte ou fermée",
          "[net][npc_refine]") {
  Inventory bag = Bag();
  NpcRefine refine;
  // FENÊTRE FERMÉE : un affinage par script.
  REQUIRE(ApplyNpcRefineFrame(AckFrame(0, kSwordSlot, 8), refine, bag) == FrameOutcome::kApplied);
  REQUIRE(bag.Find(kSwordSlot) != nullptr);
  CHECK(bag.Find(kSwordSlot)->refine_level == 8);
  CHECK(refine.outcome().level_before_known);
  CHECK(refine.outcome().level_before == 7);
  CHECK(refine.outcome().level_after == 8);
  CHECK(refine.outcome().item_id == kSwordId);

  // LA BAISSE : le niveau d'après, tel que le serveur le dit.
  REQUIRE(ApplyNpcRefineFrame(AckFrame(2, kSwordSlot, 5), refine, bag) == FrameOutcome::kApplied);
  CHECK(bag.Find(kSwordSlot)->refine_level == 5);
  CHECK(refine.outcome().result == NpcRefineResult::kDowngraded);
  CHECK(refine.outcome().level_before == 8);

  // UNE CASE VIDE : le niveau d'avant ne se connaît pas.
  REQUIRE(ApplyNpcRefineFrame(AckFrame(1, 40, 3), refine, bag) == FrameOutcome::kApplied);
  CHECK_FALSE(refine.outcome().level_before_known);

  // Un résultat que le serveur ne connaît pas.
  CHECK(ApplyNpcRefineFrame(AckFrame(9, kSwordSlot, 3), refine, bag) == FrameOutcome::kIgnored);
  CHECK(bag.Find(kSwordSlot)->refine_level == 5);
}

TEST_CASE("Affinage PNJ : le refus faute de zenys n'est à lui qu'en attente", "[net][npc_refine]") {
  Inventory bag = Bag();
  NpcRefine refine = Chosen(bag);
  CHECK(ApplyNpcRefineFrame(PurchaseFrame(kLacksZeny), refine, bag) == FrameOutcome::kUnhandled);
  refine.MarkRequestSent();
  CHECK(ApplyNpcRefineFrame(PurchaseFrame(0), refine, bag) == FrameOutcome::kUnhandled);
  CHECK(refine.waiting());
  CHECK(ApplyNpcRefineFrame(PurchaseFrame(kLacksZeny), refine, bag) == FrameOutcome::kApplied);
  CHECK_FALSE(refine.waiting());
  CHECK(refine.zeny_refused_seq() == 1);
}

TEST_CASE("Affinage PNJ : un changement de carte ferme sans rien dire", "[net][npc_refine]") {
  Inventory bag = Bag();
  NpcRefine refine = Chosen(bag);
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, kMapMoveOpcode);
  bytes.resize(22);
  CHECK(ApplyNpcRefineFrame(Frame{.opcode = kMapMoveOpcode, .bytes = bytes}, refine, bag) ==
        FrameOutcome::kUnhandled);
  CHECK_FALSE(refine.open());
  CHECK_FALSE(refine.TakeFarewell());
}

TEST_CASE("Affinage PNJ : le choix, la demande et la fermeture partent sur le fil",
          "[net][npc_refine]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Inventory bag = Bag();
  NpcRefine refine;
  REQUIRE(ApplyNpcRefineFrame(Bare(kOpenOpcode), refine, bag) == FrameOutcome::kApplied);
  REQUIRE(refine.Choose(kSwordSlot));
  ro::net::AskNpcRefineOffer(link, refine);
  const std::vector<std::uint8_t> select = server.Receive(4);
  REQUIRE(select.size() == 4);
  CHECK(ReadU16(select, 0) == kSelectOpcode);
  CHECK(ReadU16(select, 2) == kSwordSlot);

  REQUIRE(ApplyNpcRefineFrame(ListFrame(kSwordSlot, 0, true), refine, bag) ==
          FrameOutcome::kApplied);
  const ro::sim::NpcRefineAttempt attempt{.client_slot = kSwordSlot, .material_id = kOridecon};
  // Refusée : pas assez de zenys. Rien ne part.
  CHECK_FALSE(
      ro::net::RequestNpcRefine(link, refine, attempt, bag, kOreZeny - 1, true).has_value());
  CHECK_FALSE(refine.waiting());
  REQUIRE(ro::net::RequestNpcRefine(link, refine, attempt, bag, kOreZeny, true).has_value());
  CHECK(refine.waiting());
  const std::vector<std::uint8_t> request = server.Receive(9);
  REQUIRE(request.size() == 9);
  CHECK(ReadU16(request, 0) == kRequestOpcode);
  CHECK(ReadU16(request, 2) == kSwordSlot);
  CHECK(ReadU32(request, 4) == kOridecon);
  CHECK(request[8] == 0);

  refine.Close();
  ro::net::SayNpcRefineFarewell(link, refine);
  const std::vector<std::uint8_t> farewell = server.Receive(2);
  REQUIRE(farewell.size() == 2);
  CHECK(ReadU16(farewell, 0) == kCloseOpcode);
}
