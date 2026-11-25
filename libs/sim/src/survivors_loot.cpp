#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_news.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "survivors_space.h"
#include "survivors_systems.h"
#include "survivors_volley.h"
#include "survivors_weapon.h"

namespace ro::sim::survivors {

// LE BUTIN : les objets au sol que le héros
// ramasse à son contact, et les coffres, qui font monter ce qu'il possède et
// évoluer un skill au plus haut niveau dont il porte la carte. Rien n'y est
// choisi par le joueur : un coffre s'applique seul, et le journal n'en sait
// rien.

namespace {

template <typename Counter>
void CountOne(Counter& counter) noexcept {
  if (counter < std::numeric_limits<Counter>::max()) ++counter;
}

[[nodiscard]] std::uint32_t SaturatedSum(std::uint32_t a, std::int64_t b) noexcept {
  return static_cast<std::uint32_t>(
      std::clamp<std::int64_t>(std::int64_t{a} + b, 0, std::numeric_limits<std::uint32_t>::max()));
}

// Le pas de fin d'un effet de `ms` pris à ce pas : il vaut dès le pas suivant,
// pendant ses pas entiers, et ne raccourcit jamais un effet en cours.
[[nodiscard]] std::uint32_t LastsUntil(std::uint32_t current_until, std::uint32_t step,
                                       std::uint32_t ms) noexcept {
  const std::uint64_t until = std::uint64_t{step} + 1 + StepsOf(ms);
  return std::max(current_until, static_cast<std::uint32_t>(std::min<std::uint64_t>(
                                     until, std::numeric_limits<std::uint32_t>::max())));
}

[[nodiscard]] bool Banished(const SurvivorsField& field, std::uint16_t id) {
  return std::find(field.banished.begin(), field.banished.end(), id) != field.banished.end();
}

[[nodiscard]] bool OwnsSkill(const SurvivorsHero& hero, std::uint16_t skill_id) {
  return std::any_of(hero.skills.begin(), hero.skills.end(),
                     [&](const OwnedSkill& owned) { return owned.skill_id == skill_id; });
}

[[nodiscard]] bool OwnsCard(const SurvivorsHero& hero, std::uint16_t card_item_id) {
  return std::any_of(hero.cards.begin(), hero.cards.end(),
                     [&](const OwnedCard& owned) { return owned.card_item_id == card_item_id; });
}

// Une carte vaut pour toute l'équipe : celle d'un allié complète une évolution.
[[nodiscard]] bool TeamOwnsCard(const SurvivorsField& field, std::uint16_t card_item_id) {
  for (std::size_t index = 0; index < HeroCount(field); ++index) {
    if (OwnsCard(HeroAt(field, index), card_item_id)) return true;
  }
  return false;
}

// Vrai si la réserve de la classe d'un héros de l'équipe contient cette carte.
[[nodiscard]] bool TeamCanHoldCard(const SurvivorsField& field, std::uint16_t card_item_id) {
  for (std::size_t index = 0; index < HeroCount(field); ++index) {
    const ClassRule* hero_class = ClassAt(field, index);
    if (hero_class != nullptr &&
        std::ranges::find(hero_class->card_pool, card_item_id) != hero_class->card_pool.end()) {
      return true;
    }
  }
  return false;
}

// ── Les coffres ────────────────────────────────────────────────────────────

// Vrai si le héros possède `skill_id` à son plus haut niveau.
[[nodiscard]] bool OwnsAtTop(const SurvivorsField& field, std::uint16_t skill_id) {
  const SurvivorsSkillRule* rule = FindSkill(*field.rules, skill_id);
  const auto owned = std::ranges::find(field.hero.skills, skill_id, &OwnedSkill::skill_id);
  return rule != nullptr && owned != field.hero.skills.end() && !rule->levels.empty() &&
         std::size_t{owned->level} == rule->levels.size();
}

// L'évolution que le skill de l'emplacement `slot` peut prendre : skill au
// plus haut niveau, carte possédée à tout niveau — ou, pour une union, second
// skill lui aussi au plus haut niveau —, évolué pas encore possédé. nullptr
// sinon.
[[nodiscard]] const EvolutionRule* DueEvolution(const SurvivorsField& field, std::size_t slot) {
  const SurvivorsRules& rules = *field.rules;
  const OwnedSkill& owned = field.hero.skills[slot];
  const EvolutionRule* evolution = FindEvolutionOf(rules, owned.skill_id);
  if (evolution == nullptr || !OwnsAtTop(field, owned.skill_id)) return nullptr;
  const bool completed = evolution->partner_skill_id != 0
                             ? OwnsAtTop(field, evolution->partner_skill_id)
                             : TeamOwnsCard(field, evolution->card_item_id);
  if (!completed || OwnsSkill(field.hero, evolution->evolved_skill_id) ||
      FindSkill(rules, evolution->evolved_skill_id) == nullptr) {
    return nullptr;
  }
  return evolution;
}

// LIBÈRE L'EMPLACEMENT `slot` : les suivants reculent d'un rang, et ce qui
// nomme un emplacement les suit — tirs et zones, retouches des monstres. Un
// tir ou une zone du skill retiré n'a plus d'emplacement (kMostSkillSlots) :
// il finit sa vie sans se rattacher à un autre skill.
void FreeSkillSlot(SurvivorsField& field, std::size_t slot) {
  field.hero.skills.erase(field.hero.skills.begin() + static_cast<std::ptrdiff_t>(slot));
  const auto follow = [slot](std::uint8_t& named) {
    if (named == slot) {
      named = static_cast<std::uint8_t>(kMostSkillSlots);
    } else if (named > slot && named < kMostSkillSlots) {
      --named;
    }
  };
  for (SurvivorsShot& shot : field.shots) follow(shot.skill_slot);
  for (SurvivorsZone& zone : field.zones) follow(zone.skill_slot);
  for (SurvivorsFoe& foe : field.foes) {
    const auto heros_slots =
        foe.rehit_ready_step.begin() + static_cast<std::ptrdiff_t>(RehitIndex(field.stage, 0));
    const auto heros_end = heros_slots + static_cast<std::ptrdiff_t>(kMostSkillSlots);
    std::shift_left(heros_slots + static_cast<std::ptrdiff_t>(slot), heros_end, 1);
    *(heros_end - 1) = 0;
  }
}

// L'ÉVOLUTION : l'emplacement garde son index et prend l'évolué au niveau 1,
// prêt à tirer dès ce pas, une orbite au début de sa phase ; une union libère
// en plus l'emplacement de son second skill. Rend l'index de l'emplacement
// libéré, ou rien.
std::optional<std::size_t> Evolve(SurvivorsField& field, std::size_t slot,
                                  const EvolutionRule& evolution) {
  OwnedSkill& owned = field.hero.skills[slot];
  const std::uint16_t from_skill_id = owned.skill_id;
  owned = OwnedSkill{.skill_id = evolution.evolved_skill_id,
                     .level = 1,
                     .ready_step = field.step,
                     // Les skills ont déjà tiré à ce pas : sa phase part au suivant.
                     .phase_step = field.step + 1};
  CountOne(field.hero.evolutions);
  CountOne(field.tally.evolutions);
  RaiseWeapon(field);
  if (field.news.evolutions.size() < kMostNewsEvolutions) {
    field.news.evolutions.push_back(
        SurvivorsEvolutionNews{.slot = static_cast<std::uint8_t>(slot),
                               .from_skill_id = from_skill_id,
                               .to_skill_id = owned.skill_id,
                               .hero_index = static_cast<std::uint8_t>(field.stage)});
  } else {
    ++field.news.dropped;
  }
  if (evolution.partner_skill_id == 0) return std::nullopt;
  const auto partner =
      std::ranges::find(field.hero.skills, evolution.partner_skill_id, &OwnedSkill::skill_id);
  if (partner == field.hero.skills.end()) return std::nullopt;
  const auto freed = static_cast<std::size_t>(partner - field.hero.skills.begin());
  FreeSkillSlot(field, freed);
  return freed;
}

// Une montée possible par un coffre : un skill (par son emplacement) ou une
// carte (par son index) possédés, sous leur plus haut niveau.
struct Growth {
  bool card = false;
  std::size_t index = 0;
};

// Les montées possibles, skills par emplacement puis cartes par index ; un Id
// banni ne monte plus.
void GrowthCandidates(const SurvivorsField& field, std::vector<Growth>& candidates) {
  const SurvivorsRules& rules = *field.rules;
  const SurvivorsHero& hero = field.hero;
  candidates.clear();
  for (std::size_t slot = 0; slot < hero.skills.size(); ++slot) {
    const OwnedSkill& owned = hero.skills[slot];
    const SurvivorsSkillRule* rule = FindSkill(rules, owned.skill_id);
    // Le coup de l'arme ne monte qu'à l'évolution.
    if (rule == nullptr || IsWeaponSkill(*rule) || Banished(field, owned.skill_id)) continue;
    if (std::size_t{owned.level} < rule->levels.size()) candidates.push_back({false, slot});
  }
  for (std::size_t index = 0; index < hero.cards.size(); ++index) {
    const OwnedCard& owned = hero.cards[index];
    const CardRule* rule = FindCard(rules, owned.card_item_id);
    if (rule == nullptr || Banished(field, owned.card_item_id)) continue;
    if (std::size_t{owned.level} < rule->per_level.size()) candidates.push_back({true, index});
  }
}

// Un gain de coffre qui n'est pas une évolution : une montée tirée par le flux
// du butin parmi les candidats, au poids `offer_weight_owned` chacun ; sans
// candidat (ou d'un poids nul), des zenys, sans tirage.
[[nodiscard]] SurvivorsChestGain Grow(SurvivorsField& field, std::vector<Growth>& candidates,
                                      std::vector<std::uint32_t>& weights) {
  const SurvivorsRules& rules = *field.rules;
  SurvivorsHero& hero = field.hero;
  GrowthCandidates(field, candidates);
  std::size_t picked = candidates.size();
  if (!candidates.empty()) {
    weights.assign(candidates.size(), rules.tuning.offer_weight_owned);
    picked = field.loot_random.PickWeighted(weights);
  }
  if (picked >= candidates.size()) {
    hero.zeny = SaturatedSum(hero.zeny, rules.tuning.zeny_offer);
    return SurvivorsChestGain{.kind = ChestGainKind::kZeny, .id = 0, .level = 0};
  }
  const Growth growth = candidates[picked];
  if (growth.card) {
    OwnedCard& owned = hero.cards[growth.index];
    ++owned.level;
    return SurvivorsChestGain{
        .kind = ChestGainKind::kCardLevel, .id = owned.card_item_id, .level = owned.level};
  }
  OwnedSkill& owned = hero.skills[growth.index];
  ++owned.level;
  // Une orbite montée de niveau repart au début de sa phase active, au pas
  // suivant : les skills ont déjà tiré à celui-ci.
  const SurvivorsSkillRule* rule = FindSkill(rules, owned.skill_id);
  if (rule != nullptr && rule->archetype == SkillArchetype::kOrbit) {
    owned.phase_step = field.step + 1;
  }
  return SurvivorsChestGain{
      .kind = ChestGainKind::kSkillLevel, .id = owned.skill_id, .level = owned.level};
}

// LE COFFRE : un Below(10000) du flux du butin fixe le nombre de gains —
// `quintuple` sous `quintuple_per_10000 × (100 + chance) / 100`, `triple` sous
// `triple_per_10000 × (100 + chance) / 100`, `single` sinon. Les évolutions
// dues passent en tête, par emplacement croissant, une fois atteint
// `evolution_from_ms` ; chaque gain restant est une montée (Grow). Le coffre
// dont l'objet est celui de `golden_chest` suit cette règle, tout autre celle
// de `chests`.
void OpenChest(SurvivorsField& field, FieldPoint at, std::uint16_t item_id) {
  const SurvivorsRules& rules = *field.rules;
  const ChestRule& chest = rules.golden_chest.item_id != 0 && item_id == rules.golden_chest.item_id
                               ? rules.golden_chest
                               : rules.chests;
  const std::uint32_t draw = field.loot_random.Below(kChestDrawBound);
  const std::int64_t luck_pct = field.hero.stats.Of(SurvivorsStat::kLuckPct);
  std::size_t gains = chest.single;
  if (draw < Scaled(chest.quintuple_per_10000, luck_pct)) {
    gains = chest.quintuple;
  } else if (draw < Scaled(chest.triple_per_10000, luck_pct)) {
    gains = chest.triple;
  }
  gains = std::min(gains, kMostChestGains);

  SurvivorsChestNews news{.at = at};
  const auto push = [&](const SurvivorsChestGain& gain) { news.gains[news.gain_count++] = gain; };
  if (std::uint64_t{field.step} * kSurvivorsStepMs >= chest.evolution_from_ms) {
    ForEachStanding(field, [&] {
      for (std::size_t slot = 0; slot < field.hero.skills.size() && news.gain_count < gains;
           ++slot) {
        const EvolutionRule* evolution = DueEvolution(field, slot);
        if (evolution == nullptr) continue;
        const std::optional<std::size_t> freed = Evolve(field, slot, *evolution);
        push({.kind = ChestGainKind::kEvolution, .id = evolution->evolved_skill_id, .level = 1});
        // Un emplacement libéré avant celui-ci le fait reculer d'un rang.
        if (freed.has_value() && *freed < slot) --slot;
      }
    });
  }
  std::vector<Growth> candidates;
  std::vector<std::uint32_t> weights;
  // En coop, le contenu va à l'équipe : celui qui ouvre d'abord, puis chacun à
  // son tour, à partir de lui.
  const std::size_t opener = field.stage;
  std::size_t turn = 0;
  while (news.gain_count < gains) {
    const std::size_t receiver = (opener + turn++) % HeroCount(field);
    PutOnStage(field, receiver);
    if (receiver != opener && field.hero.down) continue;
    push(Grow(field, candidates, weights));
  }
  PutOnStage(field, opener);

  if (field.allies.empty()) {
    RecomputeStats(field);
  } else {
    SyncTeam(field);
    ForEachHero(field, [&field] { RecomputeStats(field); });
  }
  CountOne(field.tally.chests_opened);
  if (!field.allies.empty()) field.hold_ticks_left = kChestHoldTicks;
  if (field.news.chests.size() < kMostNewsChests) {
    field.news.chests.push_back(news);
  } else {
    ++field.news.dropped;
  }
}

// ── Les objets ─────────────────────────────────────────────────────────────

// HOLY WATER : tout monstre commun tangible (élites comprises) à moins de
// `reach_units` du héros tombe, compté comme un tué, avec sa gemme et son
// coffre ; aucun boss.
void Purify(SurvivorsField& field, std::int32_t reach_units) {
  const std::int64_t reach = reach_units;
  const FieldPoint hero = field.hero.position;
  for (SurvivorsFoe& foe : field.foes) {
    if (!Tangible(field, foe) || IsBoss(*field.rules, foe)) continue;
    if (DistanceSquared(foe.position, hero) < reach * reach) foe.hp = 0;
  }
  BuryFallen(field);
}

// BUBBLE GUM : chaque gemme que l'aimant n'a pas encore saisie l'est.
void SeizeGems(SurvivorsField& field) {
  const std::int32_t pull_start = std::max(field.rules->tuning.gem_pull_start_units, 1);
  for (SurvivorsGem& gem : field.gems) {
    if (gem.pull_units != 0) continue;
    gem.pull_units = pull_start;
    gem.pull_hero = static_cast<std::uint8_t>(field.stage);
  }
}

// L'effet d'un objet ramassé : un coffre s'ouvre ; les autres suivent leur
// règle, et sont sans effet sans elle.
void Apply(SurvivorsField& field, const SurvivorsPickup& pickup) {
  if (pickup.kind == PickupKind::kChest) {
    OpenChest(field, pickup.position, pickup.item_id);
    return;
  }
  if (pickup.kind == PickupKind::kDeadBranch) {
    (void)SummonBranchBoss(field);
    return;
  }
  const PickupRule* rule = FindPickup(*field.rules, pickup.kind);
  if (rule == nullptr) return;
  SurvivorsHero& hero = field.hero;
  switch (pickup.kind) {
    case PickupKind::kMeat:
      hero.hp = static_cast<std::int32_t>(
          std::min<std::int64_t>(hero.max_hp, std::int64_t{hero.hp} + std::max(rule->amount, 0)));
      break;
    case PickupKind::kGold:
      // Les cartes de zeny majorent chaque Gold ramassé.
      hero.zeny =
          SaturatedSum(hero.zeny, ScaledUnits(std::max(rule->amount, 0),
                                              std::max(hero.stats.Of(SurvivorsStat::kZenyPct), 0)));
      break;
    case PickupKind::kManual:
      hero.exp_boost_until_step =
          LastsUntil(hero.exp_boost_until_step, field.step, rule->duration_ms);
      break;
    case PickupKind::kHaste:
      hero.haste_until_step = LastsUntil(hero.haste_until_step, field.step, rule->duration_ms);
      break;
    case PickupKind::kHolyWater:
      Purify(field, rule->reach_units);
      break;
    case PickupKind::kMagnetAll:
      SeizeGems(field);
      break;
    case PickupKind::kBerry:
      hero.hp = hero.max_hp;
      break;
    case PickupKind::kChest:       // ouvert plus haut
    case PickupKind::kDeadBranch:  // invoque plus haut
    case PickupKind::kCard:        // ramassée par GatherPickups, sans effet
      break;
  }
}

// La carte ramassée : au récapitulatif, et une nouvelle sous son plafond.
void TakeCard(SurvivorsField& field, const SurvivorsPickup& card) {
  field.recap.cards_found.push_back(card.item_id);
  if (field.news.cards_found.size() < kMostNewsCards) {
    field.news.cards_found.push_back(
        SurvivorsCardNews{.card_item_id = card.item_id, .at = card.position});
  } else {
    ++field.news.dropped;
  }
}

}  // namespace

void DropCard(SurvivorsField& field, const SurvivorsFoe& foe, const FoeRule& rule,
              CardLanding landing) {
  if (rule.card_item_id == 0) return;
  // Une carte qu'aucune classe de l'équipe ne peut tenir ne tombe pas : ni
  // tirage, ni garantie consommée.
  if (!TeamCanHoldCard(field, rule.card_item_id)) return;
  bool dropped = false;
  if (rule.rank != FoeRank::kCommon &&
      std::find(field.card_guarantees_spent.begin(), field.card_guarantees_spent.end(),
                rule.foe_id) == field.card_guarantees_spent.end()) {
    field.card_guarantees_spent.push_back(rule.foe_id);
    dropped = true;
  } else {
    dropped = field.card_random.Chance(1, field.rules->card_drops.common_odds);
  }
  if (!dropped) return;
  const SurvivorsPickup card{.serial = field.next_card_serial,
                             .kind = PickupKind::kCard,
                             .item_id = rule.card_item_id,
                             .position = foe.position};
  if (field.next_card_serial < std::numeric_limits<std::uint32_t>::max()) {
    ++field.next_card_serial;
  }
  if (field.news.cards_dropped.size() < kMostNewsCards) {
    field.news.cards_dropped.push_back(
        SurvivorsCardNews{.card_item_id = rule.card_item_id, .at = foe.position});
  } else {
    ++field.news.dropped;
  }
  switch (landing) {
    case CardLanding::kGround:
      field.pickups.push_back(card);
      return;
    case CardLanding::kHand:
      TakeCard(field, card);
      return;
  }
}

void GatherPickups(SurvivorsField& field) {
  if (field.rules == nullptr) return;
  const SurvivorsTuning& tuning = field.rules->tuning;
  const FieldPoint hero = field.hero.position;
  BreakPlantsWithin(field, hero, hero, tuning.hero_radius_units);
  if (field.pickups.empty()) return;
  // Retrait stable d'abord, effets ensuite, dans l'ordre de chute : un effet
  // qui fait tomber un coffre (Holy Water) le pose pour le pas suivant.
  const std::int64_t reach = std::int64_t{tuning.hero_radius_units} + tuning.pickup_radius_units;
  std::vector<SurvivorsPickup> taken;
  std::size_t kept = 0;
  for (std::size_t index = 0; index < field.pickups.size(); ++index) {
    const SurvivorsPickup pickup = field.pickups[index];
    if (DistanceSquared(pickup.position, hero) < reach * reach) {
      taken.push_back(pickup);
      continue;
    }
    field.pickups[kept++] = pickup;
  }
  field.pickups.resize(kept);
  for (const SurvivorsPickup& pickup : taken) {
    if (pickup.kind == PickupKind::kCard) {
      TakeCard(field, pickup);
      continue;
    }
    if (field.news.pickups_taken.size() < kMostNewsPickups) {
      field.news.pickups_taken.push_back(
          SurvivorsPickupNews{.kind = pickup.kind,
                              .item_id = pickup.item_id,
                              .at = pickup.position,
                              .hero_index = static_cast<std::uint8_t>(field.stage)});
    } else {
      ++field.news.dropped;
    }
    Apply(field, pickup);
  }
}

}  // namespace ro::sim::survivors
