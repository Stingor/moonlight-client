// UN GESTE GROUPÉ DE L'ARMURERIE : la file découpée par seize, une commande en
// vol à la fois, au pas du serveur, et le bilan — les faites, les autres, le
// premier refus et l'entrée qu'il vise, et l'arrêt que le serveur dit à part.

#include "ro/sim/armory_batch.h"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"

using ro::sim::ArmoryBatch;
using ro::sim::ArmoryBatchChunk;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryVerdict;
using ro::sim::kArmoryManyMost;

namespace {

constexpr std::uint32_t kNowMs = 50'000;
// Vingt pièces : une commande pleine, puis quatre.
constexpr std::size_t kTwenty = 20;
constexpr std::size_t kTail = kTwenty - kArmoryManyMost;
constexpr std::uint32_t kFirstPiece = 100;

[[nodiscard]] std::vector<std::uint32_t> Pieces(std::size_t count) {
  std::vector<std::uint32_t> pieces(count);
  std::iota(pieces.begin(), pieces.end(), kFirstPiece);
  return pieces;
}

// Le verdict de `chunk` : `done` faites, puis `result` au rang `rank`.
[[nodiscard]] ArmoryVerdict VerdictOf(const ArmoryBatchChunk& chunk, std::size_t done,
                                      ArmoryResult result = ArmoryResult::kOk,
                                      std::uint32_t rank = 0) {
  return ArmoryVerdict{.command = chunk.command,
                       .result = result,
                       .arg = chunk.request_no,
                       .piece_no = rank,
                       .count = static_cast<std::uint16_t>(done),
                       .remaining = static_cast<std::uint16_t>(chunk.entries.size() - done)};
}

// LE `piece_no` D'UN VERDICT GROUPÉ : le rang du premier refus, celui de
// l'arrêt et son refus.
[[nodiscard]] std::uint32_t ManyRanks(std::uint32_t refused_rank, std::uint32_t stopped_rank,
                                      ArmoryResult stop) {
  return refused_rank | (stopped_rank << ro::sim::kArmoryManyStopShift) |
         (static_cast<std::uint32_t>(stop) << ro::sim::kArmoryManyStopResultShift);
}

// Envoie la commande due à `now_ms`, qui doit l'être.
[[nodiscard]] ArmoryBatchChunk SendDue(ArmoryBatch& batch, std::uint32_t now_ms) {
  const std::optional<ArmoryBatchChunk> chunk = batch.Due(now_ms);
  REQUIRE(chunk.has_value());
  batch.NoteSent(chunk->request_no, now_ms);
  return *chunk;
}

}  // namespace

TEST_CASE("Geste groupé : le groupe part par seize, une commande à la fois",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
  CHECK(batch.running());
  // Un second groupe attend que le premier finisse.
  CHECK_FALSE(batch.Start(ArmoryCommand::kDepositMany, Pieces(1)));

  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  CHECK(first.command == ArmoryCommand::kWithdrawMany);
  CHECK(first.request_no != 0);
  REQUIRE(first.entries.size() == kArmoryManyMost);
  CHECK(first.entries.front() == kFirstPiece);
  // En vol : rien d'autre ne part.
  CHECK_FALSE(batch.Due(kNowMs + 60'000).has_value());
  CHECK(batch.Holds(ArmoryCommand::kWithdrawMany, kFirstPiece));
  CHECK(batch.Holds(ArmoryCommand::kWithdrawMany, kFirstPiece + kTwenty - 1));
  CHECK_FALSE(batch.Holds(ArmoryCommand::kDepositMany, kFirstPiece));

  // Toutes faites : la suite attend le pas du serveur.
  REQUIRE(batch.ReceiveVerdict(VerdictOf(first, first.entries.size())));
  CHECK_FALSE(batch.Holds(ArmoryCommand::kWithdrawMany, kFirstPiece));
  const std::uint32_t pace =
      ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost);
  CHECK_FALSE(batch.Due(kNowMs + pace - 1).has_value());
  const ArmoryBatchChunk second = SendDue(batch, kNowMs + pace);
  CHECK(second.request_no != first.request_no);
  REQUIRE(second.entries.size() == kTail);
  CHECK(second.entries.front() == kFirstPiece + kArmoryManyMost);

  const std::uint32_t finished = batch.finished_revision();
  REQUIRE(batch.ReceiveVerdict(VerdictOf(second, kTail)));
  CHECK_FALSE(batch.running());
  CHECK(batch.finished_revision() != finished);
  CHECK(batch.tally().asked == static_cast<int>(kTwenty));
  CHECK(batch.tally().done == static_cast<int>(kTwenty));
  CHECK(batch.tally().not_done == 0);
  CHECK(batch.tally().first_refusal == ArmoryResult::kOk);
  CHECK_FALSE(batch.tally().stopped);
  CHECK_FALSE(batch.Due(kNowMs + 60'000).has_value());
}

TEST_CASE("Geste groupé : un refus propre à une entrée n'arrête pas le groupe",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kDepositMany, Pieces(kTwenty)));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  // La troisième est une location : quinze rangées, une refusée.
  REQUIRE(batch.ReceiveVerdict(
      VerdictOf(first, kArmoryManyMost - 1, ArmoryResult::kRental, /*rank=*/3)));
  CHECK(batch.running());
  CHECK(batch.tally().first_refusal == ArmoryResult::kRental);
  CHECK(batch.tally().first_refused_entry == kFirstPiece + 2);

  // Un autre refus d'entrée plus loin ne remplace pas le premier.
  const ArmoryBatchChunk second = SendDue(
      batch, kNowMs + ro::sim::ArmoryManyPaceMs(ArmoryCommand::kDepositMany, kArmoryManyMost));
  REQUIRE(batch.ReceiveVerdict(VerdictOf(second, kTail - 1, ArmoryResult::kItemGone, 1)));
  CHECK_FALSE(batch.running());
  CHECK_FALSE(batch.tally().stopped);
  CHECK(batch.tally().done == static_cast<int>(kTwenty - 2));
  CHECK(batch.tally().not_done == 2);
  CHECK(batch.tally().first_refusal == ArmoryResult::kRental);
  CHECK(batch.tally().first_refused_entry == kFirstPiece + 2);
}

TEST_CASE("Geste groupé : un refus de session arrête le groupe, sans rien défaire",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  // L'Inventory se remplit à la cinquième : quatre prises, le reste non fait.
  REQUIRE(batch.ReceiveVerdict(VerdictOf(first, 4, ArmoryResult::kInventoryFull, 5)));
  CHECK_FALSE(batch.running());
  CHECK(batch.tally().stopped);
  CHECK(batch.tally().done == 4);
  CHECK(batch.tally().not_done == static_cast<int>(kTwenty - 4));
  CHECK(batch.tally().first_refusal == ArmoryResult::kInventoryFull);
  // UN REFUS DU SAC ne tient pas à la cinquième : il ne la nomme pas.
  CHECK(batch.tally().first_refused_entry == 0);
  CHECK(batch.tally().stop_refusal == ArmoryResult::kInventoryFull);
  CHECK_FALSE(batch.Holds(ArmoryCommand::kWithdrawMany, kFirstPiece + kTwenty - 1));
}

TEST_CASE("Geste groupé : l'arrêt dit à part n'est pas masqué par un refus de pièce",
          "[sim][armory][batch]") {
  SECTION("prendre : une pièce inconnue en 2e, l'Inventory plein en 3e") {
    // Le cas du robot du serveur : NO_PIECE au rang 2, arrêt au rang 3 sur
    // INVENTORY_FULL, une prise.
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(VerdictOf(first, 1, ArmoryResult::kNoPiece,
                                           ManyRanks(2, 3, ArmoryResult::kInventoryFull))));
    CHECK_FALSE(batch.running());
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().done == 1);
    CHECK(batch.tally().not_done == static_cast<int>(kTwenty - 1));
    CHECK(batch.tally().first_refusal == ArmoryResult::kNoPiece);
    CHECK(batch.tally().first_refused_entry == kFirstPiece + 1);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kInventoryFull);
    CHECK_FALSE(batch.Due(kNowMs + ro::sim::kArmoryManyCadenceMs).has_value());
  }
  SECTION("ranger : une location en 1re, la base en échec en 2e") {
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kDepositMany, Pieces(3)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(
        VerdictOf(first, 0, ArmoryResult::kRental, ManyRanks(1, 2, ArmoryResult::kFail))));
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().not_done == 3);
    CHECK(batch.tally().first_refusal == ArmoryResult::kRental);
    CHECK(batch.tally().first_refused_entry == kFirstPiece);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kFail);
  }
  SECTION("arrêt simple : l'Inventory plein dès la première entrée") {
    // LES DEUX RANGS ÉGAUX : le premier refus est l'arrêt, lu malgré les
    // octets hauts.
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(VerdictOf(first, 0, ArmoryResult::kInventoryFull,
                                           ManyRanks(1, 1, ArmoryResult::kInventoryFull))));
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().not_done == static_cast<int>(kTwenty));
    CHECK(batch.tally().first_refusal == ArmoryResult::kInventoryFull);
    CHECK(batch.tally().first_refused_entry == 0);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kInventoryFull);
    CHECK_FALSE(batch.Due(kNowMs + ro::sim::kArmoryManyCadenceMs).has_value());
  }
  SECTION("arrêt simple : la garde refuse avant la première entrée") {
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kDepositMany, Pieces(3)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(
        VerdictOf(first, 0, ArmoryResult::kNotOpen, ManyRanks(1, 1, ArmoryResult::kNotOpen))));
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().not_done == 3);
    CHECK(batch.tally().first_refusal == ArmoryResult::kNotOpen);
    // LA GARDE N'ACCUSE PAS la pièce du rang 1, qu'elle n'a pas lue.
    CHECK(batch.tally().first_refused_entry == 0);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kNotOpen);
  }
  SECTION("dans le deuxième lot : les rangs comptent depuis sa première entrée") {
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(VerdictOf(first, kArmoryManyMost)));
    const ArmoryBatchChunk second = SendDue(
        batch, kNowMs + ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost));
    REQUIRE(second.entries.size() == kTail);
    // UNE LOCATION AU RANG 2 du deuxième lot, la base en échec au rang 3.
    REQUIRE(batch.ReceiveVerdict(
        VerdictOf(second, 1, ArmoryResult::kRental, ManyRanks(2, 3, ArmoryResult::kFail))));
    CHECK_FALSE(batch.running());
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().done == static_cast<int>(kArmoryManyMost + 1));
    CHECK(batch.tally().not_done == static_cast<int>(kTail - 1));
    CHECK(batch.tally().first_refusal == ArmoryResult::kRental);
    CHECK(batch.tally().first_refused_entry == kFirstPiece + kArmoryManyMost + 1);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kFail);
    CHECK_FALSE(batch.Due(kNowMs + 2 * ro::sim::kArmoryManyCadenceMs).has_value());
  }
  SECTION("un arrêt que le serveur ne motive pas se dit comme un échec") {
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(
        VerdictOf(first, 2, ArmoryResult::kOk, ManyRanks(0, 3, ArmoryResult::kOk))));
    CHECK_FALSE(batch.running());
    CHECK(batch.tally().stopped);
    CHECK(batch.tally().done == 2);
    CHECK(batch.tally().first_refusal == ArmoryResult::kOk);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kFail);
  }
  SECTION("sans arrêt, un refus de pièce laisse le groupe continuer") {
    ArmoryBatch batch;
    REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
    const ArmoryBatchChunk first = SendDue(batch, kNowMs);
    REQUIRE(batch.ReceiveVerdict(VerdictOf(first, kArmoryManyMost - 1, ArmoryResult::kNoPiece,
                                           ManyRanks(2, 0, ArmoryResult::kOk))));
    CHECK(batch.running());
    CHECK(batch.tally().first_refused_entry == kFirstPiece + 1);
    CHECK(batch.tally().stop_refusal == ArmoryResult::kOk);
  }
}

TEST_CASE("Geste groupé : trop vite, la même commande repart au pas suivant",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(3)));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  REQUIRE(batch.ReceiveVerdict(VerdictOf(first, 0, ArmoryResult::kTooFast)));
  CHECK(batch.running());
  CHECK(batch.tally().first_refusal == ArmoryResult::kOk);
  CHECK(batch.tally().not_done == 0);
  const std::uint32_t pace = ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, 3);
  CHECK_FALSE(batch.Due(kNowMs + pace - 1).has_value());
  const ArmoryBatchChunk again = SendDue(batch, kNowMs + pace);
  CHECK(again.entries == first.entries);
  CHECK(again.request_no != first.request_no);
}

TEST_CASE("Geste groupé : un verdict étranger ne le touche pas, et l'abandon compte le reste",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  ArmoryVerdict other = VerdictOf(first, first.entries.size());
  other.arg = first.request_no + 1;
  CHECK_FALSE(batch.ReceiveVerdict(other));
  other = VerdictOf(first, first.entries.size());
  other.command = ArmoryCommand::kDepositMany;
  CHECK_FALSE(batch.ReceiveVerdict(other));
  CHECK(batch.running());

  batch.Abort();
  CHECK_FALSE(batch.running());
  CHECK(batch.tally().stopped);
  CHECK(batch.tally().done == 0);
  CHECK(batch.tally().not_done == static_cast<int>(kTwenty));
  // Le verdict tardif de la commande abandonnée ne répond plus à rien.
  CHECK_FALSE(batch.ReceiveVerdict(VerdictOf(first, first.entries.size())));
}

TEST_CASE("Geste groupé : un groupe vide ou d'une commande non groupée ne commence pas",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  CHECK_FALSE(batch.Start(ArmoryCommand::kWithdrawMany, {}));
  CHECK_FALSE(batch.Start(ArmoryCommand::kWithdraw, Pieces(2)));
  CHECK_FALSE(batch.running());
  CHECK_FALSE(batch.Due(kNowMs).has_value());
}

TEST_CASE("Geste groupé : le pas suit la cadence et le budget du serveur", "[sim][armory][batch]") {
  // Une entrée : la cadence de la famille.
  CHECK(ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, 1) ==
        ro::sim::kArmoryManyCadenceMs);
  // Seize à ranger : 4 × 16 + 2 unités de 25 ms.
  CHECK(ro::sim::ArmoryManyPaceMs(ArmoryCommand::kDepositMany, kArmoryManyMost) == 1650);
  // Seize à prendre : 2 × 16 + 1 unités, sous la cadence.
  CHECK(ro::sim::ArmoryManyPaceMs(ArmoryCommand::kWithdrawMany, kArmoryManyMost) ==
        ro::sim::kArmoryManyCadenceMs);
  CHECK(ro::sim::ArmoryRefusalIsPerEntry(ArmoryResult::kRental));
  CHECK(ro::sim::ArmoryRefusalIsPerEntry(ArmoryResult::kCostumesFull));
  CHECK_FALSE(ro::sim::ArmoryRefusalIsPerEntry(ArmoryResult::kInventoryFull));
  CHECK_FALSE(ro::sim::ArmoryRefusalIsPerEntry(ArmoryResult::kNotOpen));
  CHECK_FALSE(ro::sim::ArmoryRefusalIsPerEntry(ArmoryResult::kTooFast));
}

TEST_CASE("Geste groupé : une entrée sautée sort de la file, la commande en vol reste",
          "[sim][armory][batch]") {
  ArmoryBatch batch;
  const std::vector<std::uint32_t> pieces = Pieces(kTwenty);
  REQUIRE(batch.Start(ArmoryCommand::kDepositMany, pieces));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  const std::uint32_t in_flight = first.entries.front();
  const std::uint32_t queued = pieces.back();
  CHECK(batch.Holds(ArmoryCommand::kDepositMany, in_flight));
  CHECK(batch.Holds(ArmoryCommand::kDepositMany, queued));
  CHECK_FALSE(batch.Holds(ArmoryCommand::kWithdrawMany, queued));

  // L'entrée en vol ne se saute pas : son verdict la comptera.
  batch.Skip(in_flight, ArmoryResult::kItemGone);
  CHECK(batch.tally().not_done == 0);
  CHECK(batch.Holds(ArmoryCommand::kDepositMany, in_flight));

  batch.Skip(queued, ArmoryResult::kItemGone);
  CHECK_FALSE(batch.Holds(ArmoryCommand::kDepositMany, queued));
  CHECK(batch.tally().not_done == 1);
  CHECK(batch.tally().first_refusal == ArmoryResult::kItemGone);
  CHECK(batch.tally().first_refused_entry == queued);

  REQUIRE(batch.ReceiveVerdict(VerdictOf(first, first.entries.size())));
  const std::uint32_t pace =
      ro::sim::ArmoryManyPaceMs(ArmoryCommand::kDepositMany, first.entries.size());
  const ArmoryBatchChunk second = SendDue(batch, kNowMs + pace);
  CHECK(second.entries.size() == kTail - 1);
  REQUIRE(batch.ReceiveVerdict(VerdictOf(second, second.entries.size())));
  CHECK_FALSE(batch.running());
  CHECK(batch.tally().done == static_cast<int>(kTwenty - 1));

  // UNE FILE VIDÉE PAR SAUTS, sans commande en vol : le groupe finit, sans
  // s'être arrêté.
  ArmoryBatch skipped;
  REQUIRE(skipped.Start(ArmoryCommand::kDepositMany, Pieces(2)));
  const std::uint32_t revision = skipped.finished_revision();
  skipped.Skip(kFirstPiece, ArmoryResult::kItemGone);
  CHECK(skipped.running());
  skipped.Skip(kFirstPiece + 1, ArmoryResult::kItemGone);
  CHECK_FALSE(skipped.running());
  CHECK_FALSE(skipped.tally().stopped);
  CHECK(skipped.tally().not_done == 2);
  CHECK(skipped.finished_revision() != revision);
}

TEST_CASE("Geste groupé : l'armurerie rendue l'oublie, sans bilan", "[sim][armory][batch]") {
  ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(kTwenty)));
  const ArmoryBatchChunk first = SendDue(batch, kNowMs);
  const std::uint32_t revision = batch.finished_revision();
  batch.Forget();
  CHECK_FALSE(batch.running());
  CHECK(batch.finished_revision() == revision);
  CHECK_FALSE(batch.Holds(ArmoryCommand::kWithdrawMany, first.entries.front()));
  CHECK_FALSE(batch.Due(kNowMs + ro::sim::kArmoryManyCadenceMs).has_value());
  CHECK_FALSE(batch.ReceiveVerdict(VerdictOf(first, first.entries.size())));
  // Un groupe neuf peut commencer.
  CHECK(batch.Start(ArmoryCommand::kWithdrawMany, Pieces(1)));
}
