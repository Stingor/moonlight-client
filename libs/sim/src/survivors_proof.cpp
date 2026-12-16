#include "ro/sim/survivors_proof.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "ro/core/error.h"
#include "ro/sim/survivors_journal.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"
#include "ro/sim/survivors_week.h"

namespace ro::sim {
namespace {

[[nodiscard]] SurvivorsProof Refuted(SurvivorsProofFlaw flaw, std::string detail,
                                     std::optional<SurvivorsTally> tally = std::nullopt) {
  return SurvivorsProof{.verdict = SurvivorsProofVerdict::kRefuted,
                        .flaw = flaw,
                        .detail = std::move(detail),
                        .tally = tally};
}

// Ajoute « nom a ≠ b » quand les deux valeurs diffèrent.
void Oppose(std::string& detail, const char* name, std::uint64_t left, std::uint64_t right) {
  if (left == right) return;
  if (!detail.empty()) detail += ", ";
  detail += std::string(name) + " " + std::to_string(left) + " ≠ " + std::to_string(right);
}

// Le départ du journal face à celui du tableau, valeur par valeur ; un départ
// qui ne diffère que par sa méta se dit chargé.
[[nodiscard]] std::string StartDifference(const SurvivorsStart& journal,
                                          const SurvivorsStart& expected) {
  std::string detail;
  Oppose(detail, "graine", journal.seed, expected.seed);
  Oppose(detail, "classe", journal.class_id, expected.class_id);
  Oppose(detail, "arène", journal.arena_id, expected.arena_id);
  Oppose(detail, "premier skill", journal.first_skill_id, expected.first_skill_id);
  if (detail.empty()) return "départ chargé : bonus, charges, vies, Cursed Water ou verrous";
  return "départ du journal ≠ départ du tableau : " + detail;
}

// Les composantes dites face à celles du rejeu, valeur par valeur.
[[nodiscard]] std::string ComponentsDifference(const SurvivorsEndComponents& claimed,
                                               const SurvivorsEndComponents& replayed) {
  std::string detail;
  Oppose(detail, "pas survécus", claimed.survived_steps, replayed.survived_steps);
  Oppose(detail, "points de tués", claimed.kill_points, replayed.kill_points);
  Oppose(detail, "tués", claimed.kills, replayed.kills);
  Oppose(detail, "boss tués", claimed.boss_kills, replayed.boss_kills);
  Oppose(detail, "niveau", claimed.level, replayed.level);
  Oppose(detail, "issue", static_cast<std::uint64_t>(claimed.outcome),
         static_cast<std::uint64_t>(replayed.outcome));
  Oppose(detail, "octets du journal", claimed.journal_bytes, replayed.journal_bytes);
  return "composantes dites ≠ composantes rejouées : " + detail;
}

}  // namespace

SurvivorsProof ProveSurvivorsRun(const SurvivorsRules& rules, const SurvivorsRunClaim& claim,
                                 std::span<const std::uint8_t> journal_bytes) {
  if (claim.ruleset != rules.ruleset_version) return SurvivorsProof{};

  const core::Result<SurvivorsJournal> journal = DecodeSurvivorsJournal(journal_bytes);
  if (!journal) return Refuted(SurvivorsProofFlaw::kUnreadableJournal, journal.error().detail);
  if (journal->ruleset_version != claim.ruleset) {
    return Refuted(SurvivorsProofFlaw::kOtherRuleset,
                   "journal des règles " + std::to_string(journal->ruleset_version) +
                       ", partie dite des règles " + std::to_string(claim.ruleset));
  }

  const ClassRule* hero_class = FindClass(rules, claim.class_id);
  if (hero_class == nullptr || hero_class->free_play_only) {
    return Refuted(SurvivorsProofFlaw::kUnrankedBoard,
                   "classe " + std::to_string(claim.class_id) + " hors classement");
  }
  const ArenaRule* arena = FindArena(rules, claim.arena_id);
  if (arena == nullptr || !arena->ranked) {
    return Refuted(SurvivorsProofFlaw::kUnrankedBoard,
                   "arène " + std::to_string(claim.arena_id) + " hors classement");
  }

  const SurvivorsStart expected =
      claim.challenge ? WeekChallengeStart(rules, IsoWeekOfInstant(claim.issued_at_utc_s),
                                           claim.class_id, claim.arena_id)
                      : RankedStartOf(rules, claim.seed, claim.class_id, claim.arena_id);
  // Seul un défi peut dire une autre graine que celle de son départ : la
  // sienne est celle de la semaine de son jeton.
  if (expected.seed != claim.seed) {
    return Refuted(SurvivorsProofFlaw::kOtherStart, "graine dite " + std::to_string(claim.seed) +
                                                        ", celle de la semaine du jeton " +
                                                        std::to_string(expected.seed));
  }
  if (journal->start != expected) {
    return Refuted(SurvivorsProofFlaw::kOtherStart, StartDifference(journal->start, expected));
  }

  const core::Result<SurvivorsTally> tally = ReplaySurvivors(rules, *journal);
  if (!tally) return Refuted(SurvivorsProofFlaw::kUnplayable, tally.error().detail);

  const auto journal_size = static_cast<std::uint32_t>(
      std::min<std::size_t>(journal_bytes.size(), std::numeric_limits<std::uint32_t>::max()));
  const std::optional<SurvivorsEndComponents> replayed = EndComponentsOf(*tally, journal_size);
  if (!replayed) {
    return Refuted(SurvivorsProofFlaw::kUnfinished,
                   "issue " + std::to_string(static_cast<unsigned>(tally->outcome)) + " au pas " +
                       std::to_string(tally->survived_steps),
                   *tally);
  }
  if (*replayed != claim.components) {
    return Refuted(SurvivorsProofFlaw::kOtherTally,
                   ComponentsDifference(claim.components, *replayed), *tally);
  }
  if (NightStepsOf(*tally) != claim.night_steps ||
      (tally->night_from_step != 0) != (claim.night_steps != 0)) {
    return Refuted(SurvivorsProofFlaw::kOtherNight,
                   "Nuit dite de " + std::to_string(claim.night_steps) + " pas, rejouée de " +
                       std::to_string(NightStepsOf(*tally)) +
                       (tally->night_from_step != 0 ? "" : " (aucune ouverte)"),
                   *tally);
  }
  return SurvivorsProof{.verdict = SurvivorsProofVerdict::kProven,
                        .flaw = SurvivorsProofFlaw::kNone,
                        .detail = {},
                        .tally = *tally};
}

}  // namespace ro::sim
