#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "support/survivors_fixture.h"

namespace ro::test_support {

// LA PARTIE EN OR : les règles livrées SAUF leurs plantes (celles des rulesets
// antérieurs, ci-dessous), une arène à piliers, un départ fixé et le joueur
// scripté, joués cinq minutes. C'est un or sur règles d'essai : la règle des
// plantes livrée s'éprouve sur piliers dans survivors_plants_test.cpp. Elle ne dépend ni de Catch2
// ni d'aucune I/O, pour qu'un exécutable bâti par un autre compilateur la rejoue à l'identique et
// compare son bilan au bilan épinglé ici.
//
// La graine est choisie pour la COUVERTURE : la partie tient ses cinq
// minutes, voit naître les trois premiers événements que la graine a tirés,
// tue une élite et ouvre un coffre, voit naître le mini-boss de 3:00, monte un
// skill au niveau 2 et en tient un à éclats, à tir droit, à mur, à nova ou à
// anneau. Un événement compte quand il a fait naître au moins un monstre. Une
// partie tombée après le troisième événement compterait aussi.

inline constexpr std::int32_t kGoldenArenaCells = 160;
inline constexpr std::uint16_t kGoldenArenaId = 1;
inline constexpr std::uint64_t kGoldenSeed = 20261721;
inline constexpr std::uint16_t kGoldenClassId = 1;        // mage
inline constexpr std::uint16_t kGoldenFirstSkillId = 19;  // Fire Bolt
// 15 000 pas de 20 ms : les cinq premières minutes de la partie.
inline constexpr std::uint32_t kGoldenSteps = 15000;

inline constexpr std::array<sim::ArenaRule, 1> kGoldenArenas{{
    {.arena_id = kGoldenArenaId,
     .key = "pillar_arena",
     .map_name = "",
     .start = std::nullopt,
     .ranked = true},
}};

// LES PLANTES DES RULESETS ANTÉRIEURS : posées au départ, une au plus par
// bloc de 12 cases, une chance par 150 cases praticables du bloc ; aucune ne
// naît au fil des tués ni ne se perd. Leurs espèces et leurs objets gardent
// leurs poids et leurs gains d'alors.
inline constexpr std::int32_t kLegacyPlantBlockCells = 12;
inline constexpr std::uint32_t kLegacyPlantCellsPerPlant = 150;
inline constexpr std::uint16_t kLegacyChestItemId = 603;
inline constexpr std::array<sim::PickupRule, 7> kLegacyPickups{{
    {.kind = sim::PickupKind::kChest, .item_id = kLegacyChestItemId},
    {.kind = sim::PickupKind::kMeat, .item_id = 517, .amount = 30},
    {.kind = sim::PickupKind::kGold, .item_id = 969, .amount = 10},
    {.kind = sim::PickupKind::kManual, .item_id = 12208, .amount = 100, .duration_ms = 30000},
    {.kind = sim::PickupKind::kHaste, .item_id = 12016, .amount = 50, .duration_ms = 10000},
    {.kind = sim::PickupKind::kHolyWater, .item_id = 523, .reach_units = sim::Cells(12)},
    {.kind = sim::PickupKind::kMagnetAll, .item_id = 12210},
}};
inline constexpr std::array<sim::PlantRule, 6> kLegacyPlants{{
    {.foe_id = 1078, .pickup = sim::PickupKind::kMeat, .weight = 30},
    {.foe_id = 1081, .pickup = sim::PickupKind::kGold, .weight = 25},
    {.foe_id = 1080, .pickup = sim::PickupKind::kHaste, .weight = 15},
    {.foe_id = 1079, .pickup = sim::PickupKind::kManual, .weight = 15},
    {.foe_id = 1083, .pickup = sim::PickupKind::kMagnetAll, .weight = 10},
    {.foe_id = 1082, .pickup = sim::PickupKind::kHolyWater, .weight = 5},
}};
inline void UseLegacyPlants(sim::SurvivorsTuning& tuning) {
  tuning.plant_block_cells = kLegacyPlantBlockCells;
  tuning.plant_cells_per_plant = kLegacyPlantCellsPerPlant;
  tuning.plant_kills_per_minute = 0;
  tuning.plant_start_count = 0;
  tuning.plant_start_cells = 0;
  tuning.most_live_plants = 0;
  tuning.plant_forget_units = 0;
}

// L'arène d'essai tire le déroulé de la prairie, dont elle joue le contenu :
// ses actes et ses créneaux.
inline constexpr std::uint16_t kPlainsArenaId = 2;
[[nodiscard]] inline std::span<const sim::ArenaRule> GoldenArenas() {
  static const std::array<sim::ArenaRule, 1> kArenas = [] {
    std::array<sim::ArenaRule, 1> arenas = kGoldenArenas;
    if (const sim::ArenaRule* plains = sim::FindArena(sim::ShippedSurvivorsRules(), kPlainsArenaId);
        plains != nullptr) {
      arenas[0].event_acts = plains->event_acts;
      arenas[0].boss_slots = plains->boss_slots;
    }
    return arenas;
  }();
  return kArenas;
}

// Les règles livrées, sur l'arène d'essai : la liste des arènes change, et
// les plantes et leurs objets restent ceux des rulesets antérieurs, pour que
// les ors sur piliers gardent leur bilan au bit près.
[[nodiscard]] inline const sim::SurvivorsRules& GoldenRules() {
  static const sim::SurvivorsRules kRules = [] {
    sim::SurvivorsRules rules = sim::ShippedSurvivorsRules();
    rules.arenas = GoldenArenas();
    UseLegacyPlants(rules.tuning);
    rules.plants = kLegacyPlants;
    rules.pickups = kLegacyPickups;
    return rules;
  }();
  return kRules;
}

[[nodiscard]] inline sim::SurvivorsStart GoldenStart(std::uint64_t seed) {
  return sim::SurvivorsStart{.seed = seed,
                             .class_id = kGoldenClassId,
                             .arena_id = kGoldenArenaId,
                             .first_skill_id = kGoldenFirstSkillId,
                             .loadout = {}};
}

// `steps` pas joués par PlayScripted depuis le départ de graine `seed` ; rien
// si Start refuse.
[[nodiscard]] inline std::optional<sim::SurvivorsPlay> PlayGolden(std::uint64_t seed,
                                                                  std::uint32_t steps) {
  auto run =
      sim::SurvivorsRun::Start(GoldenRules(), PillarArena(kGoldenArenaCells), GoldenStart(seed));
  if (!run) return std::nullopt;
  std::optional<sim::SurvivorsPlay> play(std::in_place, std::move(*run));
  PlayScripted(*play, steps);
  return play;
}

// Ce qu'on épingle d'un monstre.
struct GoldenFoe {
  std::uint32_t serial = 0;
  std::uint16_t foe_id = 0;
  sim::FieldPoint position;
  std::int32_t hp = 0;
  [[nodiscard]] bool operator==(const GoldenFoe&) const = default;
};
inline constexpr std::size_t kGoldenFoeCount = 5;

// Les cinq premiers monstres de `field`, dans l'ordre de naissance ; des
// entrées vides s'il y en a moins.
[[nodiscard]] inline std::array<GoldenFoe, kGoldenFoeCount> FirstFoes(
    const sim::SurvivorsField& field) {
  std::array<GoldenFoe, kGoldenFoeCount> first{};
  for (std::size_t index = 0; index < first.size() && index < field.foes.size(); ++index) {
    const sim::SurvivorsFoe& foe = field.foes[index];
    first[index] = GoldenFoe{
        .serial = foe.serial, .foe_id = foe.foe_id, .position = foe.position, .hp = foe.hp};
  }
  return first;
}

// Ce qu'on épingle de ce que le héros possède : l'Id et le niveau, dans
// l'ordre des emplacements.
struct GoldenOwned {
  std::uint16_t id = 0;
  std::uint8_t level = 0;
  [[nodiscard]] bool operator==(const GoldenOwned&) const = default;
};

// ⚠ LE BILAN EN OR, après kGoldenSteps pas de la partie en or. Il est épinglé
// AVEC la version des règles : si cet essai change, montez
// kSurvivorsRulesetVersion et kGoldenRulesetVersion ensemble, car un journal ne
// se rejoue que contre les règles qui l'ont produit. Les mêmes valeurs sous
// MSVC et sous g++-14.
inline constexpr std::uint16_t kGoldenRulesetVersion = 14;
inline constexpr sim::SurvivorsTally kGoldenTally{
    .survived_steps = 15000,
    .kills = 401,
    .boss_kills = 0,
    .kill_points = 1098,
    .level = 10,
    .exp_total = 429,
    .hp_left = 88,
    .damage_dealt = 14467,
    .gems_gathered = 260,
    .foes_alive = 398,
    .outcome = sim::SurvivorsOutcome::kRunning,
    .elite_kills = 1,
    .chests_opened = 1,
    .evolutions = 0,
};
inline constexpr sim::FieldPoint kGoldenHeroPosition{47396, 119859};
inline constexpr std::array<GoldenFoe, kGoldenFoeCount> kGoldenFoes{{
    {.serial = 171, .foe_id = 1063, .position = {70646, 116488}, .hp = 11},
    {.serial = 174, .foe_id = 1002, .position = {82059, 101345}, .hp = 15},
    {.serial = 176, .foe_id = 1007, .position = {80886, 109519}, .hp = 22},
    {.serial = 179, .foe_id = 1007, .position = {67546, 109589}, .hp = 22},
    {.serial = 180, .foe_id = 1063, .position = {76606, 107774}, .hp = 11},
}};
inline constexpr std::array<GoldenOwned, 7> kGoldenSkills{{
    {.id = 60001, .level = 1},  // le coup de baguette
    {.id = 19, .level = 1},     // Fire Bolt
    {.id = 14, .level = 1},     // Cold Bolt
    {.id = 18, .level = 2},     // Fire Wall
    {.id = 17, .level = 1},     // Fire Ball
    {.id = 15, .level = 2},     // Frost Diver
    {.id = 21, .level = 1},     // Thunderstorm
}};
inline constexpr std::array<GoldenOwned, 3> kGoldenCards{{
    {.id = 4183, .level = 1},  // Vagabond Wolf Card
    {.id = 4127, .level = 1},  // Nightmare Card
    {.id = 4197, .level = 1},  // Mastering Card
}};

}  // namespace ro::test_support
