// LE GESTE GROUPÉ DEPUIS LE BUREAU — contre un serveur en boucle locale : une
// ligne groupée part par seize, une commande à la fois et au pas du serveur,
// ses pièces attendent jusqu'à leur tour, sa marche se dit, puis son bilan —
// les faites sur les demandées, et le premier refus au nom de sa pièce. Un
// refus de session l'arrête, et se dit même quand un refus de pièce le précède ;
// une place du sac qui a changé — fût-ce pendant la
// question « combien » — ne part pas, et un second groupe attend que le
// premier finisse.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_batch.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_window.h"

#include "items/armory_desk.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::kArmoryManyMost;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kDagger = 1201;
constexpr std::uint32_t kOtherItem = 2301;
// Une dague raffinée : le même objet, mais pas celui qu'on a choisi.
constexpr std::uint8_t kOtherRefine = 7;
// Trois dagues au sac, que la question « combien » d'un rangement montre.
constexpr std::size_t kThree = 3;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
// Vingt dagues rangées : une commande pleine, puis quatre.
constexpr std::uint32_t kFirstPiece = 101;
constexpr std::size_t kTwenty = 20;
constexpr std::size_t kTail = kTwenty - kArmoryManyMost;
// Dix-sept dagues au sac, aux places qui suivent celle-ci.
constexpr std::uint16_t kFirstSlot = 30;
constexpr std::size_t kSeventeen = 17;
// [op:2][len:2][cmd:1][arg:4], puis 4 par entrée.
constexpr std::size_t kCommandHead = 9;
constexpr std::size_t kEntrySize = 4;
constexpr std::size_t kArgAt = 5;
// Le nom d'une dague sans table d'objets.
constexpr std::string_view kDaggerName = "#1201";
// Au-delà du délai de grâce d'une commande.
constexpr std::uint32_t kPastGraceMs = ro::sim::kArmoryOrderGraceMs + 1;
// Bien après le dernier pas : plus rien ne doit partir ni se dire.
constexpr std::uint32_t kLongAfterMs = 60'000;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] std::uint32_t U32At(const std::vector<std::uint8_t>& bytes, std::size_t at) {
  REQUIRE(bytes.size() >= at + kEntrySize);
  return static_cast<std::uint32_t>(bytes[at]) | (static_cast<std::uint32_t>(bytes[at + 1]) << 8U) |
         (static_cast<std::uint32_t>(bytes[at + 2]) << 16U) |
         (static_cast<std::uint32_t>(bytes[at + 3]) << 24U);
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
  }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }
  void Do(ArmoryWindowAction asked = {}) { desk.Apply(asked, state, link, world, now_ms); }

  // L'OUVERTURE, vingt dagues rangées ; puis la règle 40.
  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(ro::test_support::WithoutOpenSerial(server.Receive(ArmoryCommandFrame(0, 0).size())) ==
            ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    std::vector<ArmoryEntrySpec> entries;
    for (std::size_t rank = 0; rank < kTwenty; ++rank) {
      entries.push_back({.piece_no = kFirstPiece + static_cast<std::uint32_t>(rank),
                         .where = static_cast<std::uint8_t>(ro::sim::ArmoryWhere::kStored),
                         .item_id = kDagger,
                         .type = kWeaponType,
                         .location = ro::sim::kEquipWeapon});
    }
    const auto total = static_cast<std::uint16_t>(entries.size());
    Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    Feed(ArmoryListFrame(entries));
    Feed(ArmoryListEndFrame(total));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    world.session().armory_organize_served = true;
  }

  void PutInBag(std::uint16_t slot, std::uint32_t item_id, std::uint8_t refine_level = 0) {
    ro::sim::InventoryItem item;
    item.client_slot = slot;
    item.item_id = item_id;
    item.refine_level = refine_level;
    item.type = kWeaponType;
    item.amount = 1;
    item.wearable_at = ro::sim::kEquipWeapon;
    item.identified = true;
    world.inventory().Put(item);
  }

  // La commande groupée suivante, de `entries` entrées.
  [[nodiscard]] std::vector<std::uint8_t> Command(std::size_t entries, int timeout_ms = 2000) {
    return server.Receive(kCommandHead + entries * kEntrySize, timeout_ms);
  }
};

[[nodiscard]] std::vector<std::uint32_t> Stored(std::size_t count) {
  std::vector<std::uint32_t> pieces;
  for (std::size_t rank = 0; rank < count; ++rank) {
    pieces.push_back(kFirstPiece + static_cast<std::uint32_t>(rank));
  }
  return pieces;
}

// Le verdict d'une commande groupée.
[[nodiscard]] std::vector<std::uint8_t> ManyVerdict(ArmoryCommand command, std::uint32_t request,
                                                    std::uint16_t done, std::uint16_t not_done,
                                                    ArmoryResult result = ArmoryResult::kOk,
                                                    std::uint32_t rank = 0) {
  return ArmoryVerdictFrame({.cmd = Wire(command),
                             .result = Wire(result),
                             .arg = request,
                             .piece_no = rank,
                             .count = done,
                             .remaining = not_done});
}

}  // namespace

TEST_CASE("Armurerie, geste groupé : seize par commande, au pas, et le bilan nomme le refus",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.desk.Compose({}, bench.world);
  CHECK(bench.desk.view().organize);
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});

  // LA PREMIÈRE COMMANDE : seize pièces, dans l'ordre de la ligne.
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  REQUIRE(first.size() == kCommandHead + kArmoryManyMost * kEntrySize);
  CHECK(first[ro::test_support::kArmoryCommandAt] == Wire(ArmoryCommand::kWithdrawMany));
  CHECK(U32At(first, kCommandHead) == kFirstPiece);
  CHECK(U32At(first, kCommandHead + (kArmoryManyMost - 1) * kEntrySize) ==
        kFirstPiece + kArmoryManyMost - 1);
  const std::uint32_t request = U32At(first, kArgAt);
  CHECK(bench.desk.notice() == "Prise en cours : 0 / 20 pièce(s)...");
  // LES QUATRE DERNIÈRES ATTENDENT leur tour, comme celles en vol.
  CHECK(bench.desk.armory().PiecePending(kFirstPiece));
  CHECK(bench.desk.armory().PiecePending(kFirstPiece + kTwenty - 1));

  // UN SECOND GROUPE attend que le premier finisse.
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(2)});
  CHECK(bench.desk.notice() == "Un geste groupé est déjà en cours : attendez qu'il finisse.");

  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, request, kArmoryManyMost, 0));
  CHECK(bench.desk.notice() == "Prise en cours : 16 / 20 pièce(s)...");
  CHECK_FALSE(bench.desk.armory().PiecePending(kFirstPiece));
  // AU PAS DU SERVEUR, pas avant.
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
  bench.now_ms += ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost);
  bench.Do();
  const std::vector<std::uint8_t> second = bench.Command(kTail);
  REQUIRE(second.size() == kCommandHead + kTail * kEntrySize);
  CHECK(U32At(second, kCommandHead) == kFirstPiece + kArmoryManyMost);
  const std::uint32_t second_request = U32At(second, kArgAt);
  CHECK(second_request != request);

  // LA DEUXIÈME DES QUATRE N'EST PLUS LÀ : le bilan la nomme.
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, second_request, kTail - 1, 1,
                         ArmoryResult::kNoPiece, 2));
  CHECK(bench.desk.notice() == "19 pièce(s) prise(s) sur 20. Première refusée, « " +
                                   std::string(kDaggerName) +
                                   " » : Cette pièce n'est plus dans l'armurerie.");
  CHECK_FALSE(bench.desk.armory().batch().running());
  // LE BILAN NE SE REDIT PAS : l'avis montré s'éteint à son heure.
  bench.Do();
  bench.now_ms += kLongAfterMs;
  bench.Do();
  bench.desk.Compose({}, bench.world);
  CHECK(bench.desk.view().notice.empty());
}

TEST_CASE("Armurerie, geste groupé : une pièce sans identifiant est refusée, le groupe continue",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), kArmoryManyMost - 1, 1,
                         ArmoryResult::kNoUniqueId, 2));
  CHECK(bench.desk.armory().batch().running());
  bench.now_ms += ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost);
  bench.Do();
  const std::vector<std::uint8_t> second = bench.Command(kTail);
  REQUIRE(second.size() == kCommandHead + kTail * kEntrySize);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(second, kArgAt), kTail, 0));
  CHECK(bench.desk.notice() ==
        "19 pièce(s) prise(s) sur 20. Première refusée, « " + std::string(kDaggerName) +
            " » : " + moonclient::ArmoryRefusalText(ArmoryResult::kNoUniqueId));
  CHECK(moonclient::ArmoryRefusalText(ArmoryResult::kNoUniqueId).find("identifiant") !=
        std::string::npos);
}

TEST_CASE("Armurerie, geste groupé : un refus de session l'arrête", "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), 4, kArmoryManyMost - 4,
                         ArmoryResult::kInventoryFull, 5));
  // LE SAC PLEIN n'accuse aucune pièce.
  CHECK(bench.desk.notice() == "4 pièce(s) prise(s) sur 20. Votre Inventory est plein.");
  CHECK_FALSE(bench.desk.armory().PiecePending(kFirstPiece + kTwenty - 1));
  bench.now_ms += kLongAfterMs;
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
}

TEST_CASE("Armurerie, geste groupé : un arrêt simple ne nomme aucune pièce, et se dit une fois",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  // L'INVENTORY PLEIN DÈS LA PREMIÈRE : premier refus et arrêt au rang 1.
  const std::uint32_t ranks =
      1U | (1U << ro::sim::kArmoryManyStopShift) |
      (std::uint32_t{Wire(ArmoryResult::kInventoryFull)} << ro::sim::kArmoryManyStopResultShift);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), 0, kArmoryManyMost,
                         ArmoryResult::kInventoryFull, ranks));
  CHECK(bench.desk.notice() == "0 pièce(s) prise(s) sur 20. " +
                                   moonclient::ArmoryRefusalText(ArmoryResult::kInventoryFull));
  bench.now_ms += kLongAfterMs;
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
}

TEST_CASE("Armurerie, geste groupé : un arrêt sans refus ni raison se dit quand même",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  // UN SERVEUR FAUTIF : arrêt au rang 3, sans refus ni raison, deux prises.
  const std::uint32_t ranks = 3U << ro::sim::kArmoryManyStopShift;
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), 2, kArmoryManyMost - 2,
                         ArmoryResult::kOk, ranks));
  CHECK(bench.desk.notice() == "2 pièce(s) prise(s) sur 20. Groupe arrêté : " +
                                   moonclient::ArmoryRefusalText(ArmoryResult::kFail));
  bench.now_ms += kLongAfterMs;
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
}

TEST_CASE("Armurerie, geste groupé : l'arrêt qu'un refus de pièce précède se dit aussi",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  // UNE PIÈCE INCONNUE AU RANG 2, puis l'Inventory plein au rang 3 : une prise.
  const std::uint32_t ranks =
      2U | (3U << ro::sim::kArmoryManyStopShift) |
      (std::uint32_t{Wire(ArmoryResult::kInventoryFull)} << ro::sim::kArmoryManyStopResultShift);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), 1, kArmoryManyMost - 1,
                         ArmoryResult::kNoPiece, ranks));
  CHECK(bench.desk.notice() ==
        "1 pièce(s) prise(s) sur 20. Première refusée, « " + std::string(kDaggerName) +
            " » : " + moonclient::ArmoryRefusalText(ArmoryResult::kNoPiece) +
            " Groupe arrêté : " + moonclient::ArmoryRefusalText(ArmoryResult::kInventoryFull));
  CHECK_FALSE(bench.desk.armory().batch().running());
  bench.now_ms += kLongAfterMs;
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
}

TEST_CASE("Armurerie, geste groupé : l'armurerie rendue l'oublie, sans bilan",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  REQUIRE(bench.Command(kArmoryManyMost).size() == kCommandHead + kArmoryManyMost * kEntrySize);
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  CHECK(bench.server.Receive(ArmoryCommandFrame(0, 0).size()) ==
        ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  CHECK_FALSE(bench.desk.armory().batch().running());
  bench.now_ms += kLongAfterMs;
  bench.Do();
  CHECK(bench.Command(kTail, kSilenceMs).empty());
}

TEST_CASE("Armurerie, geste groupé : sans réponse, il s'arrête et le dit", "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(3)});
  REQUIRE(bench.Command(3).size() == kCommandHead + 3 * kEntrySize);
  bench.now_ms += kPastGraceMs;
  bench.Do();
  CHECK(bench.desk.notice().starts_with("0 pièce(s) prise(s) sur 3. "));
  CHECK_FALSE(bench.desk.armory().batch().running());
  CHECK_FALSE(bench.desk.armory().PiecePending(kFirstPiece));
}

TEST_CASE("Armurerie, geste groupé : sans réponse après un refus de pièce, l'arrêt se dit aussi",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdrawMany, .entries = Stored(kTwenty)});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  bench.Feed(ManyVerdict(ArmoryCommand::kWithdrawMany, U32At(first, kArgAt), kArmoryManyMost - 1, 1,
                         ArmoryResult::kNoPiece, 2));
  bench.now_ms += ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost);
  bench.Do();
  REQUIRE(bench.Command(kTail).size() == kCommandHead + kTail * kEntrySize);
  // LE SECOND LOT RESTE SANS RÉPONSE : le bilan dit le refus, puis l'arrêt.
  bench.now_ms += kPastGraceMs;
  bench.Do();
  CHECK(bench.desk.notice() == "15 pièce(s) prise(s) sur 20. Première refusée, « " +
                                   std::string(kDaggerName) +
                                   " » : " + moonclient::ArmoryRefusalText(ArmoryResult::kNoPiece) +
                                   " Groupe arrêté : " + moonclient::ArmoryGroupUnansweredText());
  CHECK_FALSE(bench.desk.armory().batch().running());
}

TEST_CASE("Armurerie, geste groupé : une place du sac qui a changé ne part pas",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  std::vector<std::uint32_t> slots;
  for (std::size_t rank = 0; rank < kSeventeen; ++rank) {
    const auto slot = static_cast<std::uint16_t>(kFirstSlot + rank);
    bench.PutInBag(slot, kDagger);
    slots.push_back(slot);
  }
  bench.Do({.verb = ArmoryVerb::kDepositMany, .entries = slots});
  const std::vector<std::uint8_t> first = bench.Command(kArmoryManyMost);
  REQUIRE(first.size() == kCommandHead + kArmoryManyMost * kEntrySize);
  CHECK(first[ro::test_support::kArmoryCommandAt] == Wire(ArmoryCommand::kDepositMany));
  CHECK(U32At(first, kCommandHead) == kFirstSlot);
  CHECK(bench.desk.armory().BagSlotPending(static_cast<std::uint16_t>(slots.back())));
  CHECK(bench.desk.notice() == "Rangement en cours : 0 / 17 pièce(s)...");

  // LA DIX-SEPTIÈME PLACE TIENT DÉSORMAIS UN AUTRE OBJET : elle ne part pas,
  // et le bilan le dit.
  SECTION("un autre objet") {
    bench.PutInBag(static_cast<std::uint16_t>(slots.back()), kOtherItem);
  }
  SECTION("le même objet, autrement raffiné") {
    bench.PutInBag(static_cast<std::uint16_t>(slots.back()), kDagger, kOtherRefine);
  }
  bench.Feed(ManyVerdict(ArmoryCommand::kDepositMany, U32At(first, kArgAt), kArmoryManyMost, 0));
  bench.now_ms += ro::sim::ArmoryManyPaceMs(ArmoryCommand::kDepositMany, kArmoryManyMost);
  bench.Do();
  CHECK(bench.Command(1, kSilenceMs).empty());
  CHECK(bench.desk.notice() ==
        "16 pièce(s) rangée(s) sur 17. Première refusée, « " + std::string(kDaggerName) +
            " » : " + moonclient::ArmoryRefusalText(ArmoryResult::kItemGone));
}

TEST_CASE("Armurerie, geste groupé : une place remplie pendant la question ne range pas l'intruse",
          "[app][armory][group]") {
  Bench bench;
  bench.Open();
  std::vector<std::uint32_t> slots;
  for (std::size_t rank = 0; rank < kThree; ++rank) {
    const auto slot = static_cast<std::uint16_t>(kFirstSlot + rank);
    bench.PutInBag(slot, kDagger);
    slots.push_back(slot);
  }
  // LA QUESTION S'OUVRE sur trois dagues, puis la première place se vide et
  // reçoit une dague raffinée, pendant qu'elle reste ouverte une image de plus.
  bench.state.group_entries = slots;
  bench.state.group_take = false;
  bench.Do();
  REQUIRE(bench.world.inventory().Take(kFirstSlot, 1));
  bench.PutInBag(kFirstSlot, kDagger, kOtherRefine);
  bench.Do();

  // LA RÉPONSE : les trois. Seules les deux dagues choisies partent.
  bench.state.group_entries.clear();
  bench.Do({.verb = ArmoryVerb::kDepositMany, .entries = slots});
  const std::vector<std::uint8_t> sent = bench.Command(kThree - 1);
  REQUIRE(sent.size() == kCommandHead + (kThree - 1) * kEntrySize);
  CHECK(sent[ro::test_support::kArmoryCommandAt] == Wire(ArmoryCommand::kDepositMany));
  CHECK(U32At(sent, kCommandHead) == kFirstSlot + 1U);
  CHECK(U32At(sent, kCommandHead + kEntrySize) == kFirstSlot + 2U);
  CHECK(bench.Command(1, kSilenceMs).empty());

  // LE BILAN NOMME L'OBJET CHOISI, et non celui qui a pris sa place.
  bench.Feed(ManyVerdict(ArmoryCommand::kDepositMany, U32At(sent, kArgAt),
                         static_cast<std::uint16_t>(kThree - 1), 0));
  bench.Do();
  CHECK(bench.desk.notice() ==
        "2 pièce(s) rangée(s) sur 3. Première refusée, « " + std::string(kDaggerName) +
            " » : " + moonclient::ArmoryRefusalText(ArmoryResult::kItemGone));
}
