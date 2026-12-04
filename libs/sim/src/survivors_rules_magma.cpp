#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"

#include "survivors_shipped.h"

namespace ro::sim::survivors {

namespace {

using enum FoeSize;
using enum SurvivorsElement;

// ── LE DONJON DE MAGMA : ses monstres, ses vagues, ses boss ─────────────────
// Les monstres de Nogg Road (mag_dun01..02) et du volcan de Thor (thor_v01..03).
// La horde est MÊLÉE dès le premier acte : le Feu de Nogg Road, la Terre de
// Knocker et l'Ombre de Diabolic, puis celle de Nightmare Terror. Le niveau,
// la taille, l'élément et la marche sont ceux de db/pre-re/mob_db.yml du
// serveur, et l'intervalle de contact son délai d'attaque, jamais sous
// kLeastTouchMs ; les PV, les dégâts et l'XP sont ceux du mode. Aucune carte de
// ces monstres n'est dans la réserve du mode : aucun ne porte de carte.

constexpr std::uint16_t kMagmaringId = 1836;
constexpr std::uint16_t kBlazerId = 1367;
constexpr std::uint16_t kExplosionId = 1383;
constexpr std::uint16_t kKnockerId = 1838;
constexpr std::uint16_t kDiabolicId = 1382;
constexpr std::uint16_t kGigId = 1387;
constexpr std::uint16_t kKahoId = 1072;
// Le Deleter qui vole : le second des deux Deleter de Nogg Road.
constexpr std::uint16_t kSkyDeleterId = 1385;
constexpr std::uint16_t kFireImpId = 1837;
constexpr std::uint16_t kGrizzlyId = 1381;
constexpr std::uint16_t kNightmareTerrorId = 1379;
constexpr std::uint16_t kLavaGolemId = 1366;
// Les mini-boss : le Deleter au sol de Nogg Road, et les gardiens du volcan.
constexpr std::uint16_t kDeleterId = 1384;
constexpr std::uint16_t kByorgueId = 1839;
constexpr std::uint16_t kKasaId = 1833;
constexpr std::uint16_t kSalamanderId = 1831;
// Le MVP du troisième étage du volcan.
constexpr std::uint16_t kIfritId = 1832;

// Le plus court intervalle de contact, celui des loups de la prairie : un
// gardien du volcan frappe toutes les 76 ms dans mob_db.
constexpr std::uint32_t kLeastTouchMs = 1200;

// Un monstre sans contact n'a pas d'intervalle.
constexpr std::uint32_t kNoTouchMs = 0;

// Explosion et Diabolic naissent en meute.
constexpr FoeBehaviour kExplosionPack{.pack = 3};
constexpr FoeBehaviour kDiabolicPack{.pack = 3};
// Gig, le scorpion, bondit vers le héros.
constexpr FoeBehaviour kGigLeap{
    .move = FoeMove::kBlinker, .period_ms = 4000, .telegraph_ms = 400, .reach_units = Cells(3)};
// Kaho lance un sort de feu, à six cases.
constexpr FoeBehaviour kKahoCaster{.move = FoeMove::kRanged,
                                   .period_ms = 3200,
                                   .telegraph_ms = 700,
                                   .reach_units = Cells(6),
                                   .shot_damage = 10,
                                   .shot_units_per_s = Cells(8),
                                   .shot_radius_units = CellTenths(5)};
// LES VOLANTS DU MAGMA, Sky Deleter et Fire Imp : au-dessus de la horde et
// des mares de lave, arrêtés par les murs.
constexpr FoeBehaviour kLavaFlyer{
    .move = FoeMove::kFlyer, .traits = static_cast<std::uint8_t>(kFoeOverHorde | kFoeCrossesLava)};
// Grizzly annonce, puis charge.
constexpr FoeBehaviour kGrizzlyCharge{.move = FoeMove::kCharger,
                                      .period_ms = 5500,
                                      .telegraph_ms = 600,
                                      .active_ms = 300,
                                      .reach_units = Cells(6),
                                      .dash_units_per_s = Cells(14)};
// Lava Golem ne recule pas, et laisse en tombant une flaque de lave.
constexpr FoeBehaviour kLavaGolemBody{.traits = kFoeKnockbackImmune,
                                      .puddle_damage = 4,
                                      .puddle_radius_units = CellTenths(20),
                                      .puddle_ms = 5000,
                                      .puddle_period_ms = 500};
constexpr FoeBehaviour kBossImmunities{
    .traits = static_cast<std::uint8_t>(kFoeKnockbackImmune | kFoeFreezeImmune)};

// LES LEVIERS DU MAGMA : comme au labo, ses salles enferment le héros avec la
// horde, et ses mares lui ferment des passages. Ses communs n'y gardent que
// cette part de leurs PV et de leurs dégâts (contact, tir et flaque, au moins
// un point) ; un mini-boss garde ses PV, mais pas plus de ses dégâts de
// contact. Ils tiennent la partie dans la cible du biome : une carte dure, de
// 40 à 50 % de victoires au robot.
constexpr std::int32_t kMagmaHpPct = 55;
constexpr std::int32_t kMagmaDamagePct = 50;
constexpr std::int32_t kWholePct = 100;

[[nodiscard]] constexpr std::int32_t Scaled(std::int32_t value, std::int32_t pct) noexcept {
  return value == 0 ? 0 : std::max(1, value * pct / kWholePct);
}

// Les tirs et les flaques d'un commun suivent la part de ses dégâts.
[[nodiscard]] constexpr FoeBehaviour ScaledBehaviour(FoeBehaviour behaviour) noexcept {
  behaviour.shot_damage = Scaled(behaviour.shot_damage, kMagmaDamagePct);
  behaviour.puddle_damage = Scaled(behaviour.puddle_damage, kMagmaDamagePct);
  return behaviour;
}

[[nodiscard]] constexpr std::uint32_t TouchMsOf(std::uint32_t attack_delay_ms) noexcept {
  return attack_delay_ms < kLeastTouchMs ? kLeastTouchMs : attack_delay_ms;
}

// Un monstre commun : niveau RO, taille, élément, PV, marche en ms par case,
// dégâts et délai d'attaque, XP, comportement.
[[nodiscard]] constexpr FoeRule Common(std::uint16_t foe_id, std::uint8_t ro_level, FoeSize size,
                                       SurvivorsElement element, std::int32_t hp,
                                       std::uint32_t walk_ms, std::int32_t touch_damage,
                                       std::uint32_t attack_delay_ms, std::uint32_t exp,
                                       const FoeBehaviour& behaviour = {}) noexcept {
  return FoeRule{.foe_id = foe_id,
                 .ro_level = ro_level,
                 .rank = FoeRank::kCommon,
                 .size = size,
                 .element = element,
                 .hp = Scaled(hp, kMagmaHpPct),
                 .ro_walk_ms_per_cell = walk_ms,
                 .touch_damage = Scaled(touch_damage, kMagmaDamagePct),
                 .touch_interval_ms = touch_damage == 0 ? kNoTouchMs : TouchMsOf(attack_delay_ms),
                 .exp = exp,
                 .behaviour = ScaledBehaviour(behaviour)};
}

// Un boss : comme un commun, à son rang, avec son armure.
[[nodiscard]] constexpr FoeRule Boss(FoeRank rank, std::uint16_t foe_id, std::uint8_t ro_level,
                                     FoeSize size, SurvivorsElement element, std::int32_t hp,
                                     std::uint32_t walk_ms, std::int32_t touch_damage,
                                     std::uint32_t attack_delay_ms, std::uint32_t exp,
                                     const FoeBehaviour& behaviour = {},
                                     std::int32_t armor_pct = 0) noexcept {
  FoeRule rule = Common(foe_id, ro_level, size, element, hp, walk_ms, touch_damage, attack_delay_ms,
                        exp, behaviour);
  rule.rank = rank;
  rule.hp = hp;
  if (rank != FoeRank::kMiniBoss) rule.touch_damage = touch_damage;
  rule.armor_pct = armor_pct;
  return rule;
}

// Common(Id, niveau, taille, élément, PV, ms par case, contact, délai d'attaque, XP[,
// comportement]).
constexpr std::array<FoeRule, kMagmaFoeCount> kMagmaFoes{{
    // L'entrée de Nogg Road, et ceux qui y descendent du volcan.
    Common(kMagmaringId, 40, kSmall, kFire, 18, 300, 4, 1472, 1),
    Common(kBlazerId, 43, kMedium, kFire, 22, 180, 4, 1732, 1),
    Common(kExplosionId, 46, kSmall, kFire, 14, 165, 4, 1260, 1, kExplosionPack),
    Common(kKnockerId, 50, kSmall, kEarth, 24, 200, 5, 1548, 1),
    Common(kDiabolicId, 67, kSmall, kDark, 20, 150, 5, 1080, 2, kDiabolicPack),
    // Le premier étage.
    Common(kGigId, 60, kSmall, kFire, 35, 170, 6, 1264, 3, kGigLeap),
    Common(kKahoId, 60, kMedium, kFire, 40, 150, 5, 1700, 4, kKahoCaster),
    // Le deuxième étage, et les diablotins du volcan.
    Common(kSkyDeleterId, 65, kMedium, kFire, 50, 175, 7, 1024, 6, kLavaFlyer),
    Common(kFireImpId, 76, kSmall, kFire, 45, 150, 7, 824, 7, kLavaFlyer),
    Common(kGrizzlyId, 68, kLarge, kFire, 80, 165, 9, 1492, 7, kGrizzlyCharge),
    Common(kNightmareTerrorId, 78, kLarge, kDark, 120, 165, 12, 1216, 12),
    Common(kLavaGolemId, 77, kLarge, kFire, 170, 400, 15, 2190, 14, kLavaGolemBody),
    // Les mini-boss et le MVP : PV fixes, marche de leur BossRule.
    Boss(FoeRank::kMiniBoss, kDeleterId, 66, kMedium, kFire, 900, 175, 12, 1020, 25),
    Boss(FoeRank::kMiniBoss, kByorgueId, 86, kMedium, kNeutral, 1000, 170, 12, 800, 30),
    Boss(FoeRank::kMiniBoss, kKasaId, 85, kLarge, kFire, 1400, 150, 13, 800, 40),
    Boss(FoeRank::kMiniBoss, kSalamanderId, 91, kLarge, kFire, 1700, 160, 14, 140, 45),
    Boss(FoeRank::kBoss, kIfritId, 99, kLarge, kFire, 16000, 130, 38, 212, 0, kBossImmunities),
}};

// ── Les vagues ─────────────────────────────────────────────────────────────
// Les planchers, les intervalles et les lots du labo : seul le bestiaire
// change.

constexpr std::uint32_t kActBreatherMs = 20000;
constexpr std::uint32_t kSilenceMs = 14 * kMinuteMs + 50000;

constexpr std::array<std::uint16_t, 4> kWave0Foes{kMagmaringId, kBlazerId, kKnockerId, kDiabolicId};
constexpr std::array<std::uint32_t, 4> kWave0Weights{35, 25, 25, 15};
constexpr std::array<std::uint16_t, 5> kWave1Foes{kMagmaringId, kBlazerId, kKnockerId, kDiabolicId,
                                                  kExplosionId};
constexpr std::array<std::uint32_t, 5> kWave1Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave2Foes{kBlazerId, kExplosionId, kKnockerId, kDiabolicId,
                                                  kMagmaringId};
constexpr std::array<std::uint32_t, 5> kWave2Weights{25, 20, 20, 20, 15};
constexpr std::array<std::uint16_t, 5> kWave3Foes{kGigId, kKnockerId, kBlazerId, kDiabolicId,
                                                  kExplosionId};
constexpr std::array<std::uint32_t, 5> kWave3Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave4Foes{kGigId, kKahoId, kKnockerId, kDiabolicId,
                                                  kBlazerId};
constexpr std::array<std::uint32_t, 5> kWave4Weights{25, 20, 20, 20, 15};
constexpr std::array<std::uint16_t, 5> kWave5Foes{kKahoId, kGigId, kDiabolicId, kKnockerId,
                                                  kSkyDeleterId};
constexpr std::array<std::uint32_t, 5> kWave5Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave6Foes{kSkyDeleterId, kGrizzlyId, kGigId, kKahoId,
                                                  kDiabolicId};
constexpr std::array<std::uint32_t, 5> kWave6Weights{25, 20, 20, 20, 15};
constexpr std::array<std::uint16_t, 4> kWave7Foes{kGrizzlyId, kSkyDeleterId, kFireImpId,
                                                  kKnockerId};
constexpr std::array<std::uint32_t, 4> kWave7Weights{30, 25, 25, 20};
constexpr std::array<std::uint16_t, 5> kWave8Foes{kFireImpId, kGrizzlyId, kSkyDeleterId, kKahoId,
                                                  kDiabolicId};
constexpr std::array<std::uint32_t, 5> kWave8Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave9Foes{kNightmareTerrorId, kDiabolicId, kFireImpId,
                                                  kGrizzlyId, kKnockerId};
constexpr std::array<std::uint32_t, 5> kWave9Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave10Foes{kNightmareTerrorId, kLavaGolemId, kDiabolicId,
                                                   kFireImpId, kGrizzlyId};
constexpr std::array<std::uint32_t, 5> kWave10Weights{25, 20, 20, 20, 15};
constexpr std::array<std::uint16_t, 4> kWave11Foes{kLavaGolemId, kNightmareTerrorId, kFireImpId,
                                                   kDiabolicId};
constexpr std::array<std::uint32_t, 4> kWave11Weights{25, 30, 25, 20};
constexpr std::array<std::uint16_t, 5> kWave12Foes{kNightmareTerrorId, kLavaGolemId, kFireImpId,
                                                   kSkyDeleterId, kDiabolicId};
constexpr std::array<std::uint32_t, 5> kWave12Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 5> kWave13Foes{kLavaGolemId, kNightmareTerrorId, kFireImpId,
                                                   kGrizzlyId, kKnockerId};
constexpr std::array<std::uint32_t, 5> kWave13Weights{25, 25, 20, 15, 15};
constexpr std::array<std::uint16_t, 4> kWave14Foes{kLavaGolemId, kNightmareTerrorId, kFireImpId,
                                                   kDiabolicId};
constexpr std::array<std::uint32_t, 4> kWave14Weights{30, 30, 25, 15};

[[nodiscard]] constexpr WaveRule Wave(std::uint32_t from_ms, std::span<const std::uint16_t> foe_ids,
                                      std::span<const std::uint32_t> weights, std::uint16_t floor,
                                      std::uint32_t interval_ms, std::uint8_t batch) noexcept {
  return WaveRule{.from_ms = from_ms,
                  .foe_ids = foe_ids,
                  .weights = weights,
                  .floor = floor,
                  .interval_ms = interval_ms,
                  .batch = batch};
}

// Wave(début, réserve, poids, plancher, intervalle en ms, lot).
constexpr std::array<WaveRule, 18> kMagmaWaves{{
    Wave(0, kWave0Foes, kWave0Weights, 6, 1000, 2),
    Wave(1 * kMinuteMs, kWave1Foes, kWave1Weights, 12, 1000, 3),
    Wave(2 * kMinuteMs, kWave2Foes, kWave2Weights, 18, 900, 3),
    Wave(3 * kMinuteMs, kWave3Foes, kWave3Weights, 24, 900, 4),
    Wave(4 * kMinuteMs, kWave4Foes, kWave4Weights, 30, 800, 4),
    Wave(5 * kMinuteMs, kWave5Foes, kWave5Weights, 36, 800, 5),
    Wave(6 * kMinuteMs, kWave6Foes, kWave6Weights, 44, 700, 5),
    Wave(7 * kMinuteMs, kWave7Foes, kWave7Weights, 32, 700, 6),
    Wave(7 * kMinuteMs + kActBreatherMs, kWave7Foes, kWave7Weights, 52, 700, 6),
    Wave(8 * kMinuteMs, kWave8Foes, kWave8Weights, 60, 600, 6),
    Wave(9 * kMinuteMs, kWave9Foes, kWave9Weights, 68, 600, 7),
    Wave(10 * kMinuteMs, kWave10Foes, kWave10Weights, 76, 500, 7),
    Wave(11 * kMinuteMs, kWave11Foes, kWave11Weights, 64, 500, 8),
    Wave(11 * kMinuteMs + kActBreatherMs, kWave11Foes, kWave11Weights, 84, 500, 8),
    Wave(12 * kMinuteMs, kWave12Foes, kWave12Weights, 92, 450, 8),
    Wave(13 * kMinuteMs, kWave13Foes, kWave13Weights, 104, 400, 9),
    Wave(14 * kMinuteMs, kWave14Foes, kWave14Weights, 120, 350, 10),
    // La vague silencieuse : sa réserve ne sert qu'à garder des poids valides.
    Wave(kSilenceMs, kWave14Foes, kWave14Weights, 0, 1000, 0),
}};

// ── LES COULÉES ────────────────────────────────────────────────────────────
// Un séisme dont chaque cercle laisse un sol brûlant (BossMoveRule::burn_ms).

constexpr std::uint32_t kBurnPeriodMs = 500;

// L'ÉRUPTION, sans boss : cinq cercles autour du héros, trois fois de suite.
constexpr std::array<BossMoveRule, 1> kEruptionFlow{{
    {.kind = BossMoveKind::kQuake,
     .period_ms = 6000,
     .telegraph_ms = 1200,
     .count = 5,
     .reach_units = Cells(7),
     .radius_units = CellTenths(25),
     .damage = 12,
     .burn_ms = 4000,
     .burn_period_ms = kBurnPeriodMs,
     .burn_damage = 3},
}};
// Le battement d'une pluie d'éruptions, à la seconde comme tout instant du déroulé.
constexpr std::uint32_t kEruptionBeatMs = 3000;

// ── Les événements ─────────────────────────────────────────────────────────
// L'après-midi : trois de cinq ; le crépuscule : deux de quatre ; la nuit :
// un de trois. Chaque acte peut tirer une éruption.
using enum EventKind;
[[nodiscard]] constexpr EventRule Eruption(std::uint32_t after_ms) noexcept {
  return EventRule{.at_ms = after_ms, .kind = kEruption, .flows = kEruptionFlow};
}
constexpr std::array<EventRule, 1> kMagmaringSwarm{{Part(kSwarm, kMagmaringId, 24)}};
constexpr std::array<EventRule, 2> kExplosionRound{{
    Part(kRing, kExplosionId, 12, Cells(10)),
    Part(kRing, kExplosionId, 12, Cells(7), kRoundTighteningMs),
}};
constexpr std::array<EventRule, 1> kGigRaid{{Part(kRaid, kGigId, 20)}};
constexpr std::array<EventRule, 1> kKnockerPincer{{Part(kPincer, kKnockerId, 24)}};
constexpr std::array<EventRule, 1> kDiabolicRing{{Part(kRing, kDiabolicId, 18, Cells(7))}};
constexpr std::array<EventDraw, 5> kAfternoon{{
    {.from_ms = 60000, .to_ms = 120000, .parts = kMagmaringSwarm},
    {.from_ms = 120000, .to_ms = 240000, .parts = kExplosionRound},
    {.from_ms = 210000, .to_ms = 330000, .parts = kGigRaid},
    {.from_ms = 90000, .to_ms = 200000, .parts = kKnockerPincer},
    {.from_ms = 260000, .to_ms = 390000, .parts = kDiabolicRing},
}};
constexpr std::array<EventRule, 3> kEruptionRain{{
    Eruption(0),
    Eruption(kEruptionBeatMs),
    Eruption(2 * kEruptionBeatMs),
}};
constexpr std::array<EventRule, 1> kFireImpSwarm{{Part(kSwarm, kFireImpId, 20)}};
constexpr std::array<EventRule, 1> kGrizzlyRaid{{Part(kRaid, kGrizzlyId, 14)}};
constexpr std::array<EventRule, 1> kKahoRing{{Part(kRing, kKahoId, 12, Cells(9))}};
constexpr std::array<EventDraw, 4> kDusk{{
    {.from_ms = 470000, .to_ms = 620000, .parts = kEruptionRain},
    {.from_ms = 460000, .to_ms = 560000, .parts = kFireImpSwarm},
    {.from_ms = 500000, .to_ms = 640000, .parts = kGrizzlyRaid},
    {.from_ms = 480000, .to_ms = 600000, .parts = kKahoRing},
}};
constexpr std::array<EventRule, 1> kNightmareRaid{{Part(kRaid, kNightmareTerrorId, 16)}};
constexpr std::array<EventRule, 2> kLavaGolemRound{{
    Part(kRing, kLavaGolemId, 8, Cells(10)),
    Part(kRing, kLavaGolemId, 8, Cells(7), kRoundTighteningMs),
}};
constexpr std::array<EventRule, 4> kNightEruption{{
    Eruption(0),
    Eruption(kEruptionBeatMs),
    Eruption(2 * kEruptionBeatMs),
    Eruption(3 * kEruptionBeatMs),
}};
constexpr std::array<EventDraw, 3> kNight{{
    {.from_ms = 700000, .to_ms = 820000, .parts = kNightmareRaid},
    {.from_ms = 740000, .to_ms = 840000, .parts = kLavaGolemRound},
    {.from_ms = 720000, .to_ms = 830000, .parts = kNightEruption},
}};
constexpr std::array<EventActRule, kScheduleActCount> kMagmaActs{{
    {.pool = kAfternoon, .picks = 3},
    {.pool = kDusk, .picks = 2},
    {.pool = kNight, .picks = 1},
}};

// ── Les boss ───────────────────────────────────────────────────────────────

// Le Deleter au sol charge, et appelle les Explosion de sa meute.
constexpr std::array<BossMoveRule, 2> kDeleterMoves{{
    {.kind = BossMoveKind::kCharge,
     .first_ms = 6000,
     .period_ms = 7000,
     .telegraph_ms = 700,
     .effect_ms = 400,
     .reach_units = Cells(6)},
    {.kind = BossMoveKind::kSummon,
     .first_ms = 9000,
     .period_ms = 9000,
     .foe_id = kExplosionId,
     .count = 5},
}};

// Byorgue, le bandit du volcan : il bondit, puis s'éloigne quand on le touche.
constexpr std::array<BossMoveRule, 2> kByorgueMoves{{
    {.kind = BossMoveKind::kLeap,
     .first_ms = 4000,
     .period_ms = 5000,
     .telegraph_ms = 400,
     .reach_units = Cells(5)},
    {.kind = BossMoveKind::kFlee, .period_ms = 4000, .effect_ms = 800},
}};

// Kasa, la flamme : des coulées annoncées, et des Magmaring.
constexpr std::array<BossMoveRule, 2> kKasaMoves{{
    {.kind = BossMoveKind::kQuake,
     .first_ms = 5000,
     .period_ms = 8000,
     .telegraph_ms = 1100,
     .count = 3,
     .reach_units = Cells(4),
     .radius_units = CellTenths(25),
     .damage = 15,
     .burn_ms = 4000,
     .burn_period_ms = kBurnPeriodMs,
     .burn_damage = 3},
    {.kind = BossMoveKind::kSummon,
     .first_ms = 10000,
     .period_ms = 10000,
     .foe_id = kMagmaringId,
     .count = 6},
}};

// Salamander bondit, puis la lave coule sous le héros.
constexpr std::array<BossMoveRule, 2> kSalamanderMoves{{
    {.kind = BossMoveKind::kLeap,
     .first_ms = 5000,
     .period_ms = 6000,
     .telegraph_ms = 400,
     .reach_units = Cells(5)},
    {.kind = BossMoveKind::kQuake,
     .first_ms = 8000,
     .period_ms = 8000,
     .telegraph_ms = 1000,
     .count = 2,
     .reach_units = Cells(3),
     .radius_units = CellTenths(30),
     .damage = 20,
     .burn_ms = 5000,
     .burn_period_ms = kBurnPeriodMs,
     .burn_damage = 4},
}};

[[nodiscard]] constexpr BossMoveRule Phased(BossMoveRule move, std::uint8_t from_hp_pct,
                                            std::uint8_t to_hp_pct) noexcept {
  move.from_hp_pct = from_hp_pct;
  move.to_hp_pct = to_hp_pct;
  return move;
}

[[nodiscard]] constexpr BossMoveRule Pressed(BossMoveRule move, std::uint32_t period_ms,
                                             std::uint8_t count) noexcept {
  move.period_ms = period_ms;
  move.count = count;
  return move;
}

// Le MVP, par phase de PV restants : 100–60 %, 60–25 %, 25–0 %, comme le
// Pharaon et Hatii.
constexpr std::uint8_t kRagePct = 25;
constexpr std::uint8_t kSecondPhasePct = 60;
constexpr std::uint32_t kRageQuakeMs = 4000;
constexpr std::uint8_t kRageSummons = 5;

// IFRIT : des coulées qui grossissent de phase en phase, sa charge, et les
// diablotins du volcan, puis les golems de lave. Il n'appelle ni Kasa ni
// Salamander : un mini-boss invoqué lâcherait son coffre.
constexpr BossMoveRule kIfritFlow{.kind = BossMoveKind::kQuake,
                                  .first_ms = 5000,
                                  .period_ms = 7000,
                                  .telegraph_ms = 1100,
                                  .count = 3,
                                  .reach_units = Cells(4),
                                  .radius_units = CellTenths(30),
                                  .damage = 35,
                                  .burn_ms = 5000,
                                  .burn_period_ms = kBurnPeriodMs,
                                  .burn_damage = 6};
constexpr BossMoveRule kIfritCharge{.kind = BossMoveKind::kCharge,
                                    .first_ms = 8000,
                                    .period_ms = 8000,
                                    .telegraph_ms = 700,
                                    .effect_ms = 500,
                                    .reach_units = Cells(7)};
constexpr BossMoveRule kIfritImps{.kind = BossMoveKind::kSummon,
                                  .first_ms = 12000,
                                  .period_ms = 12000,
                                  .foe_id = kFireImpId,
                                  .count = 3};
constexpr BossMoveRule kIfritGolems{.kind = BossMoveKind::kSummon,
                                    .first_ms = 6000,
                                    .period_ms = 14000,
                                    .foe_id = kLavaGolemId,
                                    .count = 2};
// Le grand brasier de la deuxième phase : plus de cercles, plus loin.
constexpr BossMoveRule kIfritBlaze{.kind = BossMoveKind::kQuake,
                                   .period_ms = 6000,
                                   .telegraph_ms = 1300,
                                   .count = 5,
                                   .reach_units = Cells(6),
                                   .radius_units = CellTenths(30),
                                   .damage = 45,
                                   .burn_ms = 6000,
                                   .burn_period_ms = kBurnPeriodMs,
                                   .burn_damage = 6};
constexpr std::array<BossMoveRule, 7> kIfritMoves{{
    Phased(kIfritFlow, kWholeHpPct, kSecondPhasePct),
    Phased(kIfritCharge, kWholeHpPct, kRagePct),
    Phased(kIfritImps, kWholeHpPct, kRagePct),
    Phased(kIfritBlaze, kSecondPhasePct, kRagePct),
    Phased(kIfritGolems, kSecondPhasePct, 0),
    Phased(Pressed(kIfritBlaze, kRageQuakeMs, kIfritBlaze.count), kRagePct, 0),
    Phased(Pressed(kIfritImps, kIfritImps.period_ms, kRageSummons), kRagePct, 0),
}};

constexpr BossRule kDeleter{.foe_id = kDeleterId, .walk_ms_per_cell = 175, .moves = kDeleterMoves};
constexpr BossRule kByorgue{.foe_id = kByorgueId, .walk_ms_per_cell = 140, .moves = kByorgueMoves};
constexpr BossRule kKasa{.foe_id = kKasaId, .walk_ms_per_cell = 150, .moves = kKasaMoves};
constexpr BossRule kSalamander{
    .foe_id = kSalamanderId, .walk_ms_per_cell = 150, .moves = kSalamanderMoves};

// Un mini-boss toutes les deux minutes de 3:00 à 11:00, tiré parmi les
// candidats de son créneau, puis Ifrit à 15:00.
constexpr std::array<BossRule, 2> kAt3{{At(kDeleter, 3 * kMinuteMs), At(kByorgue, 3 * kMinuteMs)}};
constexpr std::array<BossRule, 2> kAt5{{At(kByorgue, 5 * kMinuteMs), At(kDeleter, 5 * kMinuteMs)}};
constexpr std::array<BossRule, 1> kAt7{{At(kKasa, 7 * kMinuteMs)}};
constexpr std::array<BossRule, 2> kAt9{{At(kSalamander, 9 * kMinuteMs), At(kKasa, 9 * kMinuteMs)}};
constexpr std::array<BossRule, 2> kAt11{
    {At(kKasa, 11 * kMinuteMs), At(kSalamander, 11 * kMinuteMs)}};
constexpr std::array<BossSlotRule, 5> kMagmaSlots{{
    {.candidates = kAt3},
    {.candidates = kAt5},
    {.candidates = kAt7},
    {.candidates = kAt9},
    {.candidates = kAt11},
}};

constexpr std::array<BossRule, 1> kIfritBosses{{
    {.at_ms = 15 * kMinuteMs,
     .foe_id = kIfritId,
     .final = true,
     .walk_ms_per_cell = 130,
     .moves = kIfritMoves},
}};

}  // namespace

std::span<const FoeRule> MagmaFoes() { return kMagmaFoes; }

ArenaContent MagmaContent() {
  return ArenaContent{.waves = kMagmaWaves, .bosses = kIfritBosses, .events = {}};
}

ArenaDraws MagmaDraws() { return ArenaDraws{.event_acts = kMagmaActs, .boss_slots = kMagmaSlots}; }

}  // namespace ro::sim::survivors
