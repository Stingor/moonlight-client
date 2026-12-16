#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_ground.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "survivors_space.h"
#include "survivors_systems.h"
#include "survivors_volley.h"

namespace ro::sim::survivors {

namespace {

// La marche du héros à ce pas : celle de ses statistiques, ou, sous une Speed
// Potion, celle de sa classe majorée de sa statistique de marche PLUS la
// majoration de l'objet, sommées avant une seule troncature.
[[nodiscard]] std::int32_t UnfrozenPace(const SurvivorsField& field) noexcept {
  const SurvivorsHero& hero = field.hero;
  if (field.step >= hero.haste_until_step || field.hero_class == nullptr) {
    return hero.units_per_step;
  }
  const PickupRule* haste = FindPickup(*field.rules, PickupKind::kHaste);
  if (haste == nullptr) return hero.units_per_step;
  return ScaledUnits(UnitsPerStep(field.hero_class->walk_ms_per_cell),
                     std::int64_t{hero.stats.Of(SurvivorsStat::kWalkPct)} + haste->amount);
}

// La marche du héros, retranchée de son gel tant qu'il dure.
[[nodiscard]] std::int32_t HeroPace(const SurvivorsField& field) noexcept {
  const std::int32_t pace = UnfrozenPace(field);
  const SurvivorsHero& hero = field.hero;
  if (field.step >= hero.frost_until_step) return pace;
  const std::int32_t slow_pct = std::clamp(hero.frost_slow_pct, 0, kMostFrostSlowPct);
  return static_cast<std::int32_t>(std::int64_t{pace} * (kPercent - slow_pct) / kPercent);
}

// Le contact d'un monstre : celui de sa règle, à `touch_pct` % pour une élite,
// puis majoré du rang de Cursed Water du départ.
[[nodiscard]] std::int32_t TouchDamageOf(const SurvivorsField& field, const SurvivorsFoe& foe,
                                         const FoeRule& rule) noexcept {
  std::int32_t touch = rule.touch_damage;
  if (foe.elite) {
    touch = ClampedUnits(std::int64_t{touch} *
                         std::clamp(field.rules->elites.touch_pct, 0, kMostStatBonus) / kPercent);
  }
  const std::uint8_t cursed = field.start.cursed_water;
  if (cursed == 0 || cursed >= field.rules->cursed_water.size()) return touch;
  const std::int32_t raise_pct =
      std::clamp(field.rules->cursed_water[cursed].touch_pct, 0, kMostStatBonus);
  return ClampedUnits(std::int64_t{touch} * (kPercent + raise_pct) / kPercent);
}

// LA RELÈVE : PV à `hp_pct` % des PV max (un au moins), invulnérable dès ce
// pas et pendant `invulnerable_ms`, et l'onde qui écarte du héros, jusqu'à
// `push_units`, chaque monstre tangible plus proche qu'un recul peut déplacer.
void Rise(SurvivorsField& field) {
  const ReviveRule& revive = field.rules->revive;
  SurvivorsHero& hero = field.hero;
  // Un bond que la chute a coupé ne reprend pas au relèvement.
  hero.leap_steps_left = 0;
  hero.hp = static_cast<std::int32_t>(std::clamp<std::int64_t>(
      std::int64_t{hero.max_hp} * std::clamp<std::int64_t>(revive.hp_pct, 0, kPercent) / kPercent,
      1, hero.max_hp));
  const std::uint64_t until = std::uint64_t{field.step} + StepsOf(revive.invulnerable_ms) + 1;
  hero.invulnerable_until_step = static_cast<std::uint32_t>(
      std::min<std::uint64_t>(until, std::numeric_limits<std::uint32_t>::max()));
  const std::int64_t reach = std::max(revive.push_units, 0);
  for (SurvivorsFoe& foe : field.foes) {
    if (!Tangible(field, foe)) continue;
    const std::int64_t distance_squared = DistanceSquared(foe.position, hero.position);
    if (distance_squared >= reach * reach) continue;
    const auto distance =
        static_cast<std::int64_t>(IntegerSqrt(static_cast<std::uint64_t>(distance_squared)));
    (void)ApplyStatus(
        field, foe,
        SurvivorsStatus{.freeze_ms = 0,
                        .knockback_units = static_cast<std::int32_t>(reach - distance),
                        .knock_heading = HeadingAway(hero.position, foe, hero.facing)});
  }
  field.news.revives.push_back(
      SurvivorsReviveNews{.at = hero.position, .lives_left = field.lives_left});
}

void Revive(SurvivorsField& field) {
  --field.lives_left;
  Rise(field);
}

}  // namespace

void RaiseHero(SurvivorsField& field) {
  field.hero.down = false;
  Rise(field);
  TellOrbits(field, CastKind::kOrbitOn);
}

void MoveHero(SurvivorsField& field, SurvivorsInput input) {
  SurvivorsHero& hero = field.hero;
  hero.previous_position = hero.position;
  // LE BOND DE BACK SLIDE l'emporte sur la marche : le héros glisse, regard
  // tenu vers ce qu'il a frappé, et ne reprend la main qu'au bout.
  if (hero.leap_steps_left > 0) {
    --hero.leap_steps_left;
    hero.position = Slide(field.ground, hero.position,
                          TurnVector(hero.leap_heading, Cells(kBackSlideLeapCells) /
                                                            std::int32_t{kBackSlideLeapSteps}));
    return;
  }
  if (input.heading == kNoHeading) return;
  const auto heading = static_cast<std::uint8_t>(input.heading % kHeadingSteps);
  hero.facing = heading;
  hero.position = Slide(field.ground, hero.position, TurnVector(heading, HeroPace(field)));
}

namespace {

// Le coup qui arrive manque le héros en scène : un tirage, pour lui seul et s'il a une
// chance. Un héros sans esquive ne consomme rien.
[[nodiscard]] bool RollDodge(SurvivorsField& field) {
  const std::int32_t chance_pct = field.hero.stats.Of(SurvivorsStat::kDodgePct);
  if (chance_pct <= 0) return false;
  constexpr auto kWholeChance = static_cast<std::uint32_t>(kWholeChancePct);
  return field.combat_random.Chance(std::min(static_cast<std::uint32_t>(chance_pct), kWholeChance),
                                    kWholeChance);
}

// Le coéquipier qui protège le héros en scène, et la part qu'il en prend.
struct Devotion {
  std::size_t hero_index = 0;
  std::int32_t pct = 0;  // nulle : personne ne le protège
};

// LE PROTECTEUR du héros `ward_index` : le premier coéquipier, par index,
// debout, touchable, au-dessus d'un PV, qui tient une dévotion dont la portée
// l'atteint.
[[nodiscard]] Devotion DevotionFor(const SurvivorsField& field, std::size_t ward_index) {
  if (field.allies.empty() || field.rules == nullptr) return {};
  const FieldPoint ward = HeroAt(field, ward_index).position;
  for (std::size_t index = 0; index < HeroCount(field); ++index) {
    if (index == ward_index) continue;
    const SurvivorsHero& guard = HeroAt(field, index);
    if (guard.down || guard.hp <= 1 || field.step < guard.invulnerable_until_step) continue;
    for (const OwnedSkill& owned : guard.skills) {
      const SurvivorsSkillRule* rule = FindSkill(*field.rules, owned.skill_id);
      if (rule == nullptr || rule->archetype != SkillArchetype::kDevotion) continue;
      const SkillLevel* level = LevelOf(*rule, owned);
      if (level == nullptr) continue;
      const std::int64_t reach = level->reach_units;
      if (DistanceSquared(guard.position, ward) <= reach * reach) {
        return {.hero_index = index, .pct = level->devotion_pct};
      }
    }
  }
  return {};
}

// LA DÉVOTION : le protecteur prend sur lui sa part du coup `damage`, avant
// toute armure, au plus ce qui le laisse à un PV ; elle compte comme une
// blessure à son nom. Rend ce qui reste au héros en scène.
[[nodiscard]] std::int32_t Devote(SurvivorsField& field, std::int32_t damage) {
  if (field.allies.empty() || field.rules == nullptr) return damage;
  const Devotion devotion = DevotionFor(field, field.stage);
  if (devotion.pct <= 0) return damage;
  SurvivorsHero& guard = HeroRef(field, devotion.hero_index);
  const auto share = static_cast<std::int32_t>(std::clamp<std::int64_t>(
      std::int64_t{damage} * devotion.pct / kPercent, 0, std::int64_t{guard.hp} - 1));
  if (share == 0) return damage;
  guard.hp -= share;
  field.news.hero_hurt = SaturatedAdd(field.news.hero_hurt, share);
  field.news.hurt_by_hero[devotion.hero_index] =
      SaturatedAdd(field.news.hurt_by_hero[devotion.hero_index], share);
  field.news.devoted_by_hero[devotion.hero_index] =
      SaturatedAdd(field.news.devoted_by_hero[devotion.hero_index], share);
  return damage - share;
}

}  // namespace

bool HurtHero(SurvivorsField& field, std::int32_t damage) {
  SurvivorsHero& hero = field.hero;
  if (hero.down || field.step < hero.invulnerable_until_step) return false;
  // Un coup esquivé n'a pas eu lieu : ni PV, ni réflexe, ni relève, ni son de blessure.
  if (RollDodge(field)) {
    ++field.news.dodged_by_hero[field.stage];
    return false;
  }
  damage = Devote(field, damage);
  const std::int32_t armor = hero.stats.Of(SurvivorsStat::kArmor);
  // En 64 bits : une armure négative ne fait pas déborder la soustraction.
  const std::int32_t taken = static_cast<std::int32_t>(std::clamp<std::int64_t>(
      std::int64_t{damage} - armor, 1, std::numeric_limits<std::int32_t>::max()));
  hero.hp = SaturatedAdd(hero.hp, -std::int64_t{taken});
  field.news.hero_hurt = SaturatedAdd(field.news.hero_hurt, taken);
  field.news.hurt_by_hero[field.stage] = SaturatedAdd(field.news.hurt_by_hero[field.stage], taken);
  if (hero.hp > 0) {
    TriggerReflex(field);
    return false;
  }
  // La partie n'est perdue qu'à la dernière vie : une relève ne compte pas de
  // chute au bilan.
  if (field.lives_left > 0) {
    Revive(field);
    return false;
  }
  hero.hp = 0;
  // En coop, le héros reste à terre ; la partie ne finit qu'avec le dernier.
  if (!field.allies.empty()) {
    hero.down = true;
    field.news.heroes_down.push_back(static_cast<std::uint8_t>(field.stage));
    TellOrbits(field, CastKind::kOrbitOff);
    bool someone_stands = false;
    for (std::size_t index = 0; index < HeroCount(field); ++index) {
      someone_stands = someone_stands || !HeroAt(field, index).down;
    }
    if (someone_stands) return false;
  }
  field.phase = SurvivorsPhase::kOver;
  // Une partie gagnée le reste : la Nuit ne change pas son issue.
  if (!field.night.open) field.tally.outcome = SurvivorsOutcome::kFell;
  return true;
}

namespace {

// Le monstre que la riposte de gel saisit reste figé ce temps.
constexpr std::uint32_t kRiposteFreezeMs = 1500;

// LA RIPOSTE DE GEL : le monstre qui touche le héros gèle, par un Chance du flux
// du combat, tiré pour un héros qui en a une chance et pour lui seul.
void Riposte(SurvivorsField& field, SurvivorsFoe& foe) {
  const std::int32_t chance_pct = field.hero.stats.Of(SurvivorsStat::kFreezeRiposteChancePct);
  if (chance_pct <= 0) return;
  constexpr auto kWholeChance = static_cast<std::uint32_t>(kWholeChancePct);
  if (!field.combat_random.Chance(std::min(static_cast<std::uint32_t>(chance_pct), kWholeChance),
                                  kWholeChance)) {
    return;
  }
  static_cast<void>(ApplyStatus(field, foe, SurvivorsStatus{.freeze_ms = kRiposteFreezeMs}));
}

// La posture de renvoi tenue par le héros en scène : la première de ses
// skills qui majore le renvoi, active à ce pas ; nullptr sans elle.
[[nodiscard]] const OwnedSkill* ReflectStance(const SurvivorsField& field) {
  for (const OwnedSkill& owned : field.hero.skills) {
    const SurvivorsSkillRule* rule = FindSkill(*field.rules, owned.skill_id);
    if (rule != nullptr && rule->archetype == SkillArchetype::kStance &&
        rule->stance_stat == SurvivorsStat::kReflectPct && field.step < owned.stance_until_step) {
      return &owned;
    }
  }
  return nullptr;
}

// LE RENVOI : le monstre dont le coup `blow`, avant l'armure, vient de blesser
// le héros au contact en reçoit `kReflectPct` %, à la force
// kReflectStrengthPct, au moins un, de l'élément Neutre, compté au héros. Une
// posture de renvoi dont le niveau porte une aire l'éclabousse en plus autour
// du monstre. Sans renvoi, ou sans blessure (esquive, invulnérabilité), rien.
void Reflect(SurvivorsField& field, SurvivorsFoe& foe, std::int32_t blow, bool landed) {
  const std::int32_t pct =
      std::clamp(field.hero.stats.Of(SurvivorsStat::kReflectPct), 0, kWholeChancePct);
  if (pct == 0 || !landed || blow <= 0 || foe.hp <= 0) return;
  const auto amount = static_cast<std::int32_t>(std::clamp<std::int64_t>(
      std::int64_t{blow} * pct / kWholeChancePct * kReflectStrengthPct / kWholeChancePct, 1,
      std::numeric_limits<std::int32_t>::max()));
  const OwnedSkill* stance = ReflectStance(field);
  const std::uint16_t skill_id = stance != nullptr ? stance->skill_id : std::uint16_t{0};
  const FieldPoint at = foe.position;
  const std::uint32_t serial = foe.serial;
  const std::size_t hits_before = field.news.hits.size();
  HurtFoe(field, foe, SurvivorsDamage{.amount = amount}, skill_id);
  if (field.news.hits.size() > hits_before) field.news.hits.back().reflected = true;
  if (stance == nullptr) return;
  const SurvivorsSkillRule* rule = FindSkill(*field.rules, stance->skill_id);
  const SkillLevel* level = rule != nullptr ? LevelOf(*rule, *stance) : nullptr;
  if (level == nullptr || level->area_radius_units <= 0 || level->splash_pct <= 0) return;
  SplashAround(field, SurvivorsSplash{.center = at,
                                      .spared_serial = serial,
                                      .damage = amount,
                                      .radius_units = level->area_radius_units,
                                      .splash_pct = level->splash_pct,
                                      .skill_id = stance->skill_id,
                                      .element = SurvivorsElement::kNeutral});
}

}  // namespace

void TouchHero(SurvivorsField& field) {
  const SurvivorsRules& rules = *field.rules;
  const SurvivorsHero& hero = field.hero;
  for (SurvivorsFoe& foe : field.foes) {
    // Défense seulement : BuryFoes, qui passe avant dans le pas, a déjà retiré
    // tout monstre à PV nuls. C'est cet ordre qui empêche un monstre tué ce pas
    // de frapper.
    if (foe.hp <= 0 || foe.touch_ready_step > field.step) continue;
    // Un monstre gelé, étourdi ou caché ne touche pas.
    if (Frozen(field, foe) || Stunned(field, foe) || Hidden(field, foe)) continue;
    const FoeRule* rule = FoeRuleOf(rules, foe);
    // Un monstre sans dégâts de contact ne blesse pas : le minimum d'un PV ne
    // vaut que pour un contact que l'armure absorbe.
    if (rule == nullptr || rule->touch_damage <= 0) continue;
    const std::int64_t reach = std::int64_t{rules.tuning.hero_radius_units} +
                               FoeRadius(rules, foe) + rules.tuning.touch_reach_units;
    if (DistanceSquared(foe.position, hero.position) >= reach * reach) continue;
    foe.touch_ready_step = field.step + StepsOf(rule->touch_interval_ms);
    std::int32_t touch = TouchDamageOf(field, foe, *rule);
    if (rule->rank != FoeRank::kBoss) touch = NightDamage(field, touch);
    Riposte(field, foe);
    const std::int32_t hurt_before = field.news.hurt_by_hero[field.stage];
    const bool fell = HurtHero(field, touch);
    Reflect(field, foe, touch, field.news.hurt_by_hero[field.stage] != hurt_before);
    if (fell || field.hero.down) return;
  }
}

void Regenerate(SurvivorsField& field) {
  SurvivorsHero& hero = field.hero;
  const std::int32_t per_minute = hero.stats.Of(SurvivorsStat::kRegenPerMinute);
  if (per_minute <= 0) return;
  // Les PV par minute s'accumulent pas à pas ; un PV naît chaque fois que la
  // réserve atteint le nombre de pas d'une minute, perdu si le héros est plein.
  hero.regen_carry += static_cast<std::uint32_t>(per_minute);
  const std::uint32_t gained = hero.regen_carry / kStepsPerMinute;
  hero.regen_carry %= kStepsPerMinute;
  if (gained == 0 || hero.hp >= hero.max_hp) return;
  hero.hp = static_cast<std::int32_t>(
      std::min<std::int64_t>(hero.max_hp, std::int64_t{hero.hp} + gained));
}

}  // namespace ro::sim::survivors

namespace ro::sim {

std::optional<std::size_t> DevotionGuardOf(const SurvivorsField& field, std::size_t ward_index) {
  if (ward_index >= HeroCount(field) || HeroAt(field, ward_index).down) return std::nullopt;
  const survivors::Devotion devotion = survivors::DevotionFor(field, ward_index);
  if (devotion.pct <= 0) return std::nullopt;
  return devotion.hero_index;
}

}  // namespace ro::sim
