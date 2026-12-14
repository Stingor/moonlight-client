// L'ATELIER, décodé — et ses quatre réponses, sur le fil.
//
// 🔴 CE BANC PORTE CE QU'AUCUNE SESSION NE MONTRERAIT VITE :
//
//   · la liste de fabrication du genre des flèches répond par le paquet des
//     flèches, QUEL QUE SOIT l'opcode qui l'a portée ;
//   · une réponse d'affinage hors des quatre connues n'a AUCUN effet ;
//   · l'annulation de la forge est ZÉRO, celle des deux autres chemins moins un ;
//   · ce que le joueur envoie — skill, objet — se note au départ, et l'objet se
//     résout PAR SA PLACE avant que le serveur ne le consomme.

#include "ro/net/craft_session.h"

#include <cstdint>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/proto/manual_packets.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/actor.h"
#include "ro/sim/craft_effect.h"
#include "ro/sim/craft_session.h"
#include "ro/sim/inventory.h"
#include "ro/sim/world.h"

#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/wire_bytes.h"

using ro::net::ApplyCraftFrame;
using ro::net::Frame;
using ro::net::FrameOutcome;
using ro::sim::MakeListKind;
using ro::sim::RefineOutcome;
using ro::sim::World;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::PutU16;
using ro::test_support::PutU32;
using ro::test_support::ReadU16;
using ro::test_support::ReadU32;

namespace {

constexpr std::uint32_t kIronArrow = 1770;
constexpr std::uint32_t kSteelArrow = 1753;
constexpr std::uint32_t kRedPotion = 501;
constexpr std::uint32_t kSword = 1101;
constexpr std::uint32_t kPhracon = 1010;
constexpr std::uint16_t kFirstCard = 4001;
constexpr std::uint32_t kNowMs = 5'000;
constexpr std::uint32_t kPlayerId = 2'000'001;

// Le joueur en vue, pour qu'un effet ait quelqu'un sur qui paraître.
void SpawnPlayer(World& world) {
  ro::sim::Actor actor;
  actor.id = kPlayerId;
  actor.kind = ro::sim::ActorKind::kPlayer;
  world.Spawn(std::move(actor));
  world.set_player_id(kPlayerId);
}

[[nodiscard]] Frame MakeAnswer(std::uint16_t code, std::uint32_t item_id) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcAckReqmakingitem::kOpcode);
  PutU16(bytes, code);
  PutU32(bytes, item_id);
  return Frame{.opcode = ro::proto::ZcAckReqmakingitem::kOpcode, .bytes = bytes};
}

// L'effet que porte le joueur, ou zéro.
[[nodiscard]] std::uint32_t PlayerEffect(const World& world) {
  const ro::sim::Actor* player = world.player();
  if (player == nullptr || player->effects.empty()) {
    return 0;
  }
  return player->effects.back().id;
}

// Une liste à longueur variable : l'opcode, la longueur, un en-tête propre, puis
// les entrées.
[[nodiscard]] Frame ListFrame(std::uint16_t opcode, const std::vector<std::uint8_t>& head,
                              const std::vector<std::uint8_t>& entries) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, opcode);
  PutU16(bytes, static_cast<std::uint16_t>(4 + head.size() + entries.size()));
  bytes.insert(bytes.end(), head.begin(), head.end());
  bytes.insert(bytes.end(), entries.begin(), entries.end());
  return Frame{.opcode = opcode, .bytes = bytes};
}

[[nodiscard]] std::vector<std::uint8_t> Ids(const std::vector<std::uint32_t>& ids) {
  std::vector<std::uint8_t> bytes;
  for (const std::uint32_t id : ids) {
    PutU32(bytes, id);
  }
  return bytes;
}

}  // namespace

TEST_CASE("Atelier : la liste des flèches se lit, avec le genre des flèches", "[net][atelier]") {
  World world;
  const Frame frame =
      ListFrame(ro::proto::ZcMakingarrowList::kOpcode, {}, Ids({kIronArrow, kSteelArrow}));
  REQUIRE(ApplyCraftFrame(frame, world, kNowMs) == FrameOutcome::kApplied);
  const ro::sim::MakeList& list = world.craft().make_list();
  CHECK(list.kind == MakeListKind::kArrow);
  CHECK(list.make_type == ro::sim::kArrowMakeType);
  CHECK(list.item_ids == std::vector<std::uint32_t>{kIronArrow, kSteelArrow});
  CHECK(world.craft().make_list_seq() == 1);
}

TEST_CASE("Atelier : le genre des flèches choisit la réponse, pas l'opcode", "[net][atelier]") {
  World world;
  std::vector<std::uint8_t> head;
  PutU16(head, ro::sim::kArrowMakeType);
  REQUIRE(ApplyCraftFrame(ListFrame(ro::proto::ZcMakingitemList::kOpcode, head, Ids({kIronArrow})),
                          world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.craft().make_list().kind == MakeListKind::kArrow);

  std::vector<std::uint8_t> cooking;
  PutU16(cooking, ro::sim::kCookingMakeType);
  REQUIRE(ApplyCraftFrame(ListFrame(ro::proto::ZcMakingitemList::kOpcode, cooking, {}), world,
                          kNowMs) == FrameOutcome::kApplied);
  CHECK(world.craft().make_list().kind == MakeListKind::kMaking);
  CHECK(world.craft().make_list().make_type == ro::sim::kCookingMakeType);
  CHECK(world.craft().make_list().item_ids.empty());
  CHECK(world.craft().make_list_seq() == 2);
}

TEST_CASE("Atelier : la liste de forge ne garde que les objets", "[net][atelier]") {
  World world;
  // Seize octets par entrée : l'objet, puis trois matériaux toujours nuls.
  std::vector<std::uint8_t> entries = Ids({kRedPotion, 0, 0, 0, kSword, 0, 0, 0});
  REQUIRE(ApplyCraftFrame(ListFrame(ro::proto::ZcMakableitemlist::kOpcode, {}, entries), world,
                          kNowMs) == FrameOutcome::kApplied);
  CHECK(world.craft().make_list().kind == MakeListKind::kProduce);
  CHECK(world.craft().make_list().item_ids == std::vector<std::uint32_t>{kRedPotion, kSword});
}

TEST_CASE("Atelier : le résultat d'une fabrication, pair pour la réussite", "[net][atelier]") {
  World world;
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcAckReqmakingitem::kOpcode);
  PutU16(bytes, 3);
  PutU32(bytes, kRedPotion);
  REQUIRE(ApplyCraftFrame(Frame{.opcode = ro::proto::ZcAckReqmakingitem::kOpcode, .bytes = bytes},
                          world, kNowMs) == FrameOutcome::kApplied);
  CHECK_FALSE(world.craft().make_result().succeeded());
  CHECK(world.craft().make_result().item_id == kRedPotion);
  CHECK(world.craft().make_result_seq() == 1);
}

TEST_CASE("Atelier : la réponse d'une fabrication sème son effet sur le joueur", "[net][atelier]") {
  // 🔴 SUR SOI, L'EFFET DIVERS DE LA ZONE NE MONTRE RIEN : c'est cette réponse,
  // qui ne va qu'au fabricant, qui fait paraître la réussite ou l'échec.
  World world;
  SpawnPlayer(world);
  REQUIRE(ApplyCraftFrame(MakeAnswer(2, kRedPotion), world, kNowMs) == FrameOutcome::kApplied);
  REQUIRE(PlayerEffect(world) == ro::sim::kPharmacySucceededEffect);
  CHECK(world.player()->effects.back().since_ms == kNowMs);
  REQUIRE(ApplyCraftFrame(MakeAnswer(3, kRedPotion), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(PlayerEffect(world) == ro::sim::kPharmacyFailedEffect);
  REQUIRE(ApplyCraftFrame(MakeAnswer(0, kSword), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(PlayerEffect(world) == ro::sim::kRefineSucceededEffect);
  REQUIRE(ApplyCraftFrame(MakeAnswer(1, kSword), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(PlayerEffect(world) == ro::sim::kRefineFailedEffect);

  // Un code hors des quatre paires ne montre rien.
  World quiet;
  SpawnPlayer(quiet);
  REQUIRE(ApplyCraftFrame(MakeAnswer(8, kRedPotion), quiet, kNowMs) == FrameOutcome::kApplied);
  CHECK(PlayerEffect(quiet) == 0);
}

TEST_CASE("Atelier : la réponse d'une forge retire ses emplacements du sac", "[net][atelier]") {
  // 🔴 LE SERVEUR NE LE DIT PAS : il retire un Star Crumb par emplacement et
  // une seule pierre élémentaire, sans paquet de retrait. Sans ce retrait, le
  // sac en montre un de trop, et une série repart avec un matériau que le
  // serveur n'a plus — il le saute sans un mot.
  constexpr std::uint32_t kStarCrumb = 1000;
  constexpr std::uint32_t kFlameHeart = 994;
  constexpr std::uint32_t kGreatNature = 997;
  constexpr std::uint16_t kFirstStarSlot = 3;
  constexpr std::uint16_t kSecondStarSlot = 9;
  constexpr std::uint16_t kFlameSlot = 5;
  constexpr std::uint16_t kNatureSlot = 6;
  World world;
  world.inventory().Put(
      ro::sim::InventoryItem{.client_slot = kFirstStarSlot, .item_id = kStarCrumb, .amount = 1});
  world.inventory().Put(
      ro::sim::InventoryItem{.client_slot = kSecondStarSlot, .item_id = kStarCrumb, .amount = 4});
  world.inventory().Put(
      ro::sim::InventoryItem{.client_slot = kFlameSlot, .item_id = kFlameHeart, .amount = 2});
  world.inventory().Put(
      ro::sim::InventoryItem{.client_slot = kNatureSlot, .item_id = kGreatNature, .amount = 2});

  // Deux étoiles et deux pierres posées : deux étoiles et UNE pierre partent.
  world.craft().NoteForgeSent({kStarCrumb, kFlameHeart, kGreatNature});
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcAckReqmakingitem::kOpcode);
  PutU16(bytes, 1);
  PutU32(bytes, kSword);
  const Frame answer{.opcode = ro::proto::ZcAckReqmakingitem::kOpcode, .bytes = bytes};
  REQUIRE(ApplyCraftFrame(answer, world, kNowMs) == FrameOutcome::kApplied);

  // La première pile, celle de la plus petite case, se vide la première.
  CHECK(world.inventory().Find(kFirstStarSlot) == nullptr);
  CHECK(world.inventory().Find(kSecondStarSlot)->amount == 4);
  CHECK(world.inventory().Find(kFlameSlot)->amount == 1);
  CHECK(world.inventory().Find(kNatureSlot)->amount == 2);

  // La demande est soldée : une seconde réponse ne retire plus rien.
  REQUIRE(ApplyCraftFrame(answer, world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.inventory().Find(kSecondStarSlot)->amount == 4);

  // Une liste neuve oublie une demande restée sans réponse.
  world.craft().NoteForgeSent({kStarCrumb, 0, 0});
  world.craft().TellMakeList(ro::sim::MakeList{.kind = ro::sim::MakeListKind::kProduce});
  REQUIRE(ApplyCraftFrame(answer, world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.inventory().Find(kSecondStarSlot)->amount == 4);
}

TEST_CASE("Atelier : la maîtrise culinaire de ce serveur", "[net][atelier]") {
  World world;
  CHECK(world.craft().cook_mastery() == -1);
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, ro::proto::ZcMoonlightCookMastery::kOpcode);
  PutU16(bytes, ro::proto::ZcMoonlightCookMastery::kWireSize);
  PutU16(bytes, 812);
  REQUIRE(
      ApplyCraftFrame(Frame{.opcode = ro::proto::ZcMoonlightCookMastery::kOpcode, .bytes = bytes},
                      world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.craft().cook_mastery() == 812);
}

TEST_CASE("Atelier : la liste d'affinage porte place, raffinement et cartes", "[net][atelier]") {
  World world;
  std::vector<std::uint8_t> entry;
  PutU16(entry, 7);
  PutU32(entry, kSword);
  entry.push_back(4);
  PutU32(entry, kFirstCard);
  PutU32(entry, 0);
  PutU32(entry, 0);
  PutU32(entry, 0);
  REQUIRE(entry.size() == ro::proto::ZcNotifyWeaponitemlistSub::kWireSize);
  REQUIRE(ApplyCraftFrame(ListFrame(ro::proto::ZcNotifyWeaponitemlist::kOpcode, {}, entry), world,
                          kNowMs) == FrameOutcome::kApplied);
  const auto& weapons = world.craft().refine_list();
  REQUIRE(weapons.size() == 1);
  CHECK(weapons[0].index == 7);
  CHECK(weapons[0].item_id == kSword);
  CHECK(weapons[0].refine == 4);
  CHECK(weapons[0].cards[0] == kFirstCard);
}

TEST_CASE("Atelier : une réponse d'affinage inconnue n'a aucun effet", "[net][atelier]") {
  World world;
  const auto answer = [&](std::int32_t result, std::uint32_t item_id) {
    std::vector<std::uint8_t> bytes;
    PutU16(bytes, ro::proto::ZcAckWeaponrefine::kOpcode);
    PutU32(bytes, static_cast<std::uint32_t>(result));
    PutU32(bytes, item_id);
    return ApplyCraftFrame(Frame{.opcode = ro::proto::ZcAckWeaponrefine::kOpcode, .bytes = bytes},
                           world, kNowMs);
  };
  // 🔴 POUR UN MINERAI MANQUANT, L'OBJET EST LE MINERAI.
  REQUIRE(answer(3, kPhracon) == FrameOutcome::kApplied);
  CHECK(world.craft().refine_result().outcome == RefineOutcome::kMissingOre);
  CHECK(world.craft().refine_result().item_id == kPhracon);
  CHECK(answer(4, kSword) == FrameOutcome::kIgnored);
  CHECK(world.craft().refine_result_seq() == 1);
}

TEST_CASE("Atelier : les quatre réponses, octet par octet", "[net][atelier]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  REQUIRE(ro::net::RequestMakeArrow(link, ro::net::kMakeCancelItem).has_value());
  const std::vector<std::uint8_t> arrow = server.Receive(ro::proto::CzReqMakingarrow::kWireSize);
  REQUIRE(arrow.size() == ro::proto::CzReqMakingarrow::kWireSize);
  CHECK(ReadU16(arrow, 0) == 0x01AE);
  CHECK(ReadU32(arrow, 2) == 0xFFFFFFFFU);

  // ⚠ LE GENRE PRÉCÈDE L'OBJET.
  REQUIRE(ro::net::RequestMakeItem(link, ro::sim::kCookingMakeType, kRedPotion).has_value());
  const std::vector<std::uint8_t> making = server.Receive(ro::proto::CzReqMakingitem::kWireSize);
  REQUIRE(making.size() == ro::proto::CzReqMakingitem::kWireSize);
  CHECK(ReadU16(making, 0) == 0x025B);
  CHECK(ReadU16(making, 2) == ro::sim::kCookingMakeType);
  CHECK(ReadU32(making, 4) == kRedPotion);

  ro::sim::CraftSession craft;
  REQUIRE(ro::net::RequestProduce(link, craft, kSword, {1000, 994, 0}).has_value());
  const std::vector<std::uint8_t> produce = server.Receive(ro::proto::CzReqmakingitem::kWireSize);
  REQUIRE(produce.size() == ro::proto::CzReqmakingitem::kWireSize);
  CHECK(ReadU16(produce, 0) == 0x018E);
  CHECK(ReadU32(produce, 2) == kSword);
  CHECK(ReadU32(produce, 6) == 1000);
  CHECK(ReadU32(produce, 10) == 994);
  CHECK(ReadU32(produce, 14) == 0);
  // Les emplacements partis se retiennent ; l'annulation les oublie.
  CHECK(craft.TakeForgeExtras() == ro::sim::ForgeExtras{1000, 994, 0});
  REQUIRE(ro::net::RequestProduce(link, craft, kSword, {1000, 0, 0}).has_value());
  REQUIRE(ro::net::RequestProduce(link, craft, 0, {1000, 0, 0}).has_value());
  CHECK(craft.TakeForgeExtras() == ro::sim::ForgeExtras{});
  static_cast<void>(server.Receive(ro::proto::CzReqmakingitem::kWireSize));
  static_cast<void>(server.Receive(ro::proto::CzReqmakingitem::kWireSize));

  REQUIRE(ro::net::RequestWeaponRefine(link, ro::net::kWeaponRefineCancel).has_value());
  const std::vector<std::uint8_t> refine = server.Receive(6);
  REQUIRE(refine.size() == 6);
  CHECK(ReadU16(refine, 0) == 0x0222);
  CHECK(ReadU32(refine, 2) == 0xFFFFFFFFU);
}

TEST_CASE("Atelier : ce que le joueur envoie se note au départ", "[net][atelier]") {
  World world;
  constexpr std::uint16_t kFurnaceSlot = 12;
  constexpr std::uint32_t kMiniFurnace = 612;
  world.inventory().Put(
      ro::sim::InventoryItem{.client_slot = kFurnaceSlot, .item_id = kMiniFurnace, .amount = 5});

  std::vector<std::uint8_t> cast;
  PutU16(cast, ro::proto::SkillOnTargetRequest::kOpcode);
  PutU16(cast, 10);
  PutU16(cast, 147);
  PutU32(cast, 2000000);
  ro::net::ObserveCraftTrigger(cast, world, 1234);
  CHECK(world.craft().last_cast().id == 147);
  CHECK(world.craft().last_cast().level == 10);
  CHECK(world.craft().last_cast().at_ms == 1234);

  std::vector<std::uint8_t> use;
  PutU16(use, ro::proto::UseItemRequest::kOpcode);
  PutU16(use, kFurnaceSlot);
  PutU32(use, 2000000);
  ro::net::ObserveCraftTrigger(use, world, 5678);
  CHECK(world.craft().last_use_item() == kMiniFurnace);
  CHECK(world.craft().last_use().at_ms == 5678);
}
