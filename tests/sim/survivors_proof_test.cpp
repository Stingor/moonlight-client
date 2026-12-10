// LA PREUVE D'UNE PARTIE CLASSÉE : une partie jouée survit à son rejeu, et tout
// ce qui la fausse — son journal, son départ, ses composantes — la réfute.

#include "ro/sim/survivors_proof.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_week.h"

#include "support/survivors_fixture.h"
#include "support/survivors_proof_fixture.h"
#include "support/survivors_terrain_fixture.h"

using ro::sim::ProveSurvivorsRun;
using ro::sim::SurvivorsJournal;
using ro::sim::SurvivorsOutcome;
using ro::sim::SurvivorsPlay;
using ro::sim::SurvivorsProof;
using ro::sim::SurvivorsProofFlaw;
using ro::sim::SurvivorsProofVerdict;
using ro::sim::SurvivorsRules;
using ro::sim::SurvivorsRun;
using ro::sim::SurvivorsRunClaim;
using ro::sim::SurvivorsStart;
using ro::sim::SurvivorsTally;
using ro::test_support::kShortRunSteps;
using ro::test_support::kTerrainArenaId;
using ro::test_support::PlayedRun;

namespace {

constexpr std::uint64_t kSeed = 20261124;
constexpr std::uint64_t kOtherSeed = 20261125;
constexpr std::uint16_t kUnknownId = 999;

[[nodiscard]] const SurvivorsRules& ShortRules() { return ro::test_support::ShortRankedRules(); }

[[nodiscard]] std::uint16_t MageClassId() { return ShortRules().classes.front().class_id; }

// Les règles courtes, leur dernière classe mise hors classement : le catalogue
// livré n'en a plus, et la garde doit rester éprouvée.
[[nodiscard]] const SurvivorsRules& RulesWithFreePlayClass() {
  static const std::vector<ro::sim::ClassRule> kClasses = [] {
    std::vector<ro::sim::ClassRule> classes(ShortRules().classes.begin(),
                                            ShortRules().classes.end());
    classes.back().free_play_only = true;
    return classes;
  }();
  static const SurvivorsRules kRules = [] {
    SurvivorsRules rules = ShortRules();
    rules.classes = kClasses;
    return rules;
  }();
  return kRules;
}

// Le lundi 2026-10-26 à 00:00 UTC, premier instant de la semaine 2026-W44.
[[nodiscard]] std::int64_t MondayOfWeek44() {
  return ro::sim::DayOfCivilDate(ro::sim::CivilDate{.year = 2026, .month = 10, .day = 26}) *
         ro::sim::kSecondsPerDay;
}
constexpr std::int64_t kDaysPerWeek = 7;
constexpr std::int64_t kSecondsPerWeek = kDaysPerWeek * ro::sim::kSecondsPerDay;

// Une partie jouée jusqu'à sa fin par le joueur scripté.
[[nodiscard]] PlayedRun PlayToEnd(const SurvivorsStart& start) {
  std::optional<PlayedRun> played = ro::test_support::PlayShortRun(start);
  REQUIRE(played.has_value());
  REQUIRE(played->tally.outcome != SurvivorsOutcome::kRunning);
  return std::move(*played);
}

// Ce que le serveur aurait rangé de cette partie classée.
[[nodiscard]] SurvivorsRunClaim ClaimOf(const SurvivorsStart& start, const SurvivorsTally& tally,
                                        std::span<const std::uint8_t> journal_bytes) {
  const std::optional<SurvivorsRunClaim> claim =
      ro::test_support::RankedClaimOf(start, tally, journal_bytes);
  REQUIRE(claim.has_value());
  return *claim;
}

// La partie classée de la graine d'essai, son journal et ce qu'elle a dit.
struct RankedRun {
  SurvivorsStart start;
  PlayedRun played;
  std::vector<std::uint8_t> bytes;
  SurvivorsRunClaim claim;
};

[[nodiscard]] RankedRun PlayRanked() {
  RankedRun ranked;
  ranked.start = ro::sim::RankedStartOf(ShortRules(), kSeed, MageClassId(), kTerrainArenaId);
  ranked.played = PlayToEnd(ranked.start);
  ranked.bytes = ro::sim::EncodeSurvivorsJournal(ranked.played.journal);
  ranked.claim = ClaimOf(ranked.start, ranked.played.tally, ranked.bytes);
  return ranked;
}

void RequireRefuted(const SurvivorsProof& proof, SurvivorsProofFlaw flaw) {
  INFO(proof.detail);
  REQUIRE(proof.verdict == SurvivorsProofVerdict::kRefuted);
  CHECK(proof.flaw == flaw);
  CHECK_FALSE(proof.detail.empty());
}

}  // namespace

TEST_CASE("Preuve survivors : une partie jouée survit à son rejeu", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();
  REQUIRE(ranked.played.tally.outcome == SurvivorsOutcome::kSurvived);
  REQUIRE(ranked.played.tally.survived_steps == kShortRunSteps);

  const SurvivorsProof proof = ProveSurvivorsRun(ShortRules(), ranked.claim, ranked.bytes);
  INFO(proof.detail);
  REQUIRE(proof.verdict == SurvivorsProofVerdict::kProven);
  CHECK(proof.flaw == SurvivorsProofFlaw::kNone);
  CHECK(proof.detail.empty());
  REQUIRE(proof.tally.has_value());
  CHECK(*proof.tally == ranked.played.tally);
}

TEST_CASE("Preuve survivors : une autre version de règles ne se juge pas", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();
  SurvivorsRunClaim other = ranked.claim;
  ++other.ruleset;
  const SurvivorsProof proof = ProveSurvivorsRun(ShortRules(), other, ranked.bytes);
  CHECK(proof.verdict == SurvivorsProofVerdict::kNotJudged);
  CHECK(proof.flaw == SurvivorsProofFlaw::kNone);
  CHECK_FALSE(proof.tally.has_value());
}

TEST_CASE("Preuve survivors : un journal illisible ou d'une autre version réfute",
          "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  // Coupé d'un octet, puis vide.
  const std::span<const std::uint8_t> cut(ranked.bytes.data(), ranked.bytes.size() - 1);
  RequireRefuted(ProveSurvivorsRun(ShortRules(), ranked.claim, cut),
                 SurvivorsProofFlaw::kUnreadableJournal);
  RequireRefuted(ProveSurvivorsRun(ShortRules(), ranked.claim, {}),
                 SurvivorsProofFlaw::kUnreadableJournal);

  // Le journal d'une autre version de règles que celle dite.
  SurvivorsJournal other = ranked.played.journal;
  ++other.ruleset_version;
  RequireRefuted(
      ProveSurvivorsRun(ShortRules(), ranked.claim, ro::sim::EncodeSurvivorsJournal(other)),
      SurvivorsProofFlaw::kOtherRuleset);
}

TEST_CASE("Preuve survivors : une classe ou une arène hors classement réfute", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  SurvivorsRunClaim claim = ranked.claim;
  claim.class_id = RulesWithFreePlayClass().classes.back().class_id;
  RequireRefuted(ProveSurvivorsRun(RulesWithFreePlayClass(), claim, ranked.bytes),
                 SurvivorsProofFlaw::kUnrankedBoard);
  claim.class_id = kUnknownId;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), claim, ranked.bytes),
                 SurvivorsProofFlaw::kUnrankedBoard);

  claim = ranked.claim;
  claim.arena_id = kUnknownId;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), claim, ranked.bytes),
                 SurvivorsProofFlaw::kUnrankedBoard);
}

TEST_CASE("Preuve survivors : un départ qui n'est pas celui du jeton réfute", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  // La graine dite n'est pas celle du journal.
  SurvivorsRunClaim other_seed = ranked.claim;
  other_seed.seed = kOtherSeed;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), other_seed, ranked.bytes),
                 SurvivorsProofFlaw::kOtherStart);

  // La partie a été jouée avec une vie de réserve : un départ chargé.
  SurvivorsStart loaded = ranked.start;
  loaded.lives = 1;
  const PlayedRun played = PlayToEnd(loaded);
  const std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsJournal(played.journal);
  const SurvivorsProof proof =
      ProveSurvivorsRun(ShortRules(), ClaimOf(ranked.start, played.tally, bytes), bytes);
  RequireRefuted(proof, SurvivorsProofFlaw::kOtherStart);
  CHECK(proof.detail.find("chargé") != std::string::npos);
}

TEST_CASE("Preuve survivors : un journal que le rejeu refuse réfute", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  // Un pas final au-delà de la fin : la partie s'arrête avant lui.
  SurvivorsJournal longer = ranked.played.journal;
  ++longer.final_step;
  const std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsJournal(longer);
  RequireRefuted(
      ProveSurvivorsRun(ShortRules(), ClaimOf(ranked.start, ranked.played.tally, bytes), bytes),
      SurvivorsProofFlaw::kUnplayable);
}

TEST_CASE("Preuve survivors : une partie coupée ou abandonnée n'a pas d'issue",
          "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  // Le journal s'arrête à mi-partie : elle court encore.
  SurvivorsJournal cut = ranked.played.journal;
  cut.final_step = kShortRunSteps / 2;
  std::erase_if(cut.entries,
                [&](const ro::sim::JournalEntry& entry) { return entry.step > cut.final_step; });
  std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsJournal(cut);
  SurvivorsRunClaim claim = ranked.claim;
  claim.components.journal_bytes = static_cast<std::uint32_t>(bytes.size());
  const SurvivorsProof running = ProveSurvivorsRun(ShortRules(), claim, bytes);
  RequireRefuted(running, SurvivorsProofFlaw::kUnfinished);
  CHECK(running.tally.has_value());

  // La partie abandonnée à mi-chemin.
  auto run = SurvivorsRun::Start(ShortRules(), ranked.start);
  REQUIRE(run.has_value());
  SurvivorsPlay play(std::move(*run));
  ro::test_support::PlayScripted(play, kShortRunSteps / 2);
  play.Abandon();
  bytes = ro::sim::EncodeSurvivorsJournal(play.journal());
  claim.components.journal_bytes = static_cast<std::uint32_t>(bytes.size());
  RequireRefuted(ProveSurvivorsRun(ShortRules(), claim, bytes), SurvivorsProofFlaw::kUnfinished);
}

TEST_CASE("Preuve survivors : des composantes gonflées réfutent", "[sim][survivors]") {
  const RankedRun ranked = PlayRanked();

  SurvivorsRunClaim richer = ranked.claim;
  ++richer.components.kill_points;
  const SurvivorsProof proof = ProveSurvivorsRun(ShortRules(), richer, ranked.bytes);
  RequireRefuted(proof, SurvivorsProofFlaw::kOtherTally);
  CHECK(proof.detail.find("points de tués") != std::string::npos);
  REQUIRE(proof.tally.has_value());
  CHECK(*proof.tally == ranked.played.tally);

  SurvivorsRunClaim victorious = ranked.claim;
  victorious.components.outcome = SurvivorsOutcome::kVictory;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), victorious, ranked.bytes),
                 SurvivorsProofFlaw::kOtherTally);

  SurvivorsRunClaim other_size = ranked.claim;
  ++other_size.components.journal_bytes;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), other_size, ranked.bytes),
                 SurvivorsProofFlaw::kOtherTally);
}

TEST_CASE("Preuve survivors : un défi se prouve à la semaine de son jeton", "[sim][survivors]") {
  const std::int64_t issued_at = MondayOfWeek44();
  const ro::sim::IsoWeek week = ro::sim::IsoWeekOfInstant(issued_at);
  REQUIRE(week == ro::sim::IsoWeek{.year = 2026, .week = 44});
  const SurvivorsStart start =
      ro::sim::WeekChallengeStart(ShortRules(), week, MageClassId(), kTerrainArenaId);
  REQUIRE(start.seed == ro::sim::SeedOfWeek(week.year, week.week));
  REQUIRE(start.first_skill_id == ro::sim::WeekChallengeSkill(ShortRules(), week));

  const PlayedRun played = PlayToEnd(start);
  const std::vector<std::uint8_t> bytes = ro::sim::EncodeSurvivorsJournal(played.journal);
  SurvivorsRunClaim claim = ClaimOf(start, played.tally, bytes);
  claim.challenge = true;
  claim.issued_at_utc_s = issued_at;
  const SurvivorsProof proof = ProveSurvivorsRun(ShortRules(), claim, bytes);
  INFO(proof.detail);
  CHECK(proof.verdict == SurvivorsProofVerdict::kProven);

  // Le même journal, dit d'un jeton de la semaine suivante : sa graine n'est
  // plus celle de la semaine, puis son départ non plus.
  SurvivorsRunClaim next_week = claim;
  next_week.issued_at_utc_s = issued_at + kSecondsPerWeek;
  RequireRefuted(ProveSurvivorsRun(ShortRules(), next_week, bytes),
                 SurvivorsProofFlaw::kOtherStart);
  const ro::sim::IsoWeek following = ro::sim::IsoWeekOfInstant(next_week.issued_at_utc_s);
  next_week.seed = ro::sim::SeedOfWeek(following.year, following.week);
  RequireRefuted(ProveSurvivorsRun(ShortRules(), next_week, bytes),
                 SurvivorsProofFlaw::kOtherStart);

  // Dit en partie classée, un défi ne passe pas s'il a imposé un skill.
  if (start.first_skill_id != 0) {
    SurvivorsRunClaim ranked = claim;
    ranked.challenge = false;
    RequireRefuted(ProveSurvivorsRun(ShortRules(), ranked, bytes), SurvivorsProofFlaw::kOtherStart);
  }
}

TEST_CASE("Preuve survivors : le journal du catalogue livré inscrit le départ qu'elle attend",
          "[sim][survivors]") {
  // Une partie classée ou un défi de chaque classe classée, sur chaque arène
  // livrée : le départ que son journal inscrit est celui que la preuve refait,
  // sans quoi toute partie honnête serait réfutée.
  const SurvivorsRules& rules = ro::sim::ShippedSurvivorsRules();
  const ro::sim::IsoWeek week = ro::sim::IsoWeekOfInstant(MondayOfWeek44());
  std::size_t boards = 0;
  for (const ro::sim::ClassRule& hero_class : rules.classes) {
    if (hero_class.free_play_only) continue;
    for (const ro::sim::ArenaRule& arena : rules.arenas) {
      if (!arena.ranked) continue;
      for (const SurvivorsStart& start :
           {ro::sim::RankedStartOf(rules, kSeed, hero_class.class_id, arena.arena_id),
            ro::sim::WeekChallengeStart(rules, week, hero_class.class_id, arena.arena_id)}) {
        INFO("classe " << hero_class.key << ", arène " << arena.key);
        auto run = SurvivorsRun::Start(rules, start);
        REQUIRE(run.has_value());
        const SurvivorsPlay play(std::move(*run));
        CHECK(play.journal().start == start);
        CHECK(play.journal().ruleset_version == rules.ruleset_version);
        CHECK(ro::sim::IsNeutralStart(start));
        ++boards;
      }
    }
  }
  CHECK(boards > 0);
}

TEST_CASE("Calendrier survivors : la semaine d'un instant change le lundi à minuit UTC",
          "[sim][survivors]") {
  const std::int64_t monday = MondayOfWeek44();
  CHECK(ro::sim::IsoWeekOfInstant(monday) == ro::sim::IsoWeek{.year = 2026, .week = 44});
  CHECK(ro::sim::IsoWeekOfInstant(monday - 1) == ro::sim::IsoWeek{.year = 2026, .week = 43});
  CHECK(ro::sim::IsoWeekOfInstant(monday + kSecondsPerWeek - 1) ==
        ro::sim::IsoWeek{.year = 2026, .week = 44});
  // Avant 1970, la division arrondit vers le bas : le 1969-12-31 est en 1970-W01.
  CHECK(ro::sim::IsoWeekOfInstant(-1) == ro::sim::IsoWeek{.year = 1970, .week = 1});
}
