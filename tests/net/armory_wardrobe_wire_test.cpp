// LA GARDE-ROBE SUR LE FIL — la règle 41, le drapeau de `LOOKS`, les commandes
// 22 à 24 de `CZ 0x0F7A`, les bits neufs de `ZC 0x0F84` et la trame
// `ZC 0x0F88` — et ce que `sim::Armory` en garde.
//
// Les octets attendus sont ceux du protocole du lot 27 du serveur, recopiés à
// la main : une commande qui ne les reproduit pas serait lue autrement.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/server_rules.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/session_settings.h"
#include "ro/sim/world.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/wire_bytes.h"

using ro::net::ApplyArmoryFrame;
using ro::net::ArmoryRequest;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLookPlace;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryLookListFrame;
using ro::test_support::ArmoryLookSpec;
using ro::test_support::ArmoryLookWornFrame;
using ro::test_support::ArmoryWornSpec;
using ro::test_support::FrameOf;
using ro::test_support::kArmoryPlaceGarmentWire;
using ro::test_support::kArmoryPlaceLowWire;
using ro::test_support::kArmoryPlaceMidWire;
using ro::test_support::kArmoryPlaceTopWire;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
// Une coiffe portable en haut et au milieu, une cape, une coiffe sans sprite.
constexpr std::uint32_t kHat = 19500;
constexpr std::uint32_t kCape = 20500;
constexpr std::uint32_t kBare = 19600;
constexpr std::uint16_t kHatSprite = 300;
constexpr std::uint16_t kCapeSprite = 60;
// La vue qu'un styliste pose, et une pièce rangée.
constexpr std::uint32_t kTransmog = 5013;
constexpr std::uint32_t kPiece = 0x00000102;
// Une place qui n'est pas de la garde-robe.
constexpr std::uint32_t kNoPlace = 3;
// Un drapeau de place qu'aucune version ne connaît.
constexpr std::uint8_t kUnknownWornFlag = 0x80;
// [op:2][len:2][cmd:1][arg:4], puis la queue.
constexpr std::size_t kCommandHead = 9;
constexpr std::size_t kItemIdSize = 4;
constexpr std::uint8_t kLooksCommand = 14;
constexpr std::uint8_t kWearCommand = 22;
constexpr std::uint8_t kRemoveCommand = 23;
constexpr std::uint8_t kUnlockCommand = 24;

constexpr std::uint8_t kHatFlags =
    ro::test_support::kArmoryLookAcquiredWire | ro::test_support::kArmoryLookWearableWire |
    ro::test_support::kArmoryLookTopWire | ro::test_support::kArmoryLookMidWire;
constexpr std::uint8_t kCapeFlags = ro::test_support::kArmoryLookAcquiredWire |
                                    ro::test_support::kArmoryLookGarmentWire |
                                    ro::test_support::kArmoryLookWearableWire;

const std::vector<ArmoryLookSpec> kLooks = {
    {.item_id = kHat, .sprite = kHatSprite, .flags = kHatFlags},
    {.item_id = kBare, .sprite = 0, .flags = ro::test_support::kArmoryLookTopWire},
    {.item_id = kCape, .sprite = kCapeSprite, .flags = kCapeFlags}};

[[nodiscard]] ro::sim::SessionSettings Served(bool wardrobe) {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  session.armory_looks_served = true;
  session.armory_wardrobe_served = wardrobe;
  return session;
}

// Une armurerie tenue, sans pièce, et sa collection entière.
[[nodiscard]] Armory Opened() {
  Armory armory;
  REQUIRE(ApplyArmoryFrame(FrameOf(ro::test_support::ArmoryListStartFrame(0, kMaxPieces, {})),
                           armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ro::test_support::ArmoryListEndFrame(0)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(armory.open());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 2, 0, kLooks)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(armory.looks().complete());
  return armory;
}

[[nodiscard]] FrameOutcome Apply(const std::vector<ArmoryWornSpec>& places, Armory& armory) {
  return ApplyArmoryFrame(FrameOf(ArmoryLookWornFrame(places)), armory);
}

// L'en-tête d'une commande attendu : opcode, longueur, commande, argument.
[[nodiscard]] std::vector<std::uint8_t> Head(std::uint8_t size, std::uint8_t command,
                                             std::uint32_t arg) {
  std::vector<std::uint8_t> bytes = {0x7A, 0x0F, size, 0, command};
  ro::test_support::PutU32(bytes, arg);
  return bytes;
}

}  // namespace

TEST_CASE("Garde-robe : la règle 41 ne l'annonce que si la table sait lire l'état porté",
          "[net][armory][wardrobe][rules]") {
  ro::sim::World world;
  CHECK_FALSE(world.session().armory_wardrobe_served);
  ro::proto::ZcMoonlightServerRules told;
  told.rules = {
      {.key = static_cast<std::uint16_t>(ro::net::ServerRuleKey::kArmoryWardrobe), .value = 1}};
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  // 🔴 SANS LA LONGUEUR DU 0x0F88, le découpeur perdrait le flux à la
  // première : la règle seule n'ouvre rien.
  CHECK(world.session().armory_wardrobe_served == ro::net::ArmoryLookWornFramed());
  told.rules[0].value = 0;
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK_FALSE(world.session().armory_wardrobe_served);
}

TEST_CASE("Garde-robe : l'argument de LOOKS suit la règle 41, et rien d'autre",
          "[net][armory][wardrobe][rules]") {
  // 🔴 LE SERVEUR REFUSE un bit inconnu, et le bit 0x01 quand il a mis la
  // règle à 0 : le client ne le pose que sur la règle lue à 1.
  ro::sim::World world;
  // Absente : aucun drapeau.
  CHECK(ro::net::ArmoryLooksArg(world.session()) == 0);
  ro::proto::ZcMoonlightServerRules told;
  told.rules = {
      {.key = static_cast<std::uint16_t>(ro::net::ServerRuleKey::kArmoryWardrobe), .value = 1}};
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  // À 1 : le drapeau seul, si la table sait lire l'état porté.
  CHECK(ro::net::ArmoryLooksArg(world.session()) ==
        (ro::net::ArmoryLookWornFramed() ? ro::net::kArmoryLooksWardrobe : 0U));
  // À 0 : de nouveau aucun drapeau.
  told.rules[0].value = 0;
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(ro::net::ArmoryLooksArg(world.session()) == 0);
  // Servie, le drapeau est 0x01 et lui seul.
  CHECK(ro::net::ArmoryLooksArg(Served(true)) == 0x01U);
  CHECK(ro::net::ArmoryLooksArg(Served(false)) == 0);
}

TEST_CASE("Garde-robe : LOOKS porte le drapeau avec la garde-robe, et jamais sans",
          "[net][armory][wardrobe]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  Armory without = Opened();
  REQUIRE(ro::net::RequestArmory(link, Served(false), without, ArmoryCommand::kLooks, 0, kNowMs));
  CHECK(server.Receive(kCommandHead) == Head(9, kLooksCommand, 0));

  Armory with = Opened();
  REQUIRE(ro::net::RequestArmory(link, Served(true), with, ArmoryCommand::kLooks, 0, kNowMs));
  CHECK(server.Receive(kCommandHead) == Head(9, kLooksCommand, ro::net::kArmoryLooksWardrobe));
  REQUIRE(with.InFlight(ArmoryCommand::kLooks, 0));
  // LE VERDICT REND L'ARGUMENT TEL QUEL : il lève quand même l'attente.
  REQUIRE(ApplyArmoryFrame(FrameOf(ro::test_support::ArmoryVerdictFrame(
                               {.cmd = kLooksCommand, .arg = ro::net::kArmoryLooksWardrobe})),
                           with) == FrameOutcome::kApplied);
  CHECK_FALSE(with.InFlight(ArmoryCommand::kLooks, 0));
}

TEST_CASE("Garde-robe : porter, retirer et débloquer s'écrivent octet pour octet",
          "[net][armory][wardrobe]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = Opened();

  REQUIRE(ro::net::RequestArmory(
      link, Served(true), armory,
      ArmoryRequest{
          .command = ArmoryCommand::kLookWear, .arg = kArmoryPlaceTopWire, .piece_no = kHat},
      kNowMs));
  std::vector<std::uint8_t> wear = Head(13, kWearCommand, kArmoryPlaceTopWire);
  ro::test_support::PutU32(wear, kHat);
  CHECK(server.Receive(kCommandHead + kItemIdSize) == wear);

  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kLookRemove,
                                 kArmoryPlaceGarmentWire, kNowMs));
  CHECK(server.Receive(kCommandHead) == Head(9, kRemoveCommand, kArmoryPlaceGarmentWire));

  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kLookUnlock, kPiece,
                                 kNowMs));
  CHECK(server.Receive(kCommandHead) == Head(9, kUnlockCommand, kPiece));
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Garde-robe : aucune commande ne part sans la règle, ni hors de ses places",
          "[net][armory][wardrobe]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = Opened();

  const auto unserved = ro::net::RequestArmory(
      link, Served(false), armory, ArmoryCommand::kLookRemove, kArmoryPlaceTopWire, kNowMs);
  REQUIRE_FALSE(unserved.has_value());
  CHECK(unserved.error().code == ro::core::ErrorCode::kUnsupportedVersion);
  // Une place qui n'en est pas une, à porter ou à retirer.
  CHECK_FALSE(ro::net::RequestArmory(
      link, Served(true), armory,
      ArmoryRequest{.command = ArmoryCommand::kLookWear, .arg = kNoPlace, .piece_no = kHat},
      kNowMs));
  CHECK_FALSE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kLookRemove,
                                     kNoPlace, kNowMs));
  // Un déblocage sans pièce.
  CHECK_FALSE(
      ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kLookUnlock, 0, kNowMs));
  // L'armurerie fermée.
  Armory closed;
  CHECK_FALSE(ro::net::RequestArmory(link, Served(true), closed, ArmoryCommand::kLookRemove,
                                     kArmoryPlaceLowWire, kNowMs));
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Garde-robe : les bits neufs d'un look disent ses places", "[net][armory][wardrobe]") {
  const auto chunk = ro::net::DecodeArmoryLookList(ArmoryLookListFrame(3, 2, 0, kLooks));
  REQUIRE(chunk.has_value());
  REQUIRE(chunk->looks.size() == 3);
  const ro::sim::ArmoryLook& hat = chunk->looks[0];
  CHECK(hat.wearable);
  CHECK(hat.at_top);
  CHECK(hat.at_mid);
  CHECK_FALSE(hat.at_low);
  CHECK(ro::sim::ArmoryLookFits(hat, ArmoryLookPlace::kTop));
  CHECK(ro::sim::ArmoryLookFits(hat, ArmoryLookPlace::kMid));
  CHECK_FALSE(ro::sim::ArmoryLookFits(hat, ArmoryLookPlace::kLow));
  CHECK_FALSE(ro::sim::ArmoryLookFits(hat, ArmoryLookPlace::kGarment));
  // Sans sprite, nulle part, même avec un étage.
  const ro::sim::ArmoryLook& bare = chunk->looks[1];
  CHECK_FALSE(bare.wearable);
  CHECK(bare.at_top);
  CHECK_FALSE(ro::sim::ArmoryLookFits(bare, ArmoryLookPlace::kTop));
  // Une cape à la cape seule.
  const ro::sim::ArmoryLook& cape = chunk->looks[2];
  CHECK(ro::sim::ArmoryLookFits(cape, ArmoryLookPlace::kGarment));
  CHECK_FALSE(ro::sim::ArmoryLookFits(cape, ArmoryLookPlace::kTop));
}

TEST_CASE("Garde-robe : l'état porté remplace celui d'avant, en entier",
          "[net][armory][wardrobe]") {
  Armory armory = Opened();
  CHECK_FALSE(armory.looks().worn_known());

  const std::vector<ArmoryWornSpec> first = {
      {.place = kArmoryPlaceLowWire, .transmog = kTransmog},
      {.place = kArmoryPlaceGarmentWire, .item_id = kCape},
      {.place = kArmoryPlaceTopWire,
       .item_id = kHat,
       .flags = ro::test_support::kArmoryWornHiddenJobWire | kUnknownWornFlag}};
  REQUIRE(Apply(first, armory) == FrameOutcome::kApplied);
  CHECK(armory.looks().worn_known());
  REQUIRE(armory.looks().worn().size() == 3);
  const ro::sim::ArmoryWornPlace* top = armory.looks().WornAt(ArmoryLookPlace::kTop);
  REQUIRE(top != nullptr);
  CHECK(top->look_item_id == kHat);
  CHECK(top->hidden_job);
  const ro::sim::ArmoryWornPlace* low = armory.looks().WornAt(ArmoryLookPlace::kLow);
  REQUIRE(low != nullptr);
  CHECK(low->look_item_id == 0);
  CHECK(low->transmog == kTransmog);
  CHECK_FALSE(low->hidden_job);
  CHECK(armory.looks().WornAt(ArmoryLookPlace::kMid) == nullptr);

  // La suivante dit le milieu seul : la cape et le haut ne sont plus portés.
  const std::vector<ArmoryWornSpec> second = {{.place = kArmoryPlaceMidWire, .item_id = kHat}};
  REQUIRE(Apply(second, armory) == FrameOutcome::kApplied);
  REQUIRE(armory.looks().worn().size() == 1);
  CHECK(armory.looks().WornAt(ArmoryLookPlace::kGarment) == nullptr);
  CHECK(armory.looks().WornAt(ArmoryLookPlace::kTop) == nullptr);
  CHECK(armory.looks().WornAt(ArmoryLookPlace::kMid)->look_item_id == kHat);

  // Une trame sans place : plus rien n'est porté, mais l'état est connu.
  REQUIRE(Apply({}, armory) == FrameOutcome::kApplied);
  CHECK(armory.looks().worn().empty());
  CHECK(armory.looks().worn_known());
}

TEST_CASE("Garde-robe : un état porté mal formé n'applique rien", "[net][armory][wardrobe]") {
  Armory armory = Opened();
  const std::vector<ArmoryWornSpec> good = {{.place = kArmoryPlaceTopWire, .item_id = kHat}};
  REQUIRE(Apply(good, armory) == FrameOutcome::kApplied);
  const std::uint32_t revision = armory.looks().revision();

  const std::vector<std::vector<ArmoryWornSpec>> bad = {
      // Le look et le transmog à la même place.
      {{.place = kArmoryPlaceTopWire, .item_id = kHat, .transmog = kTransmog}},
      // Un transmog à la cape.
      {{.place = kArmoryPlaceGarmentWire, .transmog = kTransmog}},
      // Une place inconnue.
      {{.place = static_cast<std::uint8_t>(kNoPlace), .item_id = kHat}},
      // Hors d'ordre, puis deux fois la même place.
      {{.place = kArmoryPlaceTopWire, .item_id = kHat},
       {.place = kArmoryPlaceLowWire, .item_id = kHat}},
      {{.place = kArmoryPlaceMidWire, .item_id = kHat},
       {.place = kArmoryPlaceMidWire, .item_id = kHat}}};
  for (std::size_t rank = 0; rank < bad.size(); ++rank) {
    INFO("trame " << rank);
    CHECK(Apply(bad[rank], armory) != FrameOutcome::kApplied);
  }
  // Un compte qui ment sur la queue.
  std::vector<std::uint8_t> liar = ArmoryLookWornFrame(good);
  liar[4] = 2;
  CHECK(ApplyArmoryFrame(FrameOf(liar), armory) != FrameOutcome::kApplied);

  CHECK(armory.looks().revision() == revision);
  REQUIRE(armory.looks().worn().size() == 1);
  CHECK(armory.looks().WornAt(ArmoryLookPlace::kTop)->look_item_id == kHat);
}

TEST_CASE("Garde-robe : l'état porté s'ignore armurerie fermée, et s'oublie avec elle",
          "[net][armory][wardrobe]") {
  Armory closed;
  const std::vector<ArmoryWornSpec> top = {{.place = kArmoryPlaceTopWire, .item_id = kHat}};
  CHECK(Apply(top, closed) == FrameOutcome::kIgnored);
  CHECK_FALSE(closed.looks().worn_known());

  Armory armory = Opened();
  REQUIRE(Apply(top, armory) == FrameOutcome::kApplied);
  // Une nouvelle liste de la collection repart sans état porté.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryLookListFrame(3, 2, 0, kLooks)), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.looks().worn().empty());
  CHECK_FALSE(armory.looks().worn_known());
}
