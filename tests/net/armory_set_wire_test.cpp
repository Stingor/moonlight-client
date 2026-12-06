// LES SETS DE L'ARMURERIE SUR LE FIL — `ZC 0x0F81` à `0x0F83`, les commandes
// 6 à 13 de `CZ 0x0F7A` — et ce que `sim::Armory` en garde.
//
// Les trames sont bâties octet par octet d'après « Les paquets des sets » du
// plan, pas par l'encodeur engendré. Une trame mal formée n'applique RIEN : la
// révision de l'armurerie le prouve, elle ne bouge pas.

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
using ro::sim::ArmorySet;
using ro::sim::ArmorySetLayer;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetGoneFrame;
using ro::test_support::ArmorySetListFrame;
using ro::test_support::ArmorySetSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint16_t kPaladin = 7;
constexpr std::uint16_t kHunt = 3;
constexpr std::uint16_t kParade = 4;
constexpr std::uint32_t kSword = 11;
constexpr std::uint32_t kShirt = 12;
constexpr std::uint32_t kCostumeHat = 13;
// Les places du fil : `étage × 10 + place`.
constexpr std::size_t kWeaponSlot = 1;
constexpr std::size_t kArmorSlot = 4;
constexpr std::size_t kCostumeTopSlot = 18;
// L'étage Costume n'a pas d'arme.
constexpr std::size_t kCostumeWeaponSlot = 11;
constexpr std::uint8_t kUnknownKind = 2;
// « Épée » en UTF-8.
const std::string kUtf8Name =
    "\xC3\x89p\xC3\xA9"
    "e";

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] ArmoryEntrySpec Stored(std::uint32_t piece_no) {
  return ArmoryEntrySpec{.piece_no = piece_no, .location = ro::sim::kEquipArmor};
}

[[nodiscard]] ArmorySetSpec Hunt() {
  return ArmorySetSpec{.set_no = kHunt,
                       .order = 1,
                       .job = kPaladin,
                       .name = "Chasse",
                       .pieces = {{kWeaponSlot, kSword}, {kArmorSlot, kShirt}}};
}

[[nodiscard]] ArmorySetSpec Parade() {
  return ArmorySetSpec{.set_no = kParade,
                       .kind = 1,
                       .order = 2,
                       .name = "Parade",
                       .pieces = {{kCostumeTopSlot, kCostumeHat}}};
}

// Une armurerie ouverte : ses pièces, puis ses sets, comme le serveur les
// envoie à l'ouverture.
[[nodiscard]] Armory OpenedWith(const std::vector<ArmorySetSpec>& sets) {
  Armory armory;
  const std::vector<ArmoryEntrySpec> entries = {Stored(kSword), Stored(kShirt),
                                                Stored(kCostumeHat)};
  const auto count = static_cast<std::uint16_t>(entries.size());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(count, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(count)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetListFrame(kMaxSets, sets)), armory) ==
          FrameOutcome::kApplied);
  return armory;
}

[[nodiscard]] ro::sim::SessionSettings Served() {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  return session;
}

}  // namespace

TEST_CASE("Armurerie, sets : un set se lit champ pour champ", "[net][armory][sets]") {
  ArmorySetSpec spec = Hunt();
  spec.name = kUtf8Name;
  const auto set = ro::net::DecodeArmorySet(ArmorySetFrame(spec));
  REQUIRE(set.has_value());
  CHECK(set->set_no == kHunt);
  CHECK(set->kind == ArmorySetLayer::kGeneral);
  CHECK(set->order == 1);
  CHECK(set->job == kPaladin);
  CHECK(set->name == kUtf8Name);
  REQUIRE(set->places.size() == 2);
  CHECK(set->places[0].layer == ArmorySetLayer::kGeneral);
  CHECK(set->places[0].place == kWeaponSlot);
  CHECK(set->places[0].piece_no == kSword);
  CHECK(set->places[1].place == kArmorSlot);
  CHECK(set->places[1].piece_no == kShirt);

  // L'étage Costume : la place 18 est la coiffe haute de cet étage.
  const auto parade = ro::net::DecodeArmorySet(ArmorySetFrame(Parade()));
  REQUIRE(parade.has_value());
  CHECK(parade->kind == ArmorySetLayer::kCostume);
  CHECK(parade->job == ro::sim::kArmoryNoJob);
  REQUIRE(parade->places.size() == 1);
  CHECK(parade->places[0].layer == ArmorySetLayer::kCostume);
  CHECK(parade->places[0].place == kCostumeTopSlot - ro::sim::kArmorySetPlaceCount);

  // Un nom de 24 octets n'a pas de terminateur.
  ArmorySetSpec full = Hunt();
  full.name = std::string(ro::net::kArmorySetNameSize, 'x');
  const auto long_name = ro::net::DecodeArmorySet(ArmorySetFrame(full));
  REQUIRE(long_name.has_value());
  CHECK(long_name->name == full.name);

  CHECK(ro::net::DecodeArmorySetGone(ArmorySetGoneFrame(kHunt)).value_or(0) == kHunt);
  CHECK_FALSE(ro::net::DecodeArmorySetGone(ArmorySetGoneFrame(0)));
}

TEST_CASE("Armurerie, sets : une liste mal formée est refusée en entier", "[net][armory][sets]") {
  const std::vector<ArmorySetSpec> two = {Hunt(), Parade()};
  const auto list = ro::net::DecodeArmorySetList(ArmorySetListFrame(kMaxSets, two));
  REQUIRE(list.has_value());
  CHECK(list->max_sets == kMaxSets);
  CHECK(list->sets.size() == 2);

  std::vector<ArmorySetSpec> odd = two;
  SECTION("un compte qui ment") {
    CHECK_FALSE(ro::net::DecodeArmorySetList(ArmorySetListFrame(kMaxSets, two, 3)));
  }
  SECTION("un set amputé") {
    std::vector<std::uint8_t> bytes = ArmorySetListFrame(kMaxSets, two);
    bytes.pop_back();
    CHECK_FALSE(ro::net::DecodeArmorySetList(ro::test_support::Sealed(bytes)));
  }
  SECTION("un set sans numéro") {
    odd[1].set_no = 0;
    CHECK_FALSE(ro::net::DecodeArmorySetList(ArmorySetListFrame(kMaxSets, odd)));
  }
  SECTION("un genre inconnu") {
    odd[0].kind = kUnknownKind;
    CHECK_FALSE(ro::net::DecodeArmorySetList(ArmorySetListFrame(kMaxSets, odd)));
  }
  SECTION("une place de costume que l'étage n'a pas") {
    odd[1].pieces.push_back({kCostumeWeaponSlot, kSword});
    CHECK_FALSE(ro::net::DecodeArmorySetList(ArmorySetListFrame(kMaxSets, odd)));
  }

  // Appliquée à l'armurerie, une trame refusée ne touche à rien.
  Armory armory = OpenedWith({Hunt()});
  const std::uint32_t revision = armory.revision();
  odd[0].kind = kUnknownKind;
  CHECK(ApplyArmoryFrame(FrameOf(ArmorySetListFrame(kMaxSets, odd)), armory) ==
        FrameOutcome::kUndecodable);
  CHECK(ApplyArmoryFrame(FrameOf(ArmorySetFrame(odd[0])), armory) == FrameOutcome::kUndecodable);
  CHECK(armory.revision() == revision);
  REQUIRE(armory.sets().size() == 1);
  CHECK(armory.sets()[0].name == "Chasse");
}

TEST_CASE("Armurerie, sets : la liste, puis chaque différence, changent les sets",
          "[net][armory][sets]") {
  Armory armory = OpenedWith({Parade(), Hunt()});
  CHECK(armory.max_sets() == kMaxSets);
  REQUIRE(armory.sets().size() == 2);
  // Par numéro, quel que soit l'ordre du fil.
  CHECK(armory.sets()[0].set_no == kHunt);
  CHECK(armory.sets()[1].set_no == kParade);

  std::uint32_t revision = armory.revision();
  const auto changed = [&armory, &revision] {
    const bool moved = armory.revision() != revision;
    revision = armory.revision();
    return moved;
  };

  // Un set créé.
  constexpr std::uint16_t kNewSet = 9;
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetFrame({.set_no = kNewSet, .name = "Neuf"})), armory) ==
          FrameOutcome::kApplied);
  CHECK(changed());
  REQUIRE(armory.FindSet(kNewSet) != nullptr);
  CHECK(armory.FindSet(kNewSet)->places.empty());
  CHECK(armory.sets().size() == 3);

  // Un set changé : renommé, une place ôtée.
  ArmorySetSpec renamed = Hunt();
  renamed.name = "Battue";
  renamed.pieces = {{kWeaponSlot, kSword}};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetFrame(renamed)), armory) == FrameOutcome::kApplied);
  CHECK(changed());
  REQUIRE(armory.FindSet(kHunt) != nullptr);
  CHECK(armory.FindSet(kHunt)->name == "Battue");
  CHECK(armory.FindSet(kHunt)->places.size() == 1);
  CHECK(armory.sets().size() == 3);

  // Un set supprimé ; ses pièces restent.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetGoneFrame(kHunt)), armory) == FrameOutcome::kApplied);
  CHECK(changed());
  CHECK(armory.FindSet(kHunt) == nullptr);
  CHECK(armory.Find(kSword) != nullptr);
  // Un numéro inconnu ne change rien.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmorySetGoneFrame(kHunt)), armory) == FrameOutcome::kApplied);
  CHECK_FALSE(changed());

  // Le verdict d'un geste de set ne touche à aucun set.
  REQUIRE(ApplyArmoryFrame(
              FrameOf(ArmoryVerdictFrame(
                  {.cmd = Wire(ArmoryCommand::kSetDelete), .arg = kParade, .piece_no = kParade})),
              armory) == FrameOutcome::kApplied);
  CHECK_FALSE(changed());
  CHECK(armory.FindSet(kParade) != nullptr);

  // Une nouvelle ouverture repart de zéro.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(0, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.sets().empty());
  CHECK(armory.max_sets() == 0);

  // Fermée, l'armurerie ne suit plus rien.
  armory.Close();
  CHECK(ApplyArmoryFrame(FrameOf(ArmorySetFrame(Hunt())), armory) == FrameOutcome::kIgnored);
  CHECK(ApplyArmoryFrame(FrameOf(ArmorySetListFrame(kMaxSets, {})), armory) ==
        FrameOutcome::kIgnored);
  CHECK(armory.sets().empty());
}

TEST_CASE("Armurerie, sets : chaque commande, octet pour octet", "[net][armory][sets]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  const ro::sim::SessionSettings session = Served();
  Armory armory = OpenedWith({Hunt()});
  const auto request = [&](const ArmoryRequest& asked) {
    return ro::net::RequestArmory(link, session, armory, asked, kNowMs).has_value();
  };
  const auto receive = [&server](std::size_t size) { return server.Receive(size); };
  constexpr std::size_t kShort = ro::proto::CzMoonlightArmoryCmd::kWireSize;
  constexpr std::size_t kNamed = ro::proto::CzMoonlightArmoryCmdName::kWireSize;
  constexpr std::size_t kPlaced = ro::proto::CzMoonlightArmoryCmdPiece::kWireSize;

  // Créer, depuis ce que je porte, au genre Costume.
  const std::uint32_t create_arg =
      static_cast<std::uint32_t>(ArmorySetLayer::kCostume) | ro::sim::kArmorySetFromWorn;
  REQUIRE(request({.command = ArmoryCommand::kSetCreate, .arg = create_arg, .set_name = "Photo"}));
  std::vector<std::uint8_t> expected = {0x7A, 0x0F, 33, 0, 6, 1, 1, 0, 0, 'P', 'h', 'o', 't', 'o'};
  expected.resize(kNamed, 0);
  CHECK(receive(kNamed) == expected);

  // Renommer, en UTF-8.
  REQUIRE(request({.command = ArmoryCommand::kSetRename, .arg = kHunt, .set_name = kUtf8Name}));
  expected = {0x7A, 0x0F, 33, 0, 7, kHunt, 0, 0, 0};
  expected.insert(expected.end(), kUtf8Name.begin(), kUtf8Name.end());
  expected.resize(kNamed, 0);
  CHECK(receive(kNamed) == expected);

  // Poser : `set_no + slot << 16`, puis le numéro de la pièce.
  REQUIRE(request(
      {.command = ArmoryCommand::kSetPlace,
       .arg = ro::sim::ArmorySetArg(kHunt, ro::sim::ArmorySetSlot(ArmorySetLayer::kCostume, 8)),
       .piece_no = kCostumeHat}));
  CHECK(receive(kPlaced) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 13, 0, 9, kHunt, 0, 18, 0, kCostumeHat, 0, 0, 0});

  // Ôter, supprimer, prendre, porter en rangeant ce qu'il remplace, ranger.
  REQUIRE(request(
      {.command = ArmoryCommand::kSetClear, .arg = ro::sim::ArmorySetArg(kHunt, kArmorSlot)}));
  CHECK(receive(kShort) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 10, kHunt, 0, kArmorSlot, 0});
  REQUIRE(request({.command = ArmoryCommand::kSetTake, .arg = kHunt}));
  CHECK(receive(kShort) == std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 11, kHunt, 0, 0, 0});
  REQUIRE(request(
      {.command = ArmoryCommand::kSetWear, .arg = kHunt | ro::sim::kArmorySetWearStoresReplaced}));
  CHECK(receive(kShort) == std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 12, kHunt, 0, 1, 0});
  REQUIRE(request({.command = ArmoryCommand::kSetStore, .arg = kParade}));
  CHECK(receive(kShort) == std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 13, kParade, 0, 0, 0});
  REQUIRE(request({.command = ArmoryCommand::kSetDelete, .arg = kParade}));
  CHECK(receive(kShort) == std::vector<std::uint8_t>{0x7A, 0x0F, 9, 0, 8, kParade, 0, 0, 0});

  // Chacune est en vol, et son set se grise.
  CHECK(armory.SetPending(kHunt));
  CHECK(armory.SetPending(kParade));
  CHECK_FALSE(armory.SetPending(kSword));
  CHECK(armory.InFlight(ArmoryCommand::kSetCreate, create_arg));
  CHECK(armory.orders().size() == 8);

  // Le verdict d'un set porte le `set_no` dans `piece_no`, et lève sa commande.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetTake),
                                                       .arg = kHunt,
                                                       .piece_no = kHunt,
                                                       .count = 2,
                                                       .remaining = 1})),
                           armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kSetTake, kHunt));
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->piece_no == kHunt);
  CHECK(armory.last_verdict()->count == 2);
  CHECK(armory.last_verdict()->remaining == 1);
}

TEST_CASE("Armurerie, sets : ce qui ne peut pas partir ne part pas", "[net][armory][sets]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  const ro::sim::SessionSettings session = Served();
  Armory armory = OpenedWith({Hunt()});
  const auto refused = [&](const ArmoryRequest& asked) {
    const auto sent = ro::net::RequestArmory(link, session, armory, asked, kNowMs);
    return !sent.has_value() && sent.error().code == ro::core::ErrorCode::kInvalidArgument;
  };

  CHECK(refused({.command = ArmoryCommand::kSetCreate, .set_name = ""}));
  CHECK(refused({.command = ArmoryCommand::kSetRename,
                 .arg = kHunt,
                 .set_name = std::string(ro::net::kArmorySetNameSize + 1, 'x')}));
  // Un « é » en 1252 n'est pas de l'UTF-8.
  CHECK(refused({.command = ArmoryCommand::kSetRename,
                 .arg = kHunt,
                 .set_name = "Arm\xE9"
                             "e"}));
  CHECK(refused(
      {.command = ArmoryCommand::kSetRename, .arg = kHunt, .set_name = std::string("a\0b", 3)}));
  CHECK(refused({.command = ArmoryCommand::kSetPlace, .arg = kHunt}));
  CHECK(armory.orders().empty());

  // Un second clic sur le même geste ne le redemande pas.
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kSetTake, kHunt, kNowMs));
  CHECK(refused({.command = ArmoryCommand::kSetTake, .arg = kHunt}));
  CHECK(armory.orders().size() == 1);
  // Une seule trame est partie.
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize).size() ==
        ro::proto::CzMoonlightArmoryCmd::kWireSize);
  constexpr int kSilenceMs = 150;
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Armurerie : une commande sans réponse voit son attente levée", "[net][armory][sets]") {
  Armory armory = OpenedWith({Hunt()});
  armory.NoteSent(ArmoryCommand::kSetWear, kHunt, kNowMs);
  armory.NoteSent(ArmoryCommand::kWithdraw, kSword, kNowMs + 1000);
  const std::uint32_t orders = armory.orders_revision();

  // Avant le délai de grâce, rien ne bouge.
  CHECK(armory.ExpireOrders(kNowMs + ro::sim::kArmoryOrderGraceMs - 1).empty());
  CHECK(armory.orders_revision() == orders);
  CHECK(armory.SetPending(kHunt));

  // La première a passé son délai, pas la seconde.
  const auto expired = armory.ExpireOrders(kNowMs + ro::sim::kArmoryOrderGraceMs);
  REQUIRE(expired.size() == 1);
  CHECK(expired[0].command == ArmoryCommand::kSetWear);
  CHECK(expired[0].arg == kHunt);
  CHECK_FALSE(armory.SetPending(kHunt));
  CHECK(armory.PiecePending(kSword));
  CHECK(armory.orders_revision() != orders);

  // Son verdict, s'il arrive enfin, ne lève plus rien.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetWear),
                                                       .result = Wire(ArmoryResult::kTooFast),
                                                       .arg = kHunt})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.orders().size() == 1);

  // Un lot du rangement non porté qui reste sans réponse arrête l'enchaînement.
  armory.NoteSent(ArmoryCommand::kDepositUnworn, 0, kNowMs);
  CHECK(armory.unworn_running());
  armory.ExpireOrders(kNowMs + 2 * ro::sim::kArmoryOrderGraceMs);
  CHECK_FALSE(armory.unworn_running());
  CHECK_FALSE(armory.UnwornBatchDue(kNowMs + 3 * ro::sim::kArmoryOrderGraceMs));
  CHECK(armory.orders().empty());

  // L'ouverture n'expire pas pendant que sa liste arrive, mais après.
  Armory opening;
  opening.NoteSent(ArmoryCommand::kOpen, 0, kNowMs);
  opening.BeginList(1, kMaxPieces, kMaxPieces, {});
  CHECK(opening.ExpireOrders(kNowMs + 2 * ro::sim::kArmoryOrderGraceMs).empty());
  opening.EndList(1);
  CHECK(opening.ExpireOrders(kNowMs + 2 * ro::sim::kArmoryOrderGraceMs).size() == 1);
}
