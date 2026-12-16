#include "ro/sim/survivors_schedule.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

#include "ro/core/pcg32.h"
#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_rules.h"

namespace ro::sim {

namespace {

constexpr std::uint32_t kMsPerSecond = 1000;

// Une seconde de [from_ms, to_ms] : un Below du nombre de secondes entières.
[[nodiscard]] std::uint32_t SecondWithin(core::Pcg32& random, std::uint32_t from_ms,
                                         std::uint32_t to_ms) {
  const std::uint32_t seconds = to_ms > from_ms ? (to_ms - from_ms) / kMsPerSecond : 0;
  return from_ms + random.Below(seconds + 1) * kMsPerSecond;
}

// Les naissances d'un événement de réserve, à partir de `at_ms`.
void PlaceParts(const EventDraw& draw, std::uint32_t at_ms, std::vector<EventRule>& events) {
  for (EventRule part : draw.parts) {
    part.at_ms += at_ms;
    events.push_back(part);
  }
}

// Le Golden Thief Bug des règles, paru à `at_ms`.
[[nodiscard]] BossRule ThiefBugAt(const GoldenThiefBugRule& thief, std::uint32_t at_ms) {
  return BossRule{.at_ms = at_ms,
                  .foe_id = thief.foe_id,
                  .final = false,
                  .walk_ms_per_cell = thief.walk_ms_per_cell,
                  .escort_foe_id = 0,
                  .escort_count = 0,
                  .moves = thief.moves,
                  .leaves_after_ms = thief.life_ms,
                  .chest_item_id = thief.chest_item_id};
}

[[nodiscard]] bool HasThiefBug(const SurvivorsRules& rules) noexcept {
  return rules.golden_thief_bug.foe_id != 0 && rules.golden_thief_bug.odds != 0;
}

// Les mini-boss qu'une Dead Branch peut invoquer : les candidats des créneaux,
// ou les boss non finals du contenu, chaque espèce une fois ; sans escorte
// quand `escorted` est faux.
[[nodiscard]] std::vector<BossRule> CandidatesOf(const ArenaRule& arena,
                                                 std::span<const BossRule> content_bosses,
                                                 bool escorted) {
  std::vector<BossRule> listed;
  const auto list = [&listed, escorted](BossRule boss) {
    if (boss.final || std::ranges::find(listed, boss.foe_id, &BossRule::foe_id) != listed.end()) {
      return;
    }
    if (!escorted) {
      boss.escort_foe_id = 0;
      boss.escort_count = 0;
    }
    listed.push_back(boss);
  };
  if (arena.boss_slots.empty()) {
    for (const BossRule& boss : content_bosses) list(boss);
  }
  for (const BossSlotRule& slot : arena.boss_slots) {
    for (const BossRule& boss : slot.candidates) list(boss);
  }
  return listed;
}

}  // namespace

bool DrawsSchedule(const ArenaRule& arena) noexcept {
  return !arena.event_acts.empty() || !arena.boss_slots.empty();
}

SurvivorsSchedule DrawSchedule(const SurvivorsRules& rules, const ArenaRule& arena,
                               std::uint64_t run_seed, core::Pcg32& schedule_random) {
  const ArenaContent content = ContentOf(rules, arena, run_seed);
  SurvivorsSchedule schedule;
  schedule.events.assign(content.events.begin(), content.events.end());
  std::vector<std::size_t> order;
  for (const EventActRule& act : arena.event_acts) {
    const std::size_t pool = act.pool.size();
    const std::size_t picks = std::min<std::size_t>(act.picks, pool);
    order.resize(pool);
    std::iota(order.begin(), order.end(), std::size_t{0});
    for (std::size_t index = 0; index < picks; ++index) {
      const std::size_t chosen =
          index + schedule_random.Below(static_cast<std::uint32_t>(pool - index));
      std::swap(order[index], order[chosen]);
    }
    std::stable_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(picks));
    for (std::size_t index = 0; index < picks; ++index) {
      const EventDraw& draw = act.pool[order[index]];
      PlaceParts(draw, SecondWithin(schedule_random, draw.from_ms, draw.to_ms), schedule.events);
    }
  }
  schedule.bosses.assign(content.bosses.begin(), content.bosses.end());
  for (const BossSlotRule& slot : arena.boss_slots) {
    if (slot.candidates.empty()) continue;
    const auto count = static_cast<std::uint32_t>(slot.candidates.size());
    schedule.bosses.push_back(slot.candidates[schedule_random.Below(count)]);
  }
  if (HasThiefBug(rules)) {
    const GoldenThiefBugRule& thief = rules.golden_thief_bug;
    const bool comes = schedule_random.Below(thief.odds) == 0;
    const std::uint32_t at_ms = SecondWithin(schedule_random, thief.from_ms, thief.to_ms);
    if (comes) schedule.bosses.push_back(ThiefBugAt(thief, at_ms));
  }
  std::ranges::stable_sort(schedule.events, {}, &EventRule::at_ms);
  std::ranges::stable_sort(schedule.bosses, {}, &BossRule::at_ms);
  schedule.branch_bosses = CandidatesOf(arena, content.bosses, false);
  for (BossRule boss : schedule.bosses) {
    if (!boss.final) continue;
    boss.final = false;
    boss.chest_item_id = rules.chests.item_id;
    schedule.night_bosses.push_back(boss);
  }
  return schedule;
}

SurvivorsContents AllContents(const SurvivorsRules& rules) {
  SurvivorsContents all;
  all.contents_.push_back(
      ArenaContent{.waves = rules.waves, .bosses = rules.bosses, .events = rules.events});
  for (const ArenaRule& arena : rules.arenas) {
    if (arena.waves.empty()) continue;
    all.contents_.push_back(ContentOf(rules, arena));
    for (std::size_t draw = 0; draw < arena.boss_draws.size(); ++draw) {
      all.contents_.push_back(ContentOf(rules, arena, draw));
    }
  }
  // Le contenu possible de chaque arène à déroulé tiré.
  for (const ArenaRule& arena : rules.arenas) {
    if (!DrawsSchedule(arena)) continue;
    std::vector<EventRule> events;
    for (const EventActRule& act : arena.event_acts) {
      for (const EventDraw& draw : act.pool) PlaceParts(draw, draw.from_ms, events);
    }
    std::ranges::stable_sort(events, {}, &EventRule::at_ms);
    const ArenaContent content = ContentOf(rules, arena);
    std::vector<BossRule> bosses = CandidatesOf(arena, {}, true);
    if (HasThiefBug(rules)) {
      bosses.push_back(ThiefBugAt(rules.golden_thief_bug, rules.golden_thief_bug.from_ms));
    }
    std::ranges::stable_sort(bosses, {}, &BossRule::at_ms);
    all.held_events_.push_back(std::move(events));
    all.held_bosses_.push_back(std::move(bosses));
    all.contents_.push_back(ArenaContent{.waves = content.waves,
                                         .bosses = all.held_bosses_.back(),
                                         .events = all.held_events_.back()});
  }
  return all;
}

}  // namespace ro::sim
