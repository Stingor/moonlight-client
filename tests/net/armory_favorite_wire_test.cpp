// L'ÉTOILE DES FAVORIS ET LA COPIE D'UN SET SUR LE FIL — les commandes 15 et
// 16 de `CZ 0x0F7A`, et l'étoile qu'une entrée porte déjà.
//
// L'entrée est écrite en LITTÉRAL, octet par octet : c'est le seul moyen de
// tenir le rang du bit de l'étoile sans passer par le code qu'on éprouve.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/session_settings.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using ro::net::ApplyArmoryFrame;
using ro::net::ArmoryRequest;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint32_t kSword = 11;
// La pièce de la trame littérale.
constexpr std::uint32_t kShirt = 12;
constexpr std::uint32_t kShirtItem = 2301;
constexpr std::uint16_t kHunt = 3;
constexpr std::uint16_t kHuntCopy = 5;
constexpr std::uint32_t kStarOn = 1;
constexpr std::uint32_t kStarOff = 0;
// Ni posée ni retirée.
constexpr std::uint32_t kStarUnknown = 2;
// Une pièce dont aucune étoile n'attend : seul son sens la refuse.
constexpr std::uint32_t kIdle = 77;
// Les rangs, dans la trame littérale, des drapeaux de l'entrée et de ceux
// d'EQUIPITEM_INFO, son dernier octet.
constexpr std::size_t kEntryFlagsAt = 10;
constexpr std::size_t kItemFlagsAt = 78;
// Les drapeaux d'EQUIPITEM_INFO : identifié, abîmé, rangé à part (l'étoile).
constexpr std::uint8_t kIdentified = 0x01;
constexpr std::uint8_t kDamaged = 0x02;
constexpr std::uint8_t kStarred = 0x04;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

// UNE PIÈCE RANGÉE, `ZC 0x0F7E`, en littéral : la pièce 12, l'objet 2301
// (0x08FD), une armure identifiée ET FAVORITE.
constexpr std::array<std::uint8_t, 79> kStarredShirtFrame = {
    0x7E, 0x0F, 0x4F, 0x00,  // opcode, longueur 79
    0x0C, 0x00, 0x00, 0x00,  // piece_no 12
    0x00,                    // rangée
    0x00,                    // aucun porteur
    0x01,                    // drapeaux de l'entrée : portable ici
    // EQUIPITEM_INFO : index, ITID, type, location, WearState.
    0x00, 0x00, 0xFD, 0x08, 0x00, 0x00, 0x04, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // Les quatre cartes.
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // HireExpireDate, bindOnEquipType, wItemSpriteNumber, option_count.
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // Les cinq options de cinq octets.
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // Raffinement, grade, Flag : identifiée (0x01) et favorite (0x04).
    0x00, 0x00, 0x05};

// Une armurerie ouverte, ses pièces puis ses sets.
[[nodiscard]] Armory Opened() {
  Armory armory;
  const std::vector<ArmoryEntrySpec> entries = {
      {.piece_no = kSword, .location = ro::sim::kEquipWeapon},
      {.piece_no = kShirt, .location = ro::sim::kEquipArmor}};
  const auto count = static_cast<std::uint16_t>(entries.size());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(count, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(count)), armory) == FrameOutcome::kApplied);
  const std::vector<ArmorySetSpec> sets = {
      {.set_no = kHunt, .order = 1, .name = "Chasse", .pieces = {{1, kSword}, {4, kShirt}}}};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetListFrame(kMaxSets, sets)), armory) ==
          FrameOutcome::kApplied);
  return armory;
}

// La trame littérale, ses deux octets de drapeaux remplacés.
[[nodiscard]] std::vector<std::uint8_t> ShirtFrame(std::uint8_t entry_flags,
                                                   std::uint8_t item_flags) {
  std::vector<std::uint8_t> bytes(kStarredShirtFrame.begin(), kStarredShirtFrame.end());
  bytes[kEntryFlagsAt] = entry_flags;
  bytes[kItemFlagsAt] = item_flags;
  return bytes;
}

[[nodiscard]] ro::sim::SessionSettings Served() {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  return session;
}

}  // namespace

TEST_CASE("Armurerie, favoris : l'étoile est le bit 0x04 du drapeau d'EQUIPITEM_INFO",
          "[net][armory][favorites]") {
  Armory armory = Opened();
  REQUIRE(ApplyArmoryFrame(FrameOf(std::vector<std::uint8_t>(kStarredShirtFrame.begin(),
                                                             kStarredShirtFrame.end())),
                           armory) == FrameOutcome::kApplied);
  const ro::sim::ArmoryPiece* shirt = armory.Find(kShirt);
  REQUIRE(shirt != nullptr);
  CHECK(shirt->item.item_id == kShirtItem);
  CHECK(shirt->item.favorite);
  CHECK(shirt->item.identified);
  CHECK_FALSE(shirt->item.damaged);

  // Abîmée, sans étoile : le bit voisin n'est pas l'étoile.
  REQUIRE(ApplyArmoryFrame(FrameOf(ShirtFrame(0x01, kIdentified | kDamaged)), armory) ==
          FrameOutcome::kApplied);
  shirt = armory.Find(kShirt);
  REQUIRE(shirt != nullptr);
  CHECK_FALSE(shirt->item.favorite);
  CHECK(shirt->item.damaged);

  // Le même bit dans les drapeaux DE L'ENTRÉE n'est pas l'étoile non plus.
  REQUIRE(ApplyArmoryFrame(FrameOf(ShirtFrame(0x01 | kStarred, kIdentified)), armory) ==
          FrameOutcome::kApplied);
  shirt = armory.Find(kShirt);
  REQUIRE(shirt != nullptr);
  CHECK_FALSE(shirt->item.favorite);
}

TEST_CASE("Armurerie : une pièce ailleurs dit qu'elle est dans le storage ou le cart",
          "[net][armory]") {
  constexpr std::size_t kWhereAt = 8;
  constexpr std::uint8_t kAway = 2;
  const auto parked_by = [](std::uint8_t where, std::uint8_t entry_flags) {
    Armory armory = Opened();
    std::vector<std::uint8_t> bytes = ShirtFrame(entry_flags, kIdentified);
    bytes[kWhereAt] = where;
    REQUIRE(ApplyArmoryFrame(FrameOf(bytes), armory) == FrameOutcome::kApplied);
    const ro::sim::ArmoryPiece* shirt = armory.Find(kShirt);
    REQUIRE(shirt != nullptr);
    return shirt->parked;
  };
  CHECK(parked_by(kAway, ro::net::kArmoryInStorageFlag) == ro::sim::ArmoryParked::kStorage);
  CHECK(parked_by(kAway, ro::net::kArmoryInCartFlag) == ro::sim::ArmoryParked::kCart);
  CHECK(parked_by(kAway, 0x00) == ro::sim::ArmoryParked::kNowhere);
  // Une pièce rangée n'est nulle part ailleurs, quel que soit le bit.
  CHECK(parked_by(0x00, ro::net::kArmoryInStorageFlag) == ro::sim::ArmoryParked::kNowhere);
}

TEST_CASE("Armurerie, favoris : l'étoile part octet pour octet, désignée par sa pièce",
          "[net][armory][favorites]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  const ro::sim::SessionSettings session = Served();
  Armory armory = Opened();
  const auto request = [&](const ArmoryRequest& asked) {
    return ro::net::RequestArmory(link, session, armory, asked, kNowMs).has_value();
  };
  constexpr std::size_t kPlaced = ro::proto::CzMoonlightArmoryCmdPiece::kWireSize;

  REQUIRE(request({.command = ArmoryCommand::kFavorite, .arg = kStarOn, .piece_no = kSword}));
  CHECK(server.Receive(kPlaced) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 13, 0, 15, 1, 0, 0, 0, kSword, 0, 0, 0});
  // UNE AUTRE PIÈCE part pendant que la première attend.
  REQUIRE(request({.command = ArmoryCommand::kFavorite, .arg = kStarOff, .piece_no = kShirt}));
  CHECK(server.Receive(kPlaced) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 13, 0, 15, 0, 0, 0, 0, kShirt, 0, 0, 0});
  CHECK(armory.InFlight(ArmoryCommand::kFavorite, kSword));
  CHECK(armory.InFlight(ArmoryCommand::kFavorite, kShirt));
  // L'étoile ne retient aucun autre geste sur la pièce.
  CHECK_FALSE(armory.PiecePending(kSword));

  // La même pièce, même dans l'autre sens, attend son verdict ; ni une pièce
  // nulle ni un sens inconnu ne partent.
  CHECK_FALSE(request({.command = ArmoryCommand::kFavorite, .arg = kStarOff, .piece_no = kSword}));
  CHECK_FALSE(request({.command = ArmoryCommand::kFavorite, .arg = kStarOn}));
  CHECK_FALSE(
      request({.command = ArmoryCommand::kFavorite, .arg = kStarUnknown, .piece_no = kIdle}));
  CHECK(armory.orders().size() == 2);
  constexpr int kSilenceMs = 150;
  CHECK(server.Receive(1, kSilenceMs).empty());

  // LE VERDICT REND LA PIÈCE, et lève sa commande — refusé aussi.
  REQUIRE(ApplyArmoryFrame(
              FrameOf(ArmoryVerdictFrame(
                  {.cmd = Wire(ArmoryCommand::kFavorite), .arg = kStarOn, .piece_no = kSword})),
              armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kFavorite, kSword));
  CHECK(armory.InFlight(ArmoryCommand::kFavorite, kShirt));
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kFavorite),
                                                       .result = Wire(ArmoryResult::kPieceAway),
                                                       .arg = kStarOff,
                                                       .piece_no = kShirt})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.orders().empty());
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->result == ArmoryResult::kPieceAway);
  CHECK(armory.last_verdict()->arg == kStarOff);
}

TEST_CASE("Armurerie, sets : la copie part octet pour octet", "[net][armory][sets]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  const ro::sim::SessionSettings session = Served();
  Armory armory = Opened();
  const auto request = [&](const ArmoryRequest& asked) {
    return ro::net::RequestArmory(link, session, armory, asked, kNowMs).has_value();
  };
  constexpr std::size_t kNamed = ro::proto::CzMoonlightArmoryCmdName::kWireSize;

  CHECK_FALSE(request({.command = ArmoryCommand::kSetCopy, .arg = kHunt}));
  CHECK_FALSE(request({.command = ArmoryCommand::kSetCopy,
                       .arg = kHunt,
                       .set_name = std::string(ro::net::kArmorySetNameSize + 1, 'x')}));
  REQUIRE(request({.command = ArmoryCommand::kSetCopy, .arg = kHunt, .set_name = "Bis"}));
  std::vector<std::uint8_t> expected = {0x7A, 0x0F, 33, 0, 16, kHunt, 0, 0, 0, 'B', 'i', 's'};
  expected.resize(kNamed, 0);
  CHECK(server.Receive(kNamed) == expected);
  // Le set copié se grise le temps de la copie.
  CHECK(armory.SetPending(kHunt));
  CHECK(armory.InFlight(ArmoryCommand::kSetCopy, kHunt));

  // Le verdict rend le numéro de la copie et les places copiées.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetCopy),
                                                       .arg = kHunt,
                                                       .piece_no = kHuntCopy,
                                                       .count = 2})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.orders().empty());
  CHECK_FALSE(armory.SetPending(kHunt));
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->piece_no == kHuntCopy);
  CHECK(armory.last_verdict()->count == 2);
}
