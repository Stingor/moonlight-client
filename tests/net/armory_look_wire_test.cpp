// LA COLLECTION DE LOOKS SUR LE FIL — `ZC 0x0F84` et `0x0F85`, la commande 14
// de `CZ 0x0F7A` et la règle 39 — et ce que `sim::Armory` en garde.
//
// Les trames sont bâties octet par octet d'après « Le dessin arrêté du lot 12 a »
// du plan, pas par l'encodeur engendré. Une trame mal formée n'applique RIEN :
// la révision de la collection le prouve, elle ne bouge pas.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/server_rules.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/session_settings.h"
#include "ro/sim/world.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/wire_bytes.h"

using ro::net::ApplyArmoryFrame;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryLookListFrame;
using ro::test_support::ArmoryLookOpenedFrame;
using ro::test_support::ArmoryLookSpec;
using ro::test_support::FrameOf;
using ro::test_support::kArmoryLookAcquiredWire;
using ro::test_support::kArmoryLookGarmentWire;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint32_t kHat = 19500;
constexpr std::uint32_t kAura = 19600;
constexpr std::uint32_t kCape = 20500;
constexpr std::uint16_t kHatSprite = 300;
constexpr std::uint16_t kCapeSprite = 60;
// Un bit qu'aucun look ne connaît.
constexpr std::uint8_t kUnknownLookFlag = 0x04;
// [op:2][len:2][total:2][acquired:2][first:2][count:2], puis 7 par look.
constexpr std::size_t kLookListHead = 12;
constexpr std::size_t kLookEntry = 7;
// Les comptes qu'une trame menteuse écrit pour ses trois looks.
constexpr std::uint16_t kOneTooMany = 4;
constexpr std::uint16_t kOneTooFew = 2;
constexpr std::uint16_t kOnlyOne = 1;

const std::vector<ArmoryLookSpec> kThreeLooks = {
    {.item_id = kHat, .sprite = kHatSprite, .flags = kArmoryLookAcquiredWire},
    {.item_id = kAura, .sprite = 0, .flags = 0},
    {.item_id = kCape, .sprite = kCapeSprite, .flags = kArmoryLookGarmentWire}};

[[nodiscard]] Armory Opened() {
  Armory armory;
  const std::vector<ArmoryEntrySpec> entries = {
      {.piece_no = 1, .item_id = kHat, .location = ro::sim::kEquipCostumeHeadTop}};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(1, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(1)), armory) == FrameOutcome::kApplied);
  REQUIRE(armory.open());
  return armory;
}

[[nodiscard]] ro::sim::SessionSettings Served(bool looks) {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  session.armory_looks_served = looks;
  return session;
}

// La trame, sa longueur réécrite après qu'un essai l'a retaillée.
[[nodiscard]] std::vector<std::uint8_t> Resealed(std::vector<std::uint8_t> bytes) {
  return ro::test_support::Sealed(std::move(bytes));
}

}  // namespace

TEST_CASE("Looks : un morceau de la collection se lit octet pour octet", "[net][armory][looks]") {
  const std::vector<std::uint8_t> frame = ArmoryLookListFrame(5, 1, 0, kThreeLooks);
  // La disposition même : l'opcode, la longueur, l'en-tête, puis 7 par look.
  REQUIRE(frame.size() == kLookListHead + kThreeLooks.size() * kLookEntry);
  CHECK(frame[0] == 0x84);
  CHECK(frame[1] == 0x0F);
  CHECK(static_cast<std::size_t>(frame[2]) == frame.size());
  // Le premier look : 19500 = 0x4C2C, sprite 300 = 0x012C, acquis.
  const std::array<std::uint8_t, kLookEntry> first = {0x2C, 0x4C, 0, 0, 0x2C, 0x01, 0x01};
  const std::span<const std::uint8_t> entry =
      std::span<const std::uint8_t>(frame).subspan(kLookListHead, kLookEntry);
  CHECK(std::vector<std::uint8_t>(entry.begin(), entry.end()) ==
        std::vector<std::uint8_t>(first.begin(), first.end()));

  const auto chunk = ro::net::DecodeArmoryLookList(frame);
  REQUIRE(chunk.has_value());
  CHECK(chunk->total == 5);
  CHECK(chunk->acquired == 1);
  CHECK(chunk->first == 0);
  REQUIRE(chunk->looks.size() == 3);
  CHECK(chunk->looks[0].item_id == kHat);
  CHECK(chunk->looks[0].sprite == kHatSprite);
  CHECK(chunk->looks[0].acquired);
  CHECK_FALSE(chunk->looks[0].garment);
  CHECK(chunk->looks[1].sprite == 0);
  CHECK_FALSE(chunk->looks[1].acquired);
  CHECK(chunk->looks[2].garment);
  CHECK_FALSE(chunk->looks[2].acquired);

  // Une collection vide est une trame sans entrée.
  const auto empty = ro::net::DecodeArmoryLookList(ArmoryLookListFrame(0, 0, 0, {}));
  REQUIRE(empty.has_value());
  CHECK(empty->looks.empty());
}

TEST_CASE("Looks : un morceau qui ment ne se lit pas", "[net][armory][looks]") {
  // Un compte qui ne répond pas à la queue.
  CHECK_FALSE(
      ro::net::DecodeArmoryLookList(ArmoryLookListFrame(5, 0, 0, kThreeLooks, kOneTooMany)));
  CHECK_FALSE(ro::net::DecodeArmoryLookList(ArmoryLookListFrame(5, 0, 0, kThreeLooks, kOneTooFew)));
  // Un morceau au-delà du total.
  CHECK_FALSE(ro::net::DecodeArmoryLookList(ArmoryLookListFrame(4, 0, 2, kThreeLooks)));
  // Un drapeau inconnu, un look sans objet.
  std::vector<ArmoryLookSpec> odd = kThreeLooks;
  odd[1].flags = kUnknownLookFlag;
  CHECK_FALSE(ro::net::DecodeArmoryLookList(ArmoryLookListFrame(5, 0, 0, odd)));
  odd = kThreeLooks;
  odd[1].item_id = 0;
  CHECK_FALSE(ro::net::DecodeArmoryLookList(ArmoryLookListFrame(5, 0, 0, odd)));
  // Une entrée tronquée, la longueur pourtant juste.
  std::vector<std::uint8_t> cut = ArmoryLookListFrame(5, 0, 0, kThreeLooks);
  cut.pop_back();
  CHECK_FALSE(ro::net::DecodeArmoryLookList(Resealed(cut)));
  // Une longueur écrite qui contredit la trame.
  std::vector<std::uint8_t> liar = ArmoryLookListFrame(5, 0, 0, kThreeLooks);
  liar.push_back(0);
  CHECK_FALSE(ro::net::DecodeArmoryLookList(liar));
}

TEST_CASE("Looks : les looks ouverts se lisent, et un compte qui ment non",
          "[net][armory][looks]") {
  const std::array<std::uint32_t, 2> opened = {kAura, kCape};
  const std::vector<std::uint8_t> frame = ArmoryLookOpenedFrame(3, opened);
  // [op:2][len:2][acquired:2][count:2] puis 4 par objet.
  constexpr std::size_t kOpenedHead = 8;
  REQUIRE(frame.size() == kOpenedHead + opened.size() * sizeof(std::uint32_t));
  CHECK(frame[0] == 0x85);
  CHECK(frame[1] == 0x0F);
  const auto decoded = ro::net::DecodeArmoryLooksOpened(frame);
  REQUIRE(decoded.has_value());
  CHECK(decoded->acquired == 3);
  CHECK(decoded->item_ids == std::vector<std::uint32_t>{kAura, kCape});

  std::vector<std::uint8_t> liar = frame;
  liar[6] = 3;
  CHECK_FALSE(ro::net::DecodeArmoryLooksOpened(liar));
  const std::array<std::uint32_t, 1> nothing = {0};
  CHECK_FALSE(ro::net::DecodeArmoryLooksOpened(ArmoryLookOpenedFrame(1, nothing)));
}

TEST_CASE("Looks : la collection s'applique armurerie tenue, en morceaux", "[net][armory][looks]") {
  // Armurerie fermée : la trame est comprise, et ignorée.
  Armory closed;
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 1, 0, kThreeLooks)), closed) ==
        FrameOutcome::kIgnored);
  CHECK(closed.looks().looks().empty());

  Armory armory = Opened();
  const std::vector<ArmoryLookSpec> head(kThreeLooks.begin(), kThreeLooks.begin() + 2);
  const std::vector<ArmoryLookSpec> tail(kThreeLooks.begin() + 2, kThreeLooks.end());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 1, 0, head)), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().receiving());
  CHECK_FALSE(armory.looks().complete());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 1, 2, tail)), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().complete());
  CHECK(armory.looks().total() == 3);
  CHECK(armory.looks().acquired() == 1);

  // Une trame mal formée n'applique rien.
  const std::uint32_t revision = armory.looks().revision();
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 1, 0, kThreeLooks, kOnlyOne)), armory) ==
        FrameOutcome::kUndecodable);
  CHECK(armory.looks().revision() == revision);
  CHECK(armory.looks().complete());

  // Un geste ouvre la cape.
  const std::array<std::uint32_t, 1> cape = {kCape};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookOpenedFrame(2, cape)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(armory.looks().Find(kCape) != nullptr);
  CHECK(armory.looks().Find(kCape)->acquired);
  CHECK(armory.looks().acquired() == 2);

  // Une nouvelle liste repart du rang zéro et remplace l'ancienne.
  REQUIRE(ApplyArmoryFrame(
              FrameOf(ArmoryLookListFrame(1, 0, 0, std::span<const ArmoryLookSpec>(head).first(1))),
              armory) == FrameOutcome::kApplied);
  CHECK(armory.looks().complete());
  CHECK(armory.looks().looks().size() == 1);
}

TEST_CASE("Looks : des looks ouverts sans geste ni demande s'appliquent à la liste tenue",
          "[net][armory][looks]") {
  const std::array<std::uint32_t, 1> cape = {kCape};

  // Avant la prise de l'armurerie, au moment où le serveur relit la
  // collection : la trame est comprise, et ignorée.
  Armory closed;
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryLookOpenedFrame(2, cape)), closed) ==
        FrameOutcome::kIgnored);
  CHECK(closed.looks().acquired() == 0);

  // Armurerie tenue, collection jamais demandée : rien n'est suivi, ni la
  // liste ni son compte, et rien n'est rompu.
  Armory armory = Opened();
  REQUIRE(armory.orders().empty());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookOpenedFrame(2, cape)), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().looks().empty());
  CHECK(armory.looks().acquired() == 0);
  CHECK_FALSE(armory.looks().broken());
  CHECK_FALSE(armory.looks().complete());

  // La liste demandée plus tard porte déjà l'état du serveur.
  std::vector<ArmoryLookSpec> served = kThreeLooks;
  served[2].flags = static_cast<std::uint8_t>(kArmoryLookAcquiredWire | kArmoryLookGarmentWire);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 2, 0, served)), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().complete());
  CHECK(armory.looks().acquired() == 2);

  // Le rattrapage du staff, seul, sans commande en vol ni verdict qui suive.
  const std::array<std::uint32_t, 1> aura = {kAura};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookOpenedFrame(3, aura)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(armory.looks().Find(kAura) != nullptr);
  CHECK(armory.looks().Find(kAura)->acquired);
  CHECK(armory.looks().acquired() == 3);
  CHECK(armory.looks().complete());
  CHECK(armory.orders().empty());

  // Une nouvelle prise relit la collection avant son verdict : la liste tenue
  // reste entière, et un look déjà acquis ne compte pas deux fois.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookOpenedFrame(3, cape)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(1, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().complete());
  CHECK(armory.looks().looks().size() == 3);
  CHECK(armory.looks().acquired() == 3);
}

TEST_CASE("Looks : la règle 39 annonce la collection", "[net][armory][looks][rules]") {
  ro::sim::World world;
  CHECK_FALSE(world.session().armory_looks_served);
  ro::proto::ZcMoonlightServerRules told;
  told.rules = {
      {.key = static_cast<std::uint16_t>(ro::net::ServerRuleKey::kArmoryLooks), .value = 1}};
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().armory_looks_served);
  // Nulle : pas de collection.
  told.rules[0].value = 0;
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK_FALSE(world.session().armory_looks_served);
}

TEST_CASE("Looks : la demande ne part qu'avec la règle et l'armurerie tenue",
          "[net][armory][looks]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  constexpr int kSilenceMs = 150;

  // Sans la règle 39 : rien ne part.
  Armory armory = Opened();
  const auto unserved =
      ro::net::RequestArmory(link, Served(false), armory, ArmoryCommand::kLooks, 0, kNowMs);
  REQUIRE_FALSE(unserved.has_value());
  CHECK(unserved.error().code == ro::core::ErrorCode::kUnsupportedVersion);
  // Armurerie non tenue : rien ne part.
  Armory closed;
  CHECK_FALSE(ro::net::RequestArmory(link, Served(true), closed, ArmoryCommand::kLooks, 0, kNowMs));
  CHECK(server.Receive(ArmoryCommandFrame(0, 0).size(), kSilenceMs).empty());

  // Les deux : la commande 14 part, son argument nul.
  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kLooks, 7, kNowMs));
  CHECK(server.Receive(ArmoryCommandFrame(0, 0).size()) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 14, 0, 0, 0, 0});
  CHECK(armory.InFlight(ArmoryCommand::kLooks, 0));
}
