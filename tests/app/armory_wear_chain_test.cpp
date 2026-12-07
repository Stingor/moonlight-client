// UNE PIÈCE RANGÉE À PORTER — contre un serveur en boucle locale : le retrait
// part d'abord, puis l'équipement, dès que le sac tient CETTE pièce. Chaque
// issue est jouée : retrait refusé, retrait sans réponse, pièce qui n'arrive
// pas, pièce déjà portée, simple « Prendre », armurerie fermée entre les deux,
// ligne effacée par le serveur parce qu'aucun set ne la cite.

#include "items/armory_wear_chain.h"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryWearChain;
using moonclient::kArmoryWearArrivalMs;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryPieceFrame;
using ro::test_support::ArmoryPieceGoneFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kGuard = 2101;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint32_t kStoredNo = 101;
constexpr std::uint16_t kGuardSlot = 52;
// Une pièce jumelle, sur moi, et sa place au sac ; puis une copie portée.
constexpr std::uint32_t kTwinNo = 102;
constexpr std::uint16_t kTwinSlot = 53;
constexpr std::uint16_t kWornCopySlot = 54;
// Au-delà du délai de grâce de toute commande.
constexpr std::uint32_t kLongSilenceMs = ro::sim::kArmoryOrderGraceMs + 1;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] ArmoryEntrySpec Guard(ro::sim::ArmoryWhere where, std::uint16_t bag_slot = 0) {
  return {.piece_no = kStoredNo,
          .where = static_cast<std::uint8_t>(where),
          .bag_slot = bag_slot,
          .item_id = kGuard,
          .type = kArmorType,
          .location = ro::sim::kEquipShield};
}

[[nodiscard]] std::vector<std::uint8_t> WearFrame(std::uint16_t bag_slot = kGuardSlot,
                                                  std::uint32_t position = ro::sim::kEquipShield) {
  ro::proto::CzReqWearEquip wear;
  wear.index = bag_slot;
  wear.position = position;
  return ro::proto::Encode(wear);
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

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }
  [[nodiscard]] std::vector<std::uint8_t> Wear(int timeout_ms = 2000) {
    return server.Receive(ro::proto::CzReqWearEquip::kWireSize, timeout_ms);
  }
  [[nodiscard]] bool Silent() { return Wear(kSilenceMs).empty(); }

  void Feed(std::vector<std::uint8_t> bytes) {
    REQUIRE(desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms) == ro::net::FrameOutcome::kApplied);
  }
  void Do(ArmoryWindowAction asked = {}) { desk.Apply(asked, state, link, world, now_ms); }

  void Open() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    List(Guard(ro::sim::ArmoryWhere::kStored));
  }

  // LA LISTE D'UNE OUVERTURE, cette seule pièce dedans.
  void List(const ArmoryEntrySpec& entry) {
    const std::vector<ArmoryEntrySpec> entries = {entry};
    Feed(ArmoryListStartFrame(1, kMaxPieces, {}));
    Feed(ArmoryListFrame(entries));
    Feed(ArmoryListEndFrame(1));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = 1}));
  }

  // « Équiper » : le retrait part.
  void AskWear() {
    Do({.verb = ArmoryVerb::kWithdrawWear, .piece_no = kStoredNo});
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  }

  void WithdrawVerdict(ArmoryResult result) {
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kWithdraw),
                             .result = Wire(result),
                             .arg = kStoredNo,
                             .piece_no = kStoredNo,
                             .count = static_cast<std::uint16_t>(result == ArmoryResult::kOk)}));
  }

  // LA PIÈCE ARRIVE AU SAC : la différence du serveur, et l'objet lui-même.
  void Arrive(std::uint32_t worn_at = 0) {
    Feed(ArmoryPieceFrame(Guard(ro::sim::ArmoryWhere::kOnMe, kGuardSlot)));
    PutInBag(worn_at);
  }

  void PutInBag(std::uint32_t worn_at = 0, std::uint16_t bag_slot = kGuardSlot) {
    ro::sim::InventoryItem guard;
    guard.client_slot = bag_slot;
    guard.item_id = kGuard;
    guard.type = kArmorType;
    guard.amount = 1;
    guard.wearable_at = ro::sim::kEquipShield;
    guard.worn_at = worn_at;
    guard.identified = true;
    world.inventory().Put(guard);
  }
};

}  // namespace

TEST_CASE("Armurerie : « Équiper » retire la pièce, puis la porte à son arrivée au sac",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  // PAS AVANT QUE LE SAC LA TIENNE.
  bench.Do();
  CHECK(bench.Silent());
  bench.Arrive();
  bench.Do();
  CHECK(bench.Wear() == WearFrame());
  // UNE FOIS : l'enchaînement est fini.
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : « Équiper » une pièce hors set, dont le serveur efface la ligne",
          "[app][armory]") {
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  // UNE JUMELLE SUR MOI tient déjà un exemplaire identique, et une copie
  // portée n'est la pièce de personne.
  ArmoryEntrySpec twin = Guard(ro::sim::ArmoryWhere::kOnMe, kTwinSlot);
  twin.piece_no = kTwinNo;
  const std::vector<ArmoryEntrySpec> entries = {Guard(ro::sim::ArmoryWhere::kStored), twin};
  bench.Feed(ArmoryListStartFrame(2, kMaxPieces, {}));
  bench.Feed(ArmoryListFrame(entries));
  bench.Feed(ArmoryListEndFrame(2));
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = 2}));
  bench.PutInBag(0, kTwinSlot);
  bench.PutInBag(ro::sim::kEquipShield, kWornCopySlot);

  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Feed(ArmoryPieceGoneFrame(kStoredNo));
  REQUIRE(bench.desk.armory().Find(kStoredNo) == nullptr);
  // NI L'EXEMPLAIRE DE LA JUMELLE, NI LA COPIE PORTÉE.
  bench.Do();
  CHECK(bench.Silent());
  // L'OBJET ARRIVE : c'est lui qui se porte.
  bench.PutInBag();
  bench.Do();
  CHECK(bench.Wear() == WearFrame());
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : une pièce lâchée sur une case s'y porte, pas à la première libre",
          "[app][armory]") {
  constexpr std::uint32_t kRing = 2601;
  constexpr std::uint8_t kAccessoryType = 4;
  constexpr std::uint32_t kEitherHand =
      ro::sim::kEquipAccessoryLeft | ro::sim::kEquipAccessoryRight;
  Bench bench;
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  ArmoryEntrySpec ring = Guard(ro::sim::ArmoryWhere::kStored);
  ring.item_id = kRing;
  ring.type = kAccessoryType;
  ring.location = kEitherHand;
  bench.List(ring);
  // LÂCHÉE SUR L'ACCESSOIRE DE GAUCHE.
  bench.desk.WithdrawAndWear(kStoredNo, {.aimed_at = ro::sim::kEquipAccessoryLeft}, bench.link,
                             bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  bench.WithdrawVerdict(ArmoryResult::kOk);
  ring.where = static_cast<std::uint8_t>(ro::sim::ArmoryWhere::kOnMe);
  ring.bag_slot = kGuardSlot;
  bench.Feed(ArmoryPieceFrame(ring));
  ro::sim::InventoryItem held;
  held.client_slot = kGuardSlot;
  held.item_id = kRing;
  held.type = kAccessoryType;
  held.amount = 1;
  held.wearable_at = kEitherHand;
  held.identified = true;
  bench.world.inventory().Put(held);
  bench.Do();
  CHECK(bench.Wear() == WearFrame(kGuardSlot, ro::sim::kEquipAccessoryLeft));
}

TEST_CASE("Armurerie : « Prendre » seul ne porte pas la pièce", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Arrive();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un retrait refusé n'équipe rien, même si la pièce vient ensuite",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kBound);
  bench.Arrive();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : un retrait resté sans réponse abandonne l'équipement", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.now_ms += kLongSilenceMs;
  bench.Do();
  // UN « PRENDRE » ULTÉRIEUR DE LA MÊME PIÈCE ne le ranime pas : elle sort, et
  // reste au sac.
  bench.Do({.verb = ArmoryVerb::kWithdraw, .piece_no = kStoredNo});
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kStoredNo));
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Arrive();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : une pièce qui n'arrive pas à temps n'est plus portée", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.now_ms += kArmoryWearArrivalMs;
  bench.Do();
  bench.Arrive();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : arrivée à temps mais jugée en retard, la pièce ne se porte plus",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Arrive();
  // L'INTERFACE CACHÉE n'a pas fait tourner le bureau : il ne la revoit
  // qu'après le délai.
  bench.now_ms += kArmoryWearArrivalMs;
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : une pièce déjà portée à son arrivée ne se redemande pas", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Arrive(ro::sim::kEquipShield);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : fermée entre les deux temps, la pièce ne se porte pas", "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.state.open = false;
  bench.Do();
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  // ROUVERTE, la liste dit la pièce au sac, et le sac la tient : l'enchaînement
  // abandonné à la fermeture ne revient pas.
  bench.desk.Open(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
  bench.List(Guard(ro::sim::ArmoryWhere::kOnMe, kGuardSlot));
  bench.PutInBag();
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : l'armurerie perdue entre les deux temps, la pièce ne se porte pas",
          "[app][armory]") {
  Bench bench;
  bench.Open();
  bench.AskWear();
  bench.WithdrawVerdict(ArmoryResult::kOk);
  bench.Arrive();
  // UN AUTRE COMPTE DE JEU A PRIS L'ARMURERIE, et un verdict le dit avant le
  // second temps : la session ne la tient plus.
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                                 .result = Wire(ArmoryResult::kInUse),
                                 .arg = kGuardSlot}));
  bench.desk.Compose({}, bench.world);
  REQUIRE(bench.desk.view().blocked);
  bench.Do();
  CHECK(bench.Silent());
}

TEST_CASE("Armurerie : l'enchaînement d'équipement ne répond qu'au retrait de sa pièce",
          "[app][armory]") {
  ArmoryWearChain chain;
  chain.Start(kStoredNo, {});
  // Un dépôt au même argument n'est pas un retrait ; un retrait d'une autre
  // pièce non plus.
  chain.Resolve({.command = ArmoryCommand::kDeposit, .arg = kStoredNo, .count = 1}, kNowMs);
  chain.Resolve({.command = ArmoryCommand::kWithdraw, .arg = kStoredNo + 1, .count = 1}, kNowMs);
  chain.Resolve({.command = ArmoryCommand::kWithdraw, .arg = kStoredNo, .count = 0}, kNowMs);
  // Fait sans rien sortir : l'enchaînement s'arrête.
  CHECK(chain.empty());

  chain.Start(kStoredNo, {});
  chain.Resolve({.command = ArmoryCommand::kWithdraw, .arg = kStoredNo + 1, .count = 1}, kNowMs);
  CHECK_FALSE(chain.empty());
  chain.Drop(kStoredNo);
  CHECK(chain.empty());
}
