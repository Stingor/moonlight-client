// LE DÉROULÉ TIRÉ ET LES PARIS (lot 22) : la graine tire les événements et
// les mini-boss de chaque acte et de chaque créneau ; la Dead Branch invoque
// un mini-boss hors horaire ; le Golden Thief Bug passe une partie sur quatre
// et s'en va au bout de trente secondes ; les bornes du classement les
// comptent tous.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/pcg32.h"
#include "ro/sim/survivors_bot.h"
#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_schedule.h"
#include "ro/sim/survivors_score.h"
#include "ro/sim/survivors_state.h"

namespace {

using ro::sim::BossRule;
using ro::sim::EventRule;
using ro::sim::PickupKind;
using ro::sim::SurvivorsField;
using ro::sim::SurvivorsRun;
using ro::sim::SurvivorsSchedule;

constexpr std::uint16_t kMageClassId = 1;
constexpr std::uint16_t kPlainsArenaId = 2;
constexpr std::uint16_t kGoldenThiefBugId = 1086;
constexpr std::uint16_t kOldBlueBoxId = 603;
constexpr std::uint16_t kOldPurpleBoxId = 617;
constexpr std::uint16_t kDeadBranchId = 604;
constexpr std::uint32_t kMsPerSecond = 1000;
constexpr std::uint32_t kMinuteMs = 60 * kMsPerSecond;
// Assez de graines pour voir chaque candidat, et la cote du Golden Thief Bug.
constexpr std::uint64_t kSeedsTried = 400;

[[nodiscard]] const ro::sim::SurvivorsRules& Rules() { return ro::sim::ShippedSurvivorsRules(); }

[[nodiscard]] SurvivorsSchedule ScheduleOf(const ro::sim::ArenaRule& arena, std::uint64_t seed) {
  ro::core::Pcg32 random(seed, ro::sim::kScheduleStream);
  return ro::sim::DrawSchedule(Rules(), arena, seed, random);
}

[[nodiscard]] SurvivorsRun PlainsRun(std::uint64_t seed) {
  auto run = SurvivorsRun::Start(
      Rules(),
      ro::sim::SurvivorsStart{.seed = seed, .class_id = kMageClassId, .arena_id = kPlainsArenaId});
  REQUIRE(run.has_value());
  return std::move(*run);
}

// Une graine dont la partie voit, ou non, le Golden Thief Bug.
[[nodiscard]] std::uint64_t SeedWithThiefBug(bool comes) {
  const ro::sim::ArenaRule* plains = ro::sim::FindArena(Rules(), kPlainsArenaId);
  REQUIRE(plains != nullptr);
  for (std::uint64_t seed = 1; seed < kSeedsTried; ++seed) {
    const SurvivorsSchedule schedule = ScheduleOf(*plains, seed);
    const bool seen = std::ranges::any_of(
        schedule.bosses, [](const BossRule& boss) { return boss.foe_id == kGoldenThiefBugId; });
    if (seen == comes) return seed;
  }
  FAIL_CHECK("aucune graine");
  return 0;
}

// Le boss du déroulé d'espèce `foe_id`, ou nullptr.
[[nodiscard]] const BossRule* ScheduledBoss(const SurvivorsField& field, std::uint16_t foe_id) {
  const auto found = std::ranges::find(field.content.bosses, foe_id, &BossRule::foe_id);
  return found == field.content.bosses.end() ? nullptr : &*found;
}

// La partie au pas de `at_ms`, sans monstre ni skill.
void JumpTo(SurvivorsField& field, std::uint32_t at_ms) {
  field.foes.clear();
  field.hazards.clear();
  field.hero.skills.clear();
  field.step = at_ms / ro::sim::kSurvivorsStepMs;
}

[[nodiscard]] std::size_t PickupsOf(const SurvivorsField& field, PickupKind kind,
                                    std::uint16_t item_id) {
  return static_cast<std::size_t>(
      std::ranges::count_if(field.pickups, [&](const ro::sim::SurvivorsPickup& pickup) {
        return pickup.kind == kind && pickup.item_id == item_id;
      }));
}

}  // namespace

TEST_CASE("Déroulé survivors : chaque acte tire ses événements dans leur fenêtre",
          "[sim][survivors]") {
  for (const ro::sim::ArenaRule& arena : Rules().arenas) {
    INFO("arène " << arena.arena_id);
    REQUIRE(ro::sim::DrawsSchedule(arena));
    std::size_t picks = 0;
    for (const ro::sim::EventActRule& act : arena.event_acts) picks += act.picks;
    std::set<std::vector<std::uint32_t>> schedules;
    for (std::uint64_t seed = 1; seed <= kSeedsTried / 10; ++seed) {
      const SurvivorsSchedule schedule = ScheduleOf(arena, seed);
      // La même graine, le même déroulé.
      const SurvivorsSchedule again = ScheduleOf(arena, seed);
      REQUIRE(schedule.events.size() == again.events.size());
      CHECK(std::ranges::equal(schedule.events, again.events, {}, &EventRule::at_ms,
                               &EventRule::at_ms));
      CHECK(std::ranges::is_sorted(schedule.events, {}, &EventRule::at_ms));
      CHECK(schedule.events.size() >= picks);
      // Chaque naissance à la seconde, dans la partie.
      std::vector<std::uint32_t> instants;
      for (const EventRule& event : schedule.events) {
        CHECK(event.at_ms % kMsPerSecond == 0U);
        CHECK(event.at_ms < Rules().run_ms);
        instants.push_back(event.at_ms);
      }
      schedules.insert(instants);
    }
    // Deux graines, deux horaires.
    CHECK(schedules.size() > 1U);
  }
}

TEST_CASE("Déroulé survivors : chaque créneau fait naître l'un de ses candidats",
          "[sim][survivors]") {
  for (const ro::sim::ArenaRule& arena : Rules().arenas) {
    INFO("arène " << arena.arena_id);
    std::vector<std::set<std::uint16_t>> drawn(arena.boss_slots.size());
    for (std::uint64_t seed = 1; seed <= kSeedsTried / 4; ++seed) {
      const SurvivorsSchedule schedule = ScheduleOf(arena, seed);
      REQUIRE_FALSE(schedule.bosses.empty());
      CHECK(schedule.bosses.back().final);
      CHECK(std::ranges::is_sorted(schedule.bosses, {}, &BossRule::at_ms));
      for (std::size_t slot = 0; slot < arena.boss_slots.size(); ++slot) {
        const auto& candidates = arena.boss_slots[slot].candidates;
        const auto at_slot = std::ranges::find_if(schedule.bosses, [&](const BossRule& boss) {
          return boss.at_ms == candidates.front().at_ms && boss.foe_id != kGoldenThiefBugId;
        });
        REQUIRE(at_slot != schedule.bosses.end());
        CHECK(std::ranges::find(candidates, at_slot->foe_id, &BossRule::foe_id) !=
              candidates.end());
        drawn[slot].insert(at_slot->foe_id);
      }
      // Les mini-boss d'une Dead Branch : chaque espèce une fois, sans escorte.
      std::set<std::uint16_t> branch_species;
      for (const BossRule& boss : schedule.branch_bosses) {
        CHECK(boss.escort_count == 0);
        CHECK_FALSE(boss.final);
        CHECK(branch_species.insert(boss.foe_id).second);
      }
    }
    // Chaque candidat de chaque créneau a paru.
    for (std::size_t slot = 0; slot < arena.boss_slots.size(); ++slot) {
      CHECK(drawn[slot].size() == arena.boss_slots[slot].candidates.size());
    }
  }
}

TEST_CASE("Déroulé survivors : le Golden Thief Bug passe une partie sur quatre",
          "[sim][survivors]") {
  const ro::sim::ArenaRule* plains = ro::sim::FindArena(Rules(), kPlainsArenaId);
  REQUIRE(plains != nullptr);
  const ro::sim::GoldenThiefBugRule& thief = Rules().golden_thief_bug;
  std::size_t seen = 0;
  for (std::uint64_t seed = 1; seed <= kSeedsTried; ++seed) {
    const SurvivorsSchedule schedule = ScheduleOf(*plains, seed);
    for (const BossRule& boss : schedule.bosses) {
      if (boss.foe_id != kGoldenThiefBugId) continue;
      ++seen;
      CHECK(boss.at_ms >= thief.from_ms);
      CHECK(boss.at_ms <= thief.to_ms);
      CHECK(boss.at_ms % kMsPerSecond == 0U);
      CHECK(boss.leaves_after_ms == thief.life_ms);
      CHECK(boss.chest_item_id == kOldPurpleBoxId);
      CHECK_FALSE(boss.final);
    }
  }
  // Une sur quatre, à l'aléa près : entre 15 et 35 %.
  constexpr std::size_t kLeastPct = 15;
  constexpr std::size_t kMostPct = 35;
  constexpr std::size_t kWholePct = 100;
  CHECK(seen * kWholePct >= kLeastPct * kSeedsTried);
  CHECK(seen * kWholePct <= kMostPct * kSeedsTried);
}

TEST_CASE("Paris survivors : le Golden Thief Bug s'en va au bout de sa vie, sans tué",
          "[sim][survivors]") {
  SurvivorsRun run = PlainsRun(SeedWithThiefBug(true));
  SurvivorsField& field = run.field_for_tests();
  const BossRule* thief = ScheduledBoss(field, kGoldenThiefBugId);
  REQUIRE(thief != nullptr);
  const std::size_t index = static_cast<std::size_t>(thief - field.content.bosses.data());
  JumpTo(field, thief->at_ms);
  field.next_boss = index;
  run.Step({});
  REQUIRE(std::ranges::find(field.foes, kGoldenThiefBugId, &ro::sim::SurvivorsFoe::foe_id) !=
          field.foes.end());
  REQUIRE(ro::sim::TrackedBossRule(field, field.boss_tracks.back().serial) != nullptr);
  const std::uint32_t kills_before = field.tally.kills;
  const std::uint32_t boss_kills_before = field.tally.boss_kills;
  // Juste avant la fin de sa vie, il est encore là ; à sa fin, il part.
  const auto thief_alive = [&field] {
    return std::ranges::find(field.foes, kGoldenThiefBugId, &ro::sim::SurvivorsFoe::foe_id) !=
           field.foes.end();
  };
  const std::uint32_t born_step = field.foes.back().born_step;
  const std::uint32_t leaves_step = born_step + ro::sim::StepsOf(thief->leaves_after_ms);
  while (field.step + 1 < leaves_step && field.phase == ro::sim::SurvivorsPhase::kRunning) {
    field.hero.hp = field.hero.max_hp;
    run.Step({});
  }
  CHECK(thief_alive());
  while (field.step <= leaves_step && field.phase == ro::sim::SurvivorsPhase::kRunning) {
    field.hero.hp = field.hero.max_hp;
    (void)run.TakeNews();
    run.Step({});
  }
  CHECK_FALSE(thief_alive());
  CHECK(field.tally.boss_kills == boss_kills_before);
  CHECK(field.tally.kills >= kills_before);
  CHECK(PickupsOf(field, PickupKind::kChest, kOldPurpleBoxId) == 0U);
}

TEST_CASE("Paris survivors : tué, le Golden Thief Bug lâche son Old Purple Box",
          "[sim][survivors]") {
  SurvivorsRun run = PlainsRun(SeedWithThiefBug(true));
  SurvivorsField& field = run.field_for_tests();
  const BossRule* thief = ScheduledBoss(field, kGoldenThiefBugId);
  REQUIRE(thief != nullptr);
  JumpTo(field, thief->at_ms);
  field.next_boss = static_cast<std::size_t>(thief - field.content.bosses.data());
  run.Step({});
  const auto foe = std::ranges::find(field.foes, kGoldenThiefBugId, &ro::sim::SurvivorsFoe::foe_id);
  REQUIRE(foe != field.foes.end());
  const std::uint32_t boss_kills_before = field.tally.boss_kills;
  foe->hp = 0;
  run.Step({});
  CHECK(field.tally.boss_kills == boss_kills_before + 1);
  CHECK(PickupsOf(field, PickupKind::kChest, kOldPurpleBoxId) == 1U);
  CHECK(PickupsOf(field, PickupKind::kChest, kOldBlueBoxId) == 0U);
  // Ouvert, il donne ses trois gains garantis.
  const auto chest =
      std::ranges::find(field.pickups, kOldPurpleBoxId, &ro::sim::SurvivorsPickup::item_id);
  REQUIRE(chest != field.pickups.end());
  field.foes.clear();
  field.hero.position = chest->position;
  (void)run.TakeNews();
  run.Step({});
  const ro::sim::SurvivorsNews news = run.TakeNews();
  REQUIRE(news.chests.size() == 1U);
  CHECK(news.chests.front().gain_count == Rules().golden_chest.single);
}

TEST_CASE("Paris survivors : la Dead Branch ramassée invoque un mini-boss du biome",
          "[sim][survivors]") {
  SurvivorsRun run = PlainsRun(SeedWithThiefBug(false));
  SurvivorsField& field = run.field_for_tests();
  // À 10:00, aux PV au moins du mini-boss de 9:00.
  constexpr std::uint32_t kAtMs = 10 * kMinuteMs;
  JumpTo(field, kAtMs);
  field.next_boss = 0;
  while (field.next_boss < field.content.bosses.size() &&
         field.content.bosses[field.next_boss].at_ms <= kAtMs) {
    ++field.next_boss;
  }
  field.pickups.push_back(ro::sim::SurvivorsPickup{.serial = field.next_serial++,
                                                   .kind = PickupKind::kDeadBranch,
                                                   .item_id = kDeadBranchId,
                                                   .position = field.hero.position});
  const std::size_t tracks_before = field.boss_tracks.size();
  run.Step({});
  REQUIRE(field.boss_tracks.size() == tracks_before + 1);
  const ro::sim::SurvivorsBossTrack& track = field.boss_tracks.back();
  CHECK(track.rule_index >= field.content.bosses.size());
  const BossRule* rule = ro::sim::BossRuleOfTrack(field, track);
  REQUIRE(rule != nullptr);
  CHECK(rule->escort_count == 0);
  const auto foe = std::ranges::find(field.foes, track.serial, &ro::sim::SurvivorsFoe::serial);
  REQUIRE(foe != field.foes.end());
  const ro::sim::FoeRule* due = nullptr;
  for (const BossRule& boss : field.content.bosses) {
    if (boss.at_ms > kAtMs || boss.final) continue;
    const ro::sim::FoeRule* listed = ro::sim::FindFoe(Rules(), boss.foe_id);
    if (listed != nullptr && listed->rank == ro::sim::FoeRank::kMiniBoss) due = listed;
  }
  REQUIRE(due != nullptr);
  CHECK(foe->max_hp >= due->hp);
  // Tué, il compte comme un boss, et lâche une Old Blue Box.
  const std::uint32_t boss_kills_before = field.tally.boss_kills;
  foe->hp = 0;
  run.Step({});
  CHECK(field.tally.boss_kills == boss_kills_before + 1);
  CHECK(PickupsOf(field, PickupKind::kChest, kOldBlueBoxId) >= 1U);
}

TEST_CASE("Paris survivors : une partie voit trois Dead Branch au plus, dans leur fenêtre",
          "[sim][survivors]") {
  SurvivorsRun run = PlainsRun(SeedWithThiefBug(false));
  SurvivorsField& field = run.field_for_tests();
  const ro::sim::DeadBranchRule& branch = Rules().dead_branch;
  // Avant 3:00, aucune élite ne la lâche.
  JumpTo(field, branch.from_ms - kMinuteMs);
  // Loin du héros : une Dead Branch tombée ne se ramasse pas d'elle-même.
  constexpr std::int32_t kFarCells = 12;
  const ro::sim::FieldPoint far_away =
      field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(kFarCells), 0};
  const auto kill_elites = [&run, &field, far_away](std::size_t count) {
    const ro::sim::FoeRule* lunatic = ro::sim::FindFoe(Rules(), 1063);
    REQUIRE(lunatic != nullptr);
    for (std::size_t index = 0; index < count; ++index) {
      field.foes.push_back(ro::sim::SurvivorsFoe{.serial = field.next_serial++,
                                                 .foe_id = lunatic->foe_id,
                                                 .position = far_away,
                                                 .hp = 0,
                                                 .max_hp = 1,
                                                 .elite = true});
    }
    run.Step({});
  };
  constexpr std::size_t kManyElites = 60;
  kill_elites(kManyElites);
  CHECK(field.branches_seen == 0);
  CHECK(PickupsOf(field, PickupKind::kDeadBranch, kDeadBranchId) == 0U);
  // Dans la fenêtre, une sur trois, jusqu'au compte.
  JumpTo(field, branch.from_ms);
  kill_elites(kManyElites);
  CHECK(field.branches_seen == branch.most_per_run);
  CHECK(PickupsOf(field, PickupKind::kDeadBranch, kDeadBranchId) == branch.most_per_run);
  kill_elites(kManyElites);
  CHECK(field.branches_seen == branch.most_per_run);
}

TEST_CASE("Paris survivors : les bornes du classement comptent les boss hors horaire",
          "[sim][survivors]") {
  for (const ro::sim::ArenaRule& arena : Rules().arenas) {
    INFO("arène " << arena.arena_id);
    const ro::sim::SurvivorsArenaBounds bounds = ro::sim::RankingBoundsOf(Rules(), arena);
    // Les créneaux, le final, trois Dead Branch et le Golden Thief Bug.
    const std::size_t expected = arena.boss_slots.size() + 1 + Rules().dead_branch.most_per_run + 1;
    CHECK(bounds.bosses.size() == expected);
    // Toute partie tirée tient dans ces bornes : chacun de ses boss, au plus
    // tôt et au plus riche, a sa place parmi elles.
    for (std::uint64_t seed = 1; seed <= kSeedsTried / 10; ++seed) {
      const SurvivorsSchedule schedule = ScheduleOf(arena, seed);
      std::vector<ro::sim::SurvivorsBossBound> held = bounds.bosses;
      for (const BossRule& boss : schedule.bosses) {
        const ro::sim::FoeRule* foe = ro::sim::FindFoe(Rules(), boss.foe_id);
        REQUIRE(foe != nullptr);
        const auto room = std::ranges::find_if(held, [&](const ro::sim::SurvivorsBossBound& bound) {
          return bound.at_ms <= boss.at_ms && bound.kill_points >= ro::sim::KillPoints(*foe, false);
        });
        REQUIRE(room != held.end());
        held.erase(room);
      }
    }
  }
}

TEST_CASE("Paris survivors : le robot ne prend la Dead Branch qu'au-dessus de son seuil",
          "[sim][survivors]") {
  SurvivorsRun run = PlainsRun(SeedWithThiefBug(false));
  SurvivorsField& field = run.field_for_tests();
  JumpTo(field, Rules().dead_branch.from_ms);
  const ro::sim::SurvivorsBotProfile& profile = ro::sim::MageBotProfile();
  REQUIRE(profile.branch_above_pct > 0);
  field.plants.clear();
  field.gems.clear();
  field.pickups.clear();
  // Une Dead Branch à quatre cases à l'est du héros, seule chose à voir.
  const ro::sim::FieldPoint east = field.hero.position + ro::sim::FieldPoint{ro::sim::Cells(4), 0};
  field.pickups.push_back(ro::sim::SurvivorsPickup{.serial = field.next_serial++,
                                                   .kind = PickupKind::kDeadBranch,
                                                   .item_id = kDeadBranchId,
                                                   .position = east});
  constexpr std::uint8_t kEastHeading = 48;
  field.hero.hp = field.hero.max_hp;
  ro::sim::SurvivorsBot hale(profile);
  CHECK(hale.Steer(field).heading == kEastHeading);
  // Blessé sous le seuil, il la laisse.
  field.hero.hp = field.hero.max_hp * (profile.branch_above_pct - 1) / 100;
  ro::sim::SurvivorsBot hurt(profile);
  CHECK(hurt.Steer(field).heading != kEastHeading);
}

TEST_CASE("Catalogue survivors : les actes de la prairie et les paris", "[sim][survivors]") {
  using ro::sim::Cells;
  using ro::sim::EventKind;
  const ro::sim::SurvivorsRules& shipped = Rules();
  // LA PRAIRIE TIRE SES ÉVÉNEMENTS : aucun à heure fixe ; cinq de six
  // l'après-midi, deux de quatre au crépuscule, un de trois la nuit. Chaque
  // événement de réserve, par sa fenêtre et sa première naissance.
  CHECK(shipped.events.empty());
  const ro::sim::ArenaRule& plains = shipped.arenas[0];
  REQUIRE(plains.event_acts.size() == 3U);
  struct PinnedDraw {
    std::uint32_t from_ms;
    std::uint32_t to_ms;
    EventKind kind;
    std::uint16_t foe_id;
    std::uint8_t count;
    std::int32_t radius_units;
    std::size_t parts;
  };
  constexpr std::array<std::uint8_t, 3> kPicks{5, 2, 1};
  constexpr std::array<PinnedDraw, 13> kPinnedDraws{{
      {60000, 120000, EventKind::kSwarm, 1011, 24, 0, 1},
      {90000, 180000, EventKind::kRing, 1008, 28, Cells(6), 1},
      {120000, 240000, EventKind::kPincer, 1002, 24, 0, 1},
      {210000, 300000, EventKind::kSwarm, 1004, 30, 0, 1},
      {240000, 360000, EventKind::kSwarm, 1051, 14, 0, 1},
      {330000, 400000, EventKind::kRing, 1014, 12, Cells(9), 2},
      {460000, 540000, EventKind::kSwarm, 1005, 40, 0, 1},
      {570000, 640000, EventKind::kRaid, 1122, 18, 0, 1},
      {480000, 600000, EventKind::kRaid, 1013, 18, 0, 1},
      {460000, 630000, EventKind::kPincer, 1076, 28, 0, 1},
      {750000, 830000, EventKind::kRing, 1036, 30, Cells(8), 1},
      {700000, 810000, EventKind::kRing, 1041, 16, Cells(10), 2},
      {720000, 840000, EventKind::kPincer, 1179, 24, 0, 1},
  }};
  std::size_t pinned_index = 0;
  for (std::size_t act = 0; act < plains.event_acts.size(); ++act) {
    CHECK(plains.event_acts[act].picks == kPicks[act]);
    for (const ro::sim::EventDraw& draw : plains.event_acts[act].pool) {
      REQUIRE(pinned_index < kPinnedDraws.size());
      const PinnedDraw& pinned = kPinnedDraws[pinned_index++];
      INFO("événement de " << pinned.from_ms << " ms");
      CHECK(draw.from_ms == pinned.from_ms);
      CHECK(draw.to_ms == pinned.to_ms);
      REQUIRE(draw.parts.size() == pinned.parts);
      CHECK(draw.parts[0].at_ms == 0U);
      CHECK(draw.parts[0].kind == pinned.kind);
      CHECK(draw.parts[0].foe_id == pinned.foe_id);
      CHECK(draw.parts[0].count == pinned.count);
      CHECK(draw.parts[0].radius_units == pinned.radius_units);
    }
  }
  CHECK(pinned_index == kPinnedDraws.size());

  // LES PARIS : la Dead Branch de 3:00 à 14:00, trois au plus, une élite sur
  // trois ; le Golden Thief Bug une partie sur quatre, de 6:00 à 12:00, trente
  // secondes, et son Old Purple Box à trois gains.
  CHECK(shipped.dead_branch.item_id == 604);
  CHECK(shipped.dead_branch.from_ms == 180000U);
  CHECK(shipped.dead_branch.to_ms == 840000U);
  CHECK(shipped.dead_branch.most_per_run == 3);
  CHECK(shipped.dead_branch.elite_odds == 3U);
  CHECK(shipped.golden_thief_bug.foe_id == 1086);
  CHECK(shipped.golden_thief_bug.odds == 4U);
  CHECK(shipped.golden_thief_bug.from_ms == 360000U);
  CHECK(shipped.golden_thief_bug.to_ms == 720000U);
  CHECK(shipped.golden_thief_bug.life_ms == 30000U);
  CHECK(shipped.golden_thief_bug.chest_item_id == 617);
  CHECK(shipped.golden_chest.item_id == 617);
  CHECK(shipped.golden_chest.single == 3);
  CHECK(shipped.golden_chest.quintuple == 3);
}
