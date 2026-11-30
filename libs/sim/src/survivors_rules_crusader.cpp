#include <array>
#include <cstdint>
#include <span>

#include "ro/core/i18n.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"

#include "survivors_shipped.h"

namespace ro::sim::survivors {

namespace {

// ── LE CROISÉ : sa classe, ses skills et ses évolutions ────────────────────
// Il encaisse et rend : le plus de PV du mode, la marche la plus lente, un
// aimant court, et une lumière sacrée qui ronge les morts-vivants et l'Ombre.
// Il frappe au bouclier, de près ou en le lançant, et se soigne. Croisé dès
// le départ, il devient Paladin à sa renaissance ; ses évolués viennent du
// Paladin et du Royal Guard.

constexpr std::uint16_t kCrusaderClassId = 6;
constexpr std::uint16_t kCrusaderJobId = 14;       // l'apparence, dès le départ
constexpr std::uint16_t kPaladinJobId = 4015;      // rené
constexpr std::uint16_t kCrusaderPecoJobId = 21;   // monté sur son Peco Peco
constexpr std::uint16_t kPaladinPecoJobId = 4022;  // monté, rené
constexpr std::int32_t kCrusaderMaxHp = 1000;
constexpr std::uint32_t kCrusaderWalkMsPerCell = 170;
constexpr std::int32_t kCrusaderMagnetTenths = 22;
constexpr std::int32_t kCrusaderDamagePctPerLevel = 1;
constexpr std::int32_t kCrusaderDamagePctCap = 25;
constexpr std::uint16_t kCrusaderRebornLevel = 50;
constexpr std::int32_t kCrusaderRebornDamagePct = 5;
constexpr std::int32_t kCrusaderFinalBossHpBonusPct = 50;

// Holy Cross : la croix tranchée en deux coups, sur ce qui est à portée de bras.
constexpr std::uint8_t kHolyCrossHits = 2;
constexpr std::uint32_t kHolyCrossIntervalMs = 120;

// Shield Charge : le coup de bouclier, à portée de bras, qui repousse.
constexpr std::int32_t kShieldChargeReachTenths = 25;
constexpr std::uint32_t kShieldChargeIntervalMs = 150;
constexpr std::int32_t kShieldChargeKnockbackTenths = 12;

// Shield Boomerang : le bouclier lancé, qui rebondit de monstre en monstre.
constexpr std::int32_t kShieldThrowReachCells = 7;
constexpr std::uint32_t kShieldThrowIntervalMs = 200;
constexpr std::int32_t kShieldBouncePct = 70;
constexpr std::int32_t kShieldBounceReachCells = 3;

// Grand Cross : la croix de lumière autour du héros, par vagues.
constexpr std::uint32_t kGrandCrossWaveMs = 400;

// Heal : le soin du héros le plus blessé à portée.
constexpr std::int32_t kHealReachCells = 6;

// Auto Guard : le bouclier qui pare, sous ce seuil de PV.
constexpr std::int32_t kGuardBelowHpPct = 60;

// Holy Cross aveugle ; le bouclier étourdit.
constexpr std::uint32_t kHolyCrossBlindMs = 1500;
constexpr std::uint32_t kShieldStunMs = 800;
constexpr std::uint32_t kShieldChainStunMs = 1000;
// Le choc du bouclier étourdit aussi autour du monstre qu'il frappe.
constexpr std::int32_t kShieldShockTenths = 20;

// Grand Cross coûte une part des PV actuels (Q4), sans faire passer sous la
// moitié des PV max.
constexpr std::int32_t kGrandCrossHpCostPct = 10;

// Reflect Shield : la posture du renvoi, plus longue que celle de Defender.
constexpr std::uint32_t kReflectShieldLifeMs = 9000;
// Reflect Damage : le renvoi éclabousse autour du monstre qui frappe.
constexpr std::int32_t kReflectDamageSplashCells = 2;
constexpr std::int32_t kReflectDamageSplashPct = 60;

// Sacrifice : trois coups au contact, chaque salve au prix d'une part des PV.
constexpr std::uint8_t kSacrificeHits = 3;
constexpr std::uint32_t kSacrificeIntervalMs = 150;
constexpr std::int32_t kSacrificeReachTenths = 30;
constexpr std::int32_t kSacrificeHpCostPct = 9;
// Chaque coup gagne une fois et demie les PV que la salve a coûtés.
constexpr std::int32_t kSacrificeCostDamagePct = 150;

// Un niveau de Holy Cross : deux coups de `damage`, à `reach_tenths` dixièmes
// de case, qui aveuglent.
[[nodiscard]] constexpr SkillLevel Cross(std::int32_t damage, std::uint32_t cooldown_ms,
                                         std::int32_t reach_tenths) noexcept {
  return SkillLevel{.damage = damage,
                    .cooldown_ms = cooldown_ms,
                    .amount = kHolyCrossHits,
                    .interval_ms = kHolyCrossIntervalMs,
                    .reach_units = CellTenths(reach_tenths),
                    .blind_ms = kHolyCrossBlindMs};
}

// Un niveau de Shield Charge : `amount` coups de `damage`, qui étourdissent le
// monstre frappé et ceux qui l'entourent.
[[nodiscard]] constexpr SkillLevel Charge(std::uint8_t amount, std::int32_t damage,
                                          std::uint32_t cooldown_ms) noexcept {
  return SkillLevel{.damage = damage,
                    .cooldown_ms = cooldown_ms,
                    .amount = amount,
                    .interval_ms = kShieldChargeIntervalMs,
                    .reach_units = CellTenths(kShieldChargeReachTenths),
                    .knockback_units = CellTenths(kShieldChargeKnockbackTenths),
                    .stun_ms = kShieldStunMs,
                    .stun_radius_units = CellTenths(kShieldShockTenths)};
}

// Un niveau de bouclier lancé : `amount` boucliers de `damage`, qui rebondissent
// `bounces` fois.
[[nodiscard]] constexpr SkillLevel Throw(std::uint8_t amount, std::int32_t damage,
                                         std::uint32_t cooldown_ms, std::uint8_t bounces) noexcept {
  return SkillLevel{.damage = damage,
                    .cooldown_ms = cooldown_ms,
                    .amount = amount,
                    .interval_ms = kShieldThrowIntervalMs,
                    .reach_units = Cells(kShieldThrowReachCells),
                    .bounces = bounces,
                    .bounce_pct = kShieldBouncePct,
                    .bounce_reach_units = Cells(kShieldBounceReachCells)};
}

// Un niveau de Grand Cross : `waves` vagues de `damage`, de rayon
// `radius_tenths` dixièmes de case, autour du héros, au prix d'une part de ses
// PV.
[[nodiscard]] constexpr SkillLevel GrandCross(std::uint8_t waves, std::int32_t damage,
                                              std::uint32_t cooldown_ms,
                                              std::int32_t radius_tenths) noexcept {
  return SkillLevel{.damage = damage,
                    .cooldown_ms = cooldown_ms,
                    .amount = waves,
                    .interval_ms = kGrandCrossWaveMs,
                    .area_radius_units = CellTenths(radius_tenths),
                    .self_hp_cost_pct = kGrandCrossHpCostPct};
}

// Un niveau de soin : `heal_pct` % des PV max du plus blessé.
[[nodiscard]] constexpr SkillLevel Mend(std::int32_t heal_pct, std::uint32_t cooldown_ms) noexcept {
  return SkillLevel{
      .cooldown_ms = cooldown_ms, .reach_units = Cells(kHealReachCells), .heal_pct = heal_pct};
}

// Un niveau de parade : intouchable `life_ms` au coup reçu sous le seuil.
[[nodiscard]] constexpr SkillLevel Guard(std::uint32_t life_ms, std::uint32_t cooldown_ms,
                                         std::int32_t below_hp_pct) noexcept {
  return SkillLevel{
      .cooldown_ms = cooldown_ms, .life_ms = life_ms, .reflex_below_hp_pct = below_hp_pct};
}

// Le niveau `level`, qui étourdit `stun_ms`.
[[nodiscard]] constexpr SkillLevel Stunning(SkillLevel level, std::uint32_t stun_ms) noexcept {
  level.stun_ms = stun_ms;
  return level;
}

// Un niveau de posture : `bonus` à sa statistique pendant `life_ms`, toutes les
// `cooldown_ms`.
[[nodiscard]] constexpr SkillLevel Stance(std::uint32_t life_ms, std::uint32_t cooldown_ms,
                                          std::int32_t bonus) noexcept {
  return SkillLevel{.cooldown_ms = cooldown_ms, .life_ms = life_ms, .stance_bonus = bonus};
}

// Un niveau de dévotion : `devotion_pct` % des coups des alliés à `reach_cells`
// cases.
[[nodiscard]] constexpr SkillLevel Devote(std::int32_t devotion_pct,
                                          std::int32_t reach_cells) noexcept {
  return SkillLevel{.reach_units = Cells(reach_cells), .devotion_pct = devotion_pct};
}

// Cross(dégâts de chaque coup, recharge en ms, portée en dixièmes).
constexpr std::array<SkillLevel, kMostSkillLevels> kHolyCrossLevels{{
    Cross(16, 1100, 28),
    Cross(19, 1100, 28),
    Cross(19, 1000, 30),
    Cross(23, 1000, 30),
    Cross(23, 950, 32),
    Cross(27, 900, 32),
    Cross(31, 850, 35),
    Cross(37, 800, 36),
}};

// Charge(coups, dégâts, recharge en ms).
constexpr std::array<SkillLevel, kMostSkillLevels> kShieldChargeLevels{{
    Charge(1, 30, 1000),
    Charge(1, 36, 1000),
    Charge(2, 34, 1000),
    Charge(2, 40, 950),
    Charge(2, 47, 900),
    Charge(3, 44, 900),
    Charge(3, 52, 850),
    Charge(3, 62, 800),
}};

// Throw(boucliers, dégâts, recharge en ms, rebonds).
constexpr std::array<SkillLevel, kMostSkillLevels> kShieldBoomerangLevels{{
    Throw(1, 30, 1500, 1),
    Throw(1, 36, 1500, 1),
    Throw(1, 36, 1400, 2),
    Throw(2, 34, 1400, 2),
    Throw(2, 40, 1300, 2),
    Throw(2, 40, 1250, 3),
    Throw(2, 47, 1200, 3),
    Throw(3, 47, 1100, 3),
}};

// GrandCross(vagues, dégâts, recharge en ms, rayon en dixièmes).
constexpr std::array<SkillLevel, kMostSkillLevels> kGrandCrossLevels{{
    GrandCross(2, 22, 3200, 25),
    GrandCross(2, 27, 3100, 25),
    GrandCross(3, 27, 3000, 28),
    GrandCross(3, 32, 2900, 28),
    GrandCross(3, 32, 2800, 32),
    GrandCross(4, 32, 2700, 32),
    GrandCross(4, 38, 2600, 36),
    GrandCross(4, 45, 2400, 40),
}};

// Mend(soin en %, recharge en ms).
constexpr std::array<SkillLevel, kMostSkillLevels> kHealLevels{{
    Mend(5, 6500),
    Mend(6, 6300),
    Mend(7, 6000),
    Mend(8, 5800),
    Mend(9, 5500),
    Mend(10, 5200),
    Mend(11, 4900),
    Mend(13, 4500),
}};

// Guard(intouchable en ms, recharge en ms, seuil en %).
constexpr std::array<SkillLevel, kMostSkillLevels> kAutoGuardLevels{{
    Guard(800, 9000, kGuardBelowHpPct),
    Guard(850, 8700, kGuardBelowHpPct),
    Guard(900, 8400, kGuardBelowHpPct),
    Guard(950, 8000, kGuardBelowHpPct),
    Guard(1000, 7600, kGuardBelowHpPct),
    Guard(1100, 7200, kGuardBelowHpPct),
    Guard(1200, 6600, kGuardBelowHpPct),
    Guard(1400, 6000, kGuardBelowHpPct),
}};

// Defender(durée en ms, recharge en ms, armure) : plus long qu'Endure.
constexpr std::array<SkillLevel, kMostSkillLevels> kDefenderLevels{{
    Stance(7000, 16000, 2),
    Stance(7500, 15500, 2),
    Stance(8000, 15000, 3),
    Stance(8500, 14500, 3),
    Stance(9000, 14000, 4),
    Stance(9500, 13500, 4),
    Stance(10000, 13000, 5),
    Stance(10000, 12000, 6),
}};

// Reflect Shield(durée en ms, recharge en ms, renvoi en %).
constexpr std::array<SkillLevel, kMostSkillLevels> kReflectShieldLevels{{
    Stance(kReflectShieldLifeMs, 17000, 10),
    Stance(kReflectShieldLifeMs, 16500, 14),
    Stance(kReflectShieldLifeMs, 16000, 18),
    Stance(kReflectShieldLifeMs, 15500, 22),
    Stance(kReflectShieldLifeMs, 15000, 26),
    Stance(kReflectShieldLifeMs, 14500, 30),
    Stance(kReflectShieldLifeMs, 14000, 35),
    Stance(kReflectShieldLifeMs, 13000, 40),
}};

// Spear Quicken(durée en ms, recharge en ms, recharges raccourcies en %).
constexpr std::array<SkillLevel, kMostSkillLevels> kSpearQuickenLevels{{
    Stance(5000, 15000, 12),
    Stance(5500, 14500, 15),
    Stance(6000, 14000, 18),
    Stance(6500, 13500, 20),
    Stance(7000, 13000, 23),
    Stance(7500, 12500, 25),
    Stance(8000, 12000, 28),
    Stance(8000, 11000, 30),
}};

// Devote(part détournée en %, portée en cases).
constexpr std::array<SkillLevel, kMostSkillLevels> kDevotionLevels{{
    Devote(10, 5),
    Devote(12, 5),
    Devote(14, 6),
    Devote(16, 6),
    Devote(18, 6),
    Devote(20, 7),
    Devote(23, 7),
    Devote(26, 8),
}};

// ── Les évolués : un niveau chacun, que seul un coffre donne ──────────────

// Pressure : la lumière sacrée écrase le plus fort.
constexpr std::array<SkillLevel, 1> kPressureLevels{{
    {.damage = 320, .cooldown_ms = 1500, .reach_units = Cells(8)},
}};

// Ray of Genesis : une croix de lumière posée sur la horde, vague après vague.
constexpr std::array<SkillLevel, 1> kRayOfGenesisLevels{{
    {.damage = 46,
     .cooldown_ms = 2200,
     .amount = 4,
     .interval_ms = 350,
     .reach_units = Cells(7),
     .area_radius_units = Cells(4)},
}};

// Shield Chain : l'union des deux coups de bouclier, une rafale qui rebondit
// et étourdit.
constexpr std::array<SkillLevel, 1> kShieldChainLevels{{
    Stunning(Throw(3, 72, 1000, 3), kShieldChainStunMs),
}};

// Gospel : le chant de bataille soigne largement le plus blessé.
constexpr std::array<SkillLevel, 1> kGospelLevels{{
    Mend(22, 3500),
}};

// Prestige : la parade dure, et vient plus tôt.
constexpr std::array<SkillLevel, 1> kPrestigeLevels{{
    Guard(2000, 9000, 70),
}};

// Reflect Damage : le renvoi le plus fort, qui éclabousse la horde autour du
// monstre qui frappe.
constexpr std::array<SkillLevel, 1> kReflectDamageLevels{{
    {.cooldown_ms = 12000,
     .life_ms = 10000,
     .area_radius_units = Cells(kReflectDamageSplashCells),
     .splash_pct = kReflectDamageSplashPct,
     .stance_bonus = 50},
}};

// Sacrifice : le Croisé paie de sa vie des coups d'autant plus lourds qu'ils
// lui coûtent ; sous la moitié de ses PV, il ne paie rien et frappe de sa
// seule base.
constexpr std::array<SkillLevel, 1> kSacrificeLevels{{
    {.damage = 160,
     .cooldown_ms = 1600,
     .amount = kSacrificeHits,
     .interval_ms = kSacrificeIntervalMs,
     .reach_units = CellTenths(kSacrificeReachTenths),
     .self_hp_cost_pct = kSacrificeHpCostPct,
     .hp_cost_damage_pct = kSacrificeCostDamagePct},
}};

constexpr std::array<SurvivorsSkillRule, kCrusaderPoolSkillCount + kCrusaderEvolvedSkillCount>
    kCrusaderSkills{{
        {.skill_id = kHolyCrossId,
         .key = "holy_cross",
         .description =
             core::TrText("Une croix sacrée frappe deux fois le monstre à portée de bras."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kHoly,
         .levels = kHolyCrossLevels},
        {.skill_id = kShieldChargeId,
         .key = "shield_charge",
         .description = core::TrText(
             "Un coup de bouclier repousse et étourdit le monstre au contact, et ses voisins."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kShieldChargeLevels},
        {.skill_id = kShieldBoomerangId,
         .key = "shield_boomerang",
         .description = core::TrText("Votre bouclier lancé rebondit de monstre en monstre."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kShieldBoomerangLevels},
        {.skill_id = kGrandCrossId,
         .key = "grand_cross",
         .description = core::TrText("Une croix de lumière brûle la horde autour de vous."),
         .archetype = SkillArchetype::kStorm,
         .target = TargetRule::kHero,
         .element = SurvivorsElement::kHoly,
         .levels = kGrandCrossLevels},
        {.skill_id = kHealId,
         .key = "heal",
         .description = core::TrText("Une prière soigne le héros le plus blessé à portée."),
         .archetype = SkillArchetype::kMend,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kHealLevels},
        {.skill_id = kAutoGuardId,
         .key = "auto_guard",
         .description =
             core::TrText("Blessé, votre bouclier pare : un instant, plus rien ne vous touche."),
         .archetype = SkillArchetype::kReflex,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kAutoGuardLevels},
        {.skill_id = kDefenderId,
         .key = "defender",
         .description =
             core::TrText("Par moments, vous levez le bouclier : votre armure augmente."),
         .archetype = SkillArchetype::kStance,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kDefenderLevels,
         .stance_stat = SurvivorsStat::kArmor},
        {.skill_id = kSpearQuickenId,
         .key = "spear_quicken",
         .description = core::TrText(
             "Par moments, votre lance s'accélère : toutes les recharges raccourcissent."),
         .archetype = SkillArchetype::kStance,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kSpearQuickenLevels,
         .stance_stat = SurvivorsStat::kCooldownPct},
        {.skill_id = kReflectShieldId,
         .key = "reflect_shield",
         .description = core::TrText(
             "Par moments, votre bouclier renvoie une part des coups qu'on vous porte au contact."),
         .archetype = SkillArchetype::kStance,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kReflectShieldLevels,
         .stance_stat = SurvivorsStat::kReflectPct},
        {.skill_id = kDevotionId,
         .key = "devotion",
         .description = core::TrText(
             "En équipe, vous prenez sur vous une part des coups de vos coéquipiers proches."),
         .archetype = SkillArchetype::kDevotion,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kDevotionLevels,
         .coop_only = true},
        {.skill_id = kPressureId,
         .key = "pressure",
         .description = core::TrText("La lumière sacrée écrase le monstre le plus fort."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kStrongest,
         .element = SurvivorsElement::kHoly,
         .levels = kPressureLevels},
        {.skill_id = kRayOfGenesisId,
         .key = "ray_of_genesis",
         .description = core::TrText("Une croix de lumière tombe sur la horde, vague après vague."),
         .archetype = SkillArchetype::kStorm,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kHoly,
         .levels = kRayOfGenesisLevels},
        {.skill_id = kShieldChainId,
         .key = "shield_chain",
         .description = core::TrText("Une rafale de boucliers rebondit à travers la horde."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kShieldChainLevels},
        {.skill_id = kGospelId,
         .key = "gospel",
         .description = core::TrText("Le chant de bataille soigne largement le plus blessé."),
         .archetype = SkillArchetype::kMend,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kGospelLevels},
        {.skill_id = kPrestigeId,
         .key = "prestige",
         .description = core::TrText("Blessé, vous parez longtemps : plus rien ne vous touche."),
         .archetype = SkillArchetype::kReflex,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kPrestigeLevels},
        {.skill_id = kReflectDamageId,
         .key = "reflect_damage",
         .description = core::TrText(
             "Par moments, les coups qu'on vous porte reviennent, et blessent la horde autour."),
         .archetype = SkillArchetype::kStance,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kReflectDamageLevels,
         .stance_stat = SurvivorsStat::kReflectPct},
        {.skill_id = kSacrificeId,
         .key = "sacrifice",
         .description = core::TrText(
             "Vous payez de vos PV trois coups terribles sur le monstre à portée de bras."),
         .archetype = SkillArchetype::kTargetStrike,
         .target = TargetRule::kNearest,
         .element = SurvivorsElement::kNeutral,
         .levels = kSacrificeLevels},
    }};

constexpr std::array<EvolutionRule, kCrusaderEvolvedSkillCount> kCrusaderEvolutions{{
    {.skill_id = kHolyCrossId, .card_item_id = kSeyrenCardId, .evolved_skill_id = kPressureId},
    {.skill_id = kGrandCrossId,
     .card_item_id = kPaladinRandelCardId,
     .evolved_skill_id = kRayOfGenesisId},
    // L'UNION : les deux coups de bouclier fondus en une rafale.
    {.skill_id = kShieldBoomerangId,
     .card_item_id = 0,
     .evolved_skill_id = kShieldChainId,
     .partner_skill_id = kShieldChargeId},
    {.skill_id = kHealId, .card_item_id = kFreezerCardId, .evolved_skill_id = kGospelId},
    {.skill_id = kAutoGuardId, .card_item_id = kRandelCardId, .evolved_skill_id = kPrestigeId},
    {.skill_id = kReflectShieldId,
     .card_item_id = kIsisCardId,
     .evolved_skill_id = kReflectDamageId},
    {.skill_id = kDevotionId, .card_item_id = kGeminiCardId, .evolved_skill_id = kSacrificeId},
}};

constexpr std::array<std::uint16_t, 3> kCrusaderStarterSkills{kHolyCrossId, kShieldChargeId,
                                                              kShieldBoomerangId};
constexpr std::array<std::uint16_t, kCrusaderPoolSkillCount> kCrusaderSkillPool{
    kHolyCrossId, kShieldChargeId, kShieldBoomerangId, kGrandCrossId,    kHealId,
    kAutoGuardId, kDefenderId,     kSpearQuickenId,    kReflectShieldId, kDevotionId};

// Seyren Windsor : ses coups portent plus, comme Hornet.
constexpr std::array<std::int32_t, kMostCardLevels> kSeyrenLevels{6, 12, 18, 24, 30};
// Paladin Randel : des PV max, plus que Pupa.
constexpr std::array<std::int32_t, kMostCardLevels> kPaladinRandelLevels{30, 60, 90, 120, 150};
// Freezer : il récupère des PV, comme Spore.
constexpr std::array<std::int32_t, kMostCardLevels> kFreezerLevels{30, 60, 90, 120, 150};
// Isis : il encaisse mieux.
constexpr std::array<std::int32_t, kMostCardLevels> kIsisLevels{1, 2, 3, 4, 5};
// Randel : une part des coups le manque.
constexpr std::array<std::int32_t, kMostCardLevels> kRandelLevels{5, 10, 15, 20, 25};
// Gemini-S58 : une part des coups au contact revient à qui frappe.
constexpr std::array<std::int32_t, kMostCardLevels> kGeminiLevels{5, 10, 15, 20, 25};
constexpr std::array<CardRule, kCrusaderCardCount> kCrusaderCards{{
    {.card_item_id = kSeyrenCardId,
     .key = "seyren_windsor_card",
     .description = core::TrText("Dégâts augmentés."),
     .stat = SurvivorsStat::kDamagePct,
     .per_level = kSeyrenLevels},
    {.card_item_id = kPaladinRandelCardId,
     .key = "paladin_randel_card",
     .description = core::TrText("PV max augmentés."),
     .stat = SurvivorsStat::kMaxHp,
     .per_level = kPaladinRandelLevels},
    {.card_item_id = kFreezerCardId,
     .key = "freezer_card",
     .description = core::TrText("Récupération : vous regagnez des PV au fil du temps."),
     .stat = SurvivorsStat::kRegenPerMinute,
     .per_level = kFreezerLevels},
    {.card_item_id = kIsisCardId,
     .key = "isis_card",
     .description = core::TrText("Armure augmentée : chaque coup reçu blesse moins."),
     .stat = SurvivorsStat::kArmor,
     .per_level = kIsisLevels},
    {.card_item_id = kRandelCardId,
     .key = "randel_card",
     .description = core::TrText("Chance d'esquive : certains coups le manquent."),
     .stat = SurvivorsStat::kDodgePct,
     .per_level = kRandelLevels},
    {.card_item_id = kGeminiCardId,
     .key = "gemini_s58_card",
     .description = core::TrText(
         "Renvoi : une part des coups qu'on vous porte au contact revient à qui frappe."),
     .stat = SurvivorsStat::kReflectPct,
     .per_level = kGeminiLevels},
}};

// Les cartes du Magicien qui n'ouvrent rien chez lui, le Peco Peco qui le
// monte, puis les siennes, qu'il prête à ses coéquipiers.
constexpr std::array<std::uint16_t, 18> kCrusaderCardPool{
    kSeyrenCardId,         kPupaCardId,     kPaladinRandelCardId, kPoringCardId,
    kFreezerCardId,        kThiefBugCardId, kIsisCardId,          kMasteringCardId,
    kRandelCardId,         kGolemCardId,    kPecoPecoCardId,      kBaphometCardId,
    kSmokieCardId,         kMantisCardId,   kOrcSkeletonCardId,   kNightmareCardId,
    kGoldenThiefBugCardId, kGeminiCardId};
constexpr std::array<std::uint16_t, kCrusaderCardCount> kCrusaderLentCards{
    kSeyrenCardId, kPaladinRandelCardId, kFreezerCardId, kIsisCardId, kRandelCardId, kGeminiCardId};

constexpr ClassRule kCrusader{.class_id = kCrusaderClassId,
                              .key = "crusader",
                              .job_id = kCrusaderJobId,
                              .weapon_item_id = kSwordItemId,
                              .max_hp = kCrusaderMaxHp,
                              .walk_ms_per_cell = kCrusaderWalkMsPerCell,
                              .magnet_units = CellTenths(kCrusaderMagnetTenths),
                              .damage_pct_per_level = kCrusaderDamagePctPerLevel,
                              .damage_pct_cap = kCrusaderDamagePctCap,
                              .weapon_skill_id = kSwordSlashSkillId,
                              .starter_skills = kCrusaderStarterSkills,
                              .skill_pool = kCrusaderSkillPool,
                              .card_pool = kCrusaderCardPool,
                              .evolved_job_id = kCrusaderJobId,
                              .evolved_weapon_item_id = kJavelinItemId,
                              .attack_gesture = true,
                              .mount_card_item_id = kPecoPecoCardId,
                              .mounted_job_id = kCrusaderPecoJobId,
                              .reborn_level = kCrusaderRebornLevel,
                              .reborn_job_id = kPaladinJobId,
                              .reborn_mounted_job_id = kPaladinPecoJobId,
                              .reborn_damage_pct = kCrusaderRebornDamagePct,
                              .final_boss_hp_bonus_pct = kCrusaderFinalBossHpBonusPct,
                              .lent_cards = kCrusaderLentCards,
                              .free_play_only = true,
                              .shield_item_id = kGuardItemId};

}  // namespace

const ClassRule& CrusaderClass() { return kCrusader; }

std::span<const SurvivorsSkillRule> CrusaderSkills() { return kCrusaderSkills; }

std::span<const CardRule> CrusaderCards() { return kCrusaderCards; }

std::span<const EvolutionRule> CrusaderEvolutions() { return kCrusaderEvolutions; }

}  // namespace ro::sim::survivors
