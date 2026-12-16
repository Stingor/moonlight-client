#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

#include "ro/core/pcg32.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "survivors_space.h"
#include "survivors_systems.h"

// LA NUIT SANS FIN : une partie gagnée qui reprend. Elle n'existe qu'une fois
// ouverte par SurvivorsRun::BeginNight : avant, rien ici ne tire ni ne change
// quoi que ce soit.

namespace ro::sim::survivors {

namespace {

// `linear` × minutes + `square` × minutes², en pour cent de plus. Les minutes
// sont bornées par la durée de la Nuit, et les réglages par CheckNight.
[[nodiscard]] std::int64_t RisePct(std::int32_t linear, std::int32_t square,
                                   std::int64_t minutes) noexcept {
  return std::int64_t{linear} * minutes + std::int64_t{square} * minutes * minutes;
}

// Le boss `rule_index` du suivi, né sur le cadre d'apparition. Faux sans place :
// il réessaie au pas suivant. Comme un boss du déroulé, il naît même au plafond.
[[nodiscard]] bool Arrive(SurvivorsField& field, const BossRule& boss, std::size_t rule_index,
                          std::int32_t hp_floor, std::int32_t hp_pct) {
  const FoeRule* rule = FindFoe(*field.rules, boss.foe_id);
  if (rule == nullptr) return true;
  const std::optional<FieldPoint> at = DrawSpawnPoint(field);
  if (!at) return false;
  FoeRule returned = *rule;
  returned.hp = static_cast<std::int32_t>(std::int64_t{rule->hp} * hp_pct / kPercent);
  const std::uint32_t serial =
      HatchFoe(field, returned, *at, HatchOptions{.boss = &boss, .hp_floor = hp_floor});
  field.news.boss_arrivals.push_back(serial);
  TrackBoss(field, serial, rule_index);
  return true;
}

}  // namespace

std::int64_t NightFoeHpPct(const SurvivorsField& field) noexcept {
  const NightRule& night = field.rules->night;
  return kPercent +
         RisePct(night.hp_pct_per_minute, night.hp_pct_per_minute_squared, NightMinutes(field));
}

std::int32_t NightDamage(const SurvivorsField& field, std::int32_t damage) noexcept {
  if (!field.night.open) return damage;
  const NightRule& night = field.rules->night;
  const std::int64_t pct =
      kPercent +
      RisePct(night.hurt_pct_per_minute, night.hurt_pct_per_minute_squared, NightMinutes(field));
  return static_cast<std::int32_t>(std::clamp<std::int64_t>(
      std::int64_t{damage} * pct / kPercent, 0, std::numeric_limits<std::int32_t>::max()));
}

std::size_t NightFloor(const SurvivorsField& field, std::size_t wave_floor) noexcept {
  return wave_floor + static_cast<std::size_t>(field.rules->night.floor_per_minute) *
                          static_cast<std::size_t>(NightMinutes(field));
}

void SpawnNightBosses(SurvivorsField& field) {
  SurvivorsNight& night = field.night;
  if (!night.open) return;
  const NightRule& rule = field.rules->night;
  const std::span<const BossRule> branch_bosses = field.content.branch_bosses;
  const std::span<const BossRule> night_bosses = field.content.night_bosses;
  const std::size_t first_branch = field.content.bosses.size();
  if (rule.mini_boss_every_ms != 0 && !branch_bosses.empty() &&
      night.next_mini_boss_step <= field.step) {
    // Le tirage tient jusqu'à la naissance : une place introuvable ne le refait pas.
    if (!night.due_mini_boss) {
      night.due_mini_boss = static_cast<std::uint16_t>(
          night.random.Below(static_cast<std::uint32_t>(branch_bosses.size())));
    }
    const std::size_t pick = *night.due_mini_boss;
    if (Arrive(field, branch_bosses[pick], first_branch + pick, LatestMiniBossHp(field),
               kPercent)) {
      night.due_mini_boss.reset();
      night.next_mini_boss_step += StepsOf(rule.mini_boss_every_ms);
    }
  }
  if (rule.boss_every_ms != 0 && !night_bosses.empty() && night.next_boss_step <= field.step) {
    // Une arène n'a qu'un boss final par partie : le premier est celui qui revient.
    if (Arrive(field, night_bosses.front(), first_branch + branch_bosses.size(), 0,
               rule.boss_hp_pct)) {
      night.next_boss_step += StepsOf(rule.boss_every_ms);
    }
  }
}

bool OpenNight(SurvivorsField& field) {
  if (field.rules == nullptr || field.rules->night.most_ms == 0 || field.night.open ||
      field.phase != SurvivorsPhase::kOver || field.tally.outcome != SurvivorsOutcome::kVictory) {
    return false;
  }
  const NightRule& rule = field.rules->night;
  field.night.victory = field.tally;
  field.night.victory_recap = field.recap;
  field.night.victory_zeny = field.hero.zeny;
  field.night.open = true;
  field.night.random = core::Pcg32(field.start.seed, kNightStream);
  field.night.next_mini_boss_step = field.step + StepsOf(rule.mini_boss_every_ms);
  field.night.next_boss_step = field.step + StepsOf(rule.boss_every_ms);
  field.tally.night_from_step = field.step;
  field.next_elite_ms = std::uint64_t{field.step} * kSurvivorsStepMs + rule.elite_every_ms;
  field.phase = SurvivorsPhase::kRunning;
  // LA VAGUE LA PLUS DENSE de l'arène, la dernière à égalité : la toute
  // dernière est souvent l'accalmie qui laisse la place au boss final.
  const std::span<const WaveRule> waves = field.content.waves;
  for (std::size_t index = 0; index < waves.size(); ++index) {
    if (index == 0 || waves[index].floor >= waves[field.wave_index].floor) {
      field.wave_index = index;
    }
  }
  // Un héros à terre se relève avec la Nuit. Les autres reprennent des forces,
  // autant qu'à une relève, et ne prennent aucun coup le temps de repartir : le
  // combat final ne décide pas de la Nuit.
  ForEachHero(field, [&field, &rule] {
    if (field.hero.down) {
      RaiseHero(field);
    } else {
      const std::int64_t rested_hp =
          std::int64_t{field.hero.max_hp} * field.rules->revive.hp_pct / kPercent;
      field.hero.hp =
          std::max(field.hero.hp,
                   static_cast<std::int32_t>(std::min<std::int64_t>(rested_hp, field.hero.max_hp)));
      field.hero.invulnerable_until_step =
          std::max(field.hero.invulnerable_until_step, field.step + StepsOf(rule.shelter_ms));
    }
  });
  return true;
}

void OpenNightVote(SurvivorsField& field) {
  field.phase = SurvivorsPhase::kNightVote;
  // Un numéro à lui : un bulletin parti pour un choix de niveau ne vote pas ici.
  field.vote_serial = static_cast<std::uint8_t>(field.vote_serial + 1U);
  field.ballots = {};
  field.vote_ticks_left = kNightVoteTicks;
}

void AdvanceNightVote(SurvivorsField& field, std::span<const SurvivorsTeamInput> inputs) {
  const std::size_t heroes = HeroCount(field);
  std::size_t voters = 0;
  std::size_t going = 0;
  std::size_t ending = 0;
  for (std::size_t voter = 0; voter < heroes; ++voter) {
    if (field.voter_gone[voter]) continue;
    ++voters;
    if (voter < inputs.size() && inputs[voter].ballot.has_value() &&
        BallotAccepted(field, *inputs[voter].ballot)) {
      field.ballots[voter] = inputs[voter].ballot;
    }
    if (!field.ballots[voter].has_value()) continue;
    ++(*field.ballots[voter] == kNightGoBallot ? going : ending);
  }
  --field.vote_ticks_left;
  // Dépouillé dès que les bulletins manquants n'y changeraient plus rien.
  const bool settled = going * 2 >= voters || ending * 2 > voters || going + ending == voters;
  if (!settled && field.vote_ticks_left > 0) return;
  field.ballots = {};
  field.vote_ticks_left = 0;
  field.phase = SurvivorsPhase::kOver;
  if (going > 0 && going >= ending) (void)OpenNight(field);
}

}  // namespace ro::sim::survivors
