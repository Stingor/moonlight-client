#include "ro/sim/survivors_bot.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_ground.h"
#include "ro/sim/survivors_play.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "survivors_space.h"
#include "survivors_volley.h"

namespace ro::sim {

namespace {

using survivors::FoeRadius;
using survivors::Frozen;
using survivors::Hidden;
using survivors::InsideSpawnFrame;
using survivors::kPercent;
using survivors::LargestFoeRadius;
using survivors::SegmentDistanceSquared;
using survivors::Stunned;

// Seize caps candidats : un sur quatre.
constexpr std::uint8_t kCandidateStride = 4;
// La fuite d'un monstre : (portée de menace − distance) × contact / 16.
constexpr std::int64_t kFleeDivisor = 16;
// Un monstre caché ou gelé ne compte que pour la moitié de sa fuite.
constexpr std::int64_t kHarmlessDivisor = 2;
// L'orbite : la moitié de la fuite, tournée d'un quart de tour.
constexpr std::int64_t kOrbitDivisor = 2;
// Le désir d'un but : un vecteur de cette longueur vers lui (robot).
constexpr std::int32_t kDesireUnits = Cells(8);
// Les points sondés devant le héros, à une et deux cases.
constexpr std::int32_t kNearProbeUnits = Cells(1);
constexpr std::int32_t kFarProbeUnits = Cells(2);
// Un tir de monstre en vol se suit sur au plus une seconde de sa course.
constexpr std::uint32_t kShotLookaheadSteps = kStepsPerSecond;
// La pénalité d'un cap menacé : plus que toute note qu'une somme de 400
// monstres, de contact et de portée validés, peut donner.
constexpr std::int64_t kThreatPenalty = std::int64_t{1} << 52U;
// Les tampons du robot, réservés à la construction : de quoi tenir la horde
// la plus nombreuse du catalogue sans réallouer.
constexpr std::size_t kReservedFoes = 512;
// Les gemmes ou plantes dont le robot éprouve le segment, à chaque pas.
constexpr std::uint32_t kMostGemTries = 8;

// Rangs de la table de priorité des offres, du meilleur au pire.
enum class OfferTier : std::uint8_t {
  kEvolutionCard,  // la carte qui complète l'évolution d'un skill possédé
  kAreaSkill,      // un sort de zone neuf, tant qu'il en manque (`area_skills_wanted`)
  kEvolvingSkill,  // la montée d'un skill qui a une évolution
  kFreshSkill,     // un skill neuf, tant qu'un emplacement reste
  kCard,           // une carte neuve ou montée
  kOtherSkill,     // la montée d'un autre skill
  kWanted,         // le soin sous le seuil, sinon les zénys
  kUnwanted,       // l'autre des deux, et tout ce que le robot ne prend pas
};

struct Push {
  std::int64_t x = 0;
  std::int64_t y = 0;
  void Add(FieldPoint vector) noexcept {
    x += vector.x;
    y += vector.y;
  }
};

[[nodiscard]] std::int32_t ToUnits(std::int64_t units) noexcept {
  return static_cast<std::int32_t>(std::clamp<std::int64_t>(
      units, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
}

[[nodiscard]] std::int64_t Distance(FieldPoint a, FieldPoint b) noexcept {
  return IntegerSqrt(static_cast<std::uint64_t>(DistanceSquared(a, b)));
}

// `point` à moins de `radius` (inclus) de `center`.
[[nodiscard]] bool Within(FieldPoint point, FieldPoint center, std::int64_t radius) noexcept {
  return DistanceSquared(point, center) <= radius * radius;
}

// Le contact d'un monstre, au moins 1 : un monstre sans contact gêne encore
// le passage. Celui d'une élite est majoré comme dans la partie.
[[nodiscard]] std::int64_t ContactOf(const SurvivorsRules& rules, const SurvivorsFoe& foe) {
  const FoeRule* rule = survivors::FoeRuleOf(rules, foe);
  std::int64_t contact = rule != nullptr ? rule->touch_damage : 0;
  if (foe.elite)
    contact = contact * std::clamp(rules.elites.touch_pct, 0, kMostStatBonus) / kPercent;
  return std::max<std::int64_t>(contact, 1);
}

// Le point `units` devant le héros au cap `heading`, saturé dans l'int32.
[[nodiscard]] FieldPoint Ahead(FieldPoint hero, std::uint8_t heading, std::int32_t units) noexcept {
  const FieldPoint step = TurnVector(heading, units);
  return {ToUnits(std::int64_t{hero.x} + step.x), ToUnits(std::int64_t{hero.y} + step.y)};
}

[[nodiscard]] bool PassableAt(const SurvivorsGround& ground, FieldPoint point) noexcept {
  return ground.Passable(CellOf(point.x), CellOf(point.y));
}

// UNE DEAD BRANCH SOUS `point` : le héros qui s'y tiendrait la ramasserait.
[[nodiscard]] bool OnBranch(const SurvivorsField& field, FieldPoint point) {
  const std::int64_t reach =
      std::int64_t{field.rules->tuning.hero_radius_units} + field.rules->tuning.pickup_radius_units;
  return std::ranges::any_of(field.pickups, [&](const SurvivorsPickup& pickup) {
    return pickup.kind == PickupKind::kDeadBranch && Within(point, pickup.position, reach);
  });
}

// UNE MENACE ANNONCÉE sous `point` : un séisme ou une flaque qui n'est pas
// éteinte, l'acte annoncé d'un monstre (charge, bond, tir : le segment de son
// corps à son but), ou un tir en vol sur sa course de la seconde qui vient.
// Chaque aire est élargie du rayon du héros.
[[nodiscard]] bool Threatened(const SurvivorsField& field, FieldPoint point) {
  const std::int64_t hero_radius = field.rules->tuning.hero_radius_units;
  for (const SurvivorsHazard& hazard : field.hazards) {
    if (hazard.until_step <= field.step) continue;
    if (Within(point, hazard.center, hazard.radius_units + hero_radius)) return true;
  }
  for (const SurvivorsFoe& foe : field.foes) {
    if (foe.hp <= 0 || foe.telegraph_until_step <= field.step) continue;
    const std::int64_t reach = FoeRadius(*field.rules, foe) + hero_radius;
    if (SegmentDistanceSquared(point, foe.position, foe.act_target) <= reach * reach) return true;
  }
  for (const SurvivorsFoeShot& shot : field.foe_shots) {
    if (shot.expires_step <= field.step) continue;
    const std::int64_t steps = std::min(shot.expires_step - field.step, kShotLookaheadSteps);
    const FieldPoint end{ToUnits(shot.position.x + std::int64_t{shot.velocity.x} * steps),
                         ToUnits(shot.position.y + std::int64_t{shot.velocity.y} * steps)};
    const std::int64_t reach = std::int64_t{shot.radius_units} + hero_radius;
    if (SegmentDistanceSquared(point, shot.position, end) <= reach * reach) return true;
  }
  return false;
}

// Le retour au centre : sur chaque axe, ce qui manque à la marge d'un bord.
[[nodiscard]] Push EdgePull(const SurvivorsField& field, std::int32_t margin) {
  Push pull;
  const FieldPoint hero = field.hero.position;
  const std::int64_t width = Cells(field.ground.width());
  const std::int64_t height = Cells(field.ground.height());
  pull.x += std::max<std::int64_t>(margin - std::int64_t{hero.x}, 0);
  pull.x -= std::max<std::int64_t>(margin - (width - hero.x), 0);
  pull.y += std::max<std::int64_t>(margin - std::int64_t{hero.y}, 0);
  pull.y -= std::max<std::int64_t>(margin - (height - hero.y), 0);
  return pull;
}

// Le retour au groupe : vers le coéquipier debout le plus proche, le premier
// par index à égalité, de ce qui dépasse `radius`. Rien seul, ni sans rayon.
[[nodiscard]] Push GroupPull(const SurvivorsField& field, std::int32_t radius) {
  Push pull;
  if (radius <= 0 || field.allies.empty()) return pull;
  const FieldPoint hero = field.hero.position;
  std::optional<FieldPoint> nearest;
  std::int64_t nearest_squared = std::numeric_limits<std::int64_t>::max();
  for (std::size_t index = 0; index < HeroCount(field); ++index) {
    if (index == field.stage) continue;
    const SurvivorsHero& mate = HeroAt(field, index);
    if (mate.down) continue;
    const std::int64_t squared = DistanceSquared(mate.position, hero);
    if (squared < nearest_squared) {
      nearest_squared = squared;
      nearest = mate.position;
    }
  }
  if (!nearest) return pull;
  const std::int64_t beyond = Distance(*nearest, hero) - radius;
  if (beyond > 0) pull.Add(Toward(hero, *nearest, ToUnits(beyond)));
  return pull;
}

// Vrai si aucun monstre de `near_foes` ne se tient sur le segment de `from`
// à `to`, élargi de son rayon et de celui du héros.
[[nodiscard]] bool ClearPath(const SurvivorsField& field, std::span<const std::uint32_t> near_foes,
                             FieldPoint from, FieldPoint to) {
  const std::int64_t hero_radius = field.rules->tuning.hero_radius_units;
  for (const std::uint32_t index : near_foes) {
    const SurvivorsFoe& foe = field.foes[index];
    const std::int64_t reach = FoeRadius(*field.rules, foe) + hero_radius;
    if (SegmentDistanceSquared(foe.position, from, to) <= reach * reach) return false;
  }
  return true;
}

// LA GEMME OU LA PLANTE À ALLER CHERCHER : la plus proche à moins de `reach`
// dont le segment est libre, les gemmes avant les plantes et chacune dans son
// ordre à égalité. Les candidates s'éprouvent de la plus proche à la plus
// lointaine, au plus kMostGemTries : au-delà, le robot n'en cherche pas.
[[nodiscard]] std::optional<FieldPoint> NearestClearGem(const SurvivorsField& field,
                                                        std::span<const std::uint32_t> near_foes,
                                                        std::int64_t reach) {
  const FieldPoint hero = field.hero.position;
  const std::int64_t reach_squared = reach * reach;
  const std::size_t candidates = field.gems.size() + field.plants.size();
  const auto position_of = [&field](std::size_t sequence) {
    return sequence < field.gems.size() ? field.gems[sequence].position
                                        : field.plants[sequence - field.gems.size()].position;
  };
  // La dernière candidate écartée : (distance au carré, rang dans la suite).
  std::int64_t last_distance = -1;
  std::size_t last_sequence = 0;
  for (std::uint32_t attempt = 0; attempt < kMostGemTries; ++attempt) {
    std::optional<std::size_t> chosen;
    std::int64_t chosen_distance = 0;
    for (std::size_t sequence = 0; sequence < candidates; ++sequence) {
      const std::int64_t distance = DistanceSquared(position_of(sequence), hero);
      if (distance > reach_squared) continue;
      const bool after_last =
          distance > last_distance || (distance == last_distance && sequence > last_sequence);
      if (!after_last) continue;
      if (!chosen || distance < chosen_distance) {
        chosen = sequence;
        chosen_distance = distance;
      }
    }
    if (!chosen) return std::nullopt;
    const FieldPoint target = position_of(*chosen);
    if (ClearPath(field, near_foes, hero, target)) return target;
    last_distance = chosen_distance;
    last_sequence = *chosen;
  }
  return std::nullopt;
}

// Le plus proche objet au sol visible (dans le cadre d'apparition) de sorte
// `kind`, ou de toute sorte sans `kind` ; le premier tombé à égalité. Une
// carte au sol n'est jamais visée : elle ne sert pas la partie, et le robot
// joue la même partie qu'elle tombe ou non. Une Dead Branch ne l'est que
// `branch_wanted`.
[[nodiscard]] const SurvivorsPickup* NearestPickup(const SurvivorsField& field,
                                                   const PickupKind* kind, bool branch_wanted) {
  const SurvivorsPickup* chosen = nullptr;
  std::int64_t nearest = std::numeric_limits<std::int64_t>::max();
  for (const SurvivorsPickup& pickup : field.pickups) {
    if (pickup.kind == PickupKind::kCard) continue;
    if (pickup.kind == PickupKind::kDeadBranch && !branch_wanted) continue;
    if (kind != nullptr && pickup.kind != *kind) continue;
    if (!InsideSpawnFrame(field.rules->spawn_frame, field.hero.position, pickup.position)) continue;
    const std::int64_t distance = DistanceSquared(pickup.position, field.hero.position);
    if (distance < nearest) {
      nearest = distance;
      chosen = &pickup;
    }
  }
  return chosen;
}

// La plus proche plante visible (dans le cadre d'apparition), la première
// posée à égalité, quand les plantes naissent au fil des tués : rare et à
// l'écran, elle se va chercher comme un objet. Posées par blocs, elles
// abondent, et seules celles à portée de gemme se ramassent en passant.
[[nodiscard]] const SurvivorsPlant* NearestVisiblePlant(const SurvivorsField& field) {
  if (field.rules->tuning.plant_kills_per_minute == 0) return nullptr;
  const SurvivorsPlant* chosen = nullptr;
  std::int64_t nearest = std::numeric_limits<std::int64_t>::max();
  for (const SurvivorsPlant& plant : field.plants) {
    if (!InsideSpawnFrame(field.rules->spawn_frame, field.hero.position, plant.position)) continue;
    const std::int64_t distance = DistanceSquared(plant.position, field.hero.position);
    if (distance < nearest) {
      nearest = distance;
      chosen = &plant;
    }
  }
  return chosen;
}

[[nodiscard]] bool BelowPct(const SurvivorsHero& hero, std::int32_t pct) noexcept {
  return std::int64_t{hero.hp} * kPercent < std::int64_t{pct} * hero.max_hp;
}

// La place de `id` dans `order` ; la taille de `order` pour un Id absent.
[[nodiscard]] std::size_t RankIn(std::span<const std::uint16_t> order, std::uint16_t id) noexcept {
  const auto found = std::find(order.begin(), order.end(), id);
  return static_cast<std::size_t>(found - order.begin());
}

[[nodiscard]] const OwnedSkill* OwnedSkillOf(const SurvivorsHero& hero, std::uint16_t skill_id) {
  for (const OwnedSkill& owned : hero.skills) {
    if (owned.skill_id == skill_id) return &owned;
  }
  return nullptr;
}

// Vrai si `card_item_id` complète l'évolution d'un skill que le héros possède.
[[nodiscard]] bool CompletesEvolution(const SurvivorsField& field, std::uint16_t card_item_id) {
  for (const OwnedSkill& owned : field.hero.skills) {
    const EvolutionRule* evolution = FindEvolutionOf(*field.rules, owned.skill_id);
    if (evolution != nullptr && evolution->card_item_id == card_item_id) return true;
  }
  return false;
}

// Le classement d'une offre : son rang, puis une clé dans le rang (plus
// petite, meilleure).
struct OfferRank {
  OfferTier tier = OfferTier::kUnwanted;
  std::size_t key = 0;
  [[nodiscard]] bool operator<(const OfferRank& other) const noexcept {
    if (tier != other.tier) return tier < other.tier;
    return key < other.key;
  }
};

}  // namespace

SurvivorsBot::SurvivorsBot(const SurvivorsBotProfile& profile) : profile_(profile) {
  near_foes_.reserve(kReservedFoes);
}

SurvivorsInput SurvivorsBot::Steer(const SurvivorsField& field) {
  if (field.rules == nullptr) return SurvivorsInput{};
  const SurvivorsRules& rules = *field.rules;
  const FieldPoint hero = field.hero.position;
  const bool retreating =
      profile_.retreat_below_pct > 0 && BelowPct(field.hero, profile_.retreat_below_pct);
  const std::int64_t threat =
      std::max(retreating ? profile_.retreat_radius_units : profile_.threat_radius_units, 0);
  const std::int64_t panic = std::max(profile_.panic_radius_units, 0);
  const std::int64_t reach = std::max(profile_.gem_reach_units, 0);
  // Un monstre peut croiser le segment d'une gemme s'il est à moins de sa
  // portée, plus son rayon et celui du héros.
  const std::int64_t crossing =
      reach + LargestFoeRadius(rules) + std::int64_t{rules.tuning.hero_radius_units};

  // LA FUITE, et les monstres proches.
  Push flee;
  bool panicked = false;
  near_foes_.clear();
  for (std::size_t index = 0; index < field.foes.size(); ++index) {
    const SurvivorsFoe& foe = field.foes[index];
    if (foe.hp <= 0) continue;
    const std::int64_t distance_squared = DistanceSquared(foe.position, hero);
    if (distance_squared <= crossing * crossing) {
      near_foes_.push_back(static_cast<std::uint32_t>(index));
    }
    if (distance_squared < panic * panic) panicked = true;
    if (distance_squared >= threat * threat) continue;
    const std::int64_t distance = Distance(foe.position, hero);
    std::int64_t length = (threat - distance) * ContactOf(rules, foe) / kFleeDivisor;
    if (Hidden(field, foe) || Frozen(field, foe) || Stunned(field, foe)) length /= kHarmlessDivisor;
    flee.Add(Toward(foe.position, hero, ToUnits(length)));
  }

  // LES BORDS.
  Push sum = flee;
  const Push edge = EdgePull(field, profile_.edge_margin_units);
  sum.x += edge.x;
  sum.y += edge.y;

  // LE GROUPE.
  const Push group = GroupPull(field, profile_.group_radius_units);
  sum.x += group.x;
  sum.y += group.y;

  // LE DÉSIR, sans monstre à portée de panique : le coffre visible, la
  // Meat sous le seuil, l'objet visible le plus proche, la plante visible la
  // plus proche, puis la gemme ou la plante la plus proche à portée dont le
  // segment ne croise aucun monstre.
  // Le pari de la Dead Branch, pris au-dessus d'un seuil de PV ; en deçà, il
  // l'évite comme une menace.
  const bool branch_wanted =
      profile_.branch_above_pct > 0 && !BelowPct(field.hero, profile_.branch_above_pct);
  std::optional<FieldPoint> goal;
  if (!panicked) {
    constexpr PickupKind kChest = PickupKind::kChest;
    constexpr PickupKind kMeat = PickupKind::kMeat;
    const SurvivorsPickup* wanted = NearestPickup(field, &kChest, false);
    if (wanted == nullptr && BelowPct(field.hero, profile_.heal_below_pct)) {
      wanted = NearestPickup(field, &kMeat, false);
    }
    if (wanted == nullptr) wanted = NearestPickup(field, nullptr, branch_wanted);
    const SurvivorsPlant* plant = wanted == nullptr ? NearestVisiblePlant(field) : nullptr;
    if (wanted != nullptr) {
      goal = wanted->position;
    } else if (plant != nullptr) {
      goal = plant->position;
    } else {
      goal = NearestClearGem(field, near_foes_, reach);
    }
  }
  if (goal) {
    sum.Add(Toward(hero, *goal, kDesireUnits));
  } else {
    // L'ORBITE : un quart de tour de la fuite, dans le sens que donne la
    // parité de la minute.
    const bool clockwise = (field.step / kStepsPerMinute) % 2 != 0;
    const std::int64_t turned_x = (clockwise ? flee.y : -flee.y) / kOrbitDivisor;
    const std::int64_t turned_y = (clockwise ? -flee.x : flee.x) / kOrbitDivisor;
    sum.x += turned_x;
    sum.y += turned_y;
  }

  // LES CAPS : murés, menacés, notés.
  std::array<bool, kHeadingSteps> barred{};
  std::array<bool, kHeadingSteps> menaced{};
  std::uint8_t best = kNoHeading;
  std::int64_t best_score = 0;
  for (std::uint8_t heading = 0; heading < kHeadingSteps; heading += kCandidateStride) {
    const FieldPoint near = Ahead(hero, heading, kNearProbeUnits);
    const FieldPoint far = Ahead(hero, heading, kFarProbeUnits);
    barred[heading] = !PassableAt(field.ground, near) || !PassableAt(field.ground, far);
    if (barred[heading]) continue;
    menaced[heading] = Threatened(field, far) ||
                       (!branch_wanted && (OnBranch(field, near) || OnBranch(field, far)));
    const FieldPoint unit = TurnVector(heading, kSubunitsPerCell);
    std::int64_t score = sum.x * unit.x + sum.y * unit.y;
    if (menaced[heading]) score -= kThreatPenalty;
    if (best == kNoHeading || score > best_score) {
      best = heading;
      best_score = score;
    }
  }
  // Rien ne pousse et le héros ne se tient dans aucune menace : il reste.
  if (best != kNoHeading && sum.x == 0 && sum.y == 0 && !Threatened(field, hero)) {
    best = kNoHeading;
  }

  // L'HYSTÉRÉSIS : le cap tenu, ni muré ni menacé, reste `steady_steps` pas.
  const bool held_sound = held_heading_ != kNoHeading && held_heading_ < kHeadingSteps &&
                          !barred[held_heading_] && !menaced[held_heading_];
  if (held_sound && field.step - held_since_step_ < profile_.steady_steps) {
    return SurvivorsInput{.heading = held_heading_};
  }
  if (best != held_heading_) {
    held_heading_ = best;
    held_since_step_ = field.step;
  }
  return SurvivorsInput{.heading = held_heading_};
}

SurvivorsAnswer SurvivorsBot::Choose(const SurvivorsField& field) const {
  SurvivorsAnswer answer{.kind = AnswerKind::kPick, .offer_index = 0};
  if (field.rules == nullptr || field.phase != SurvivorsPhase::kChoosing) return answer;
  const SurvivorsRules& rules = *field.rules;
  const bool hurt = BelowPct(field.hero, profile_.heal_below_pct);
  const bool slot_free = field.hero.skills.size() < rules.caps.skill_slots;
  // Un sort de zone tenu, de base ou évolué.
  const auto area = [&](std::uint16_t skill_id) {
    if (std::ranges::find(profile_.area_skills, skill_id) != profile_.area_skills.end()) {
      return true;
    }
    const EvolutionRule* evolution = FindEvolutionTo(rules, skill_id);
    return evolution != nullptr && std::ranges::find(profile_.area_skills, evolution->skill_id) !=
                                       profile_.area_skills.end();
  };
  const auto areas_held = static_cast<std::size_t>(std::ranges::count_if(
      field.hero.skills, [&](const OwnedSkill& owned) { return area(owned.skill_id); }));
  const bool wants_area = areas_held < profile_.area_skills_wanted;
  const ClassRule* hero_class = field.hero_class;
  const auto starter = [&](std::uint16_t skill_id) {
    return hero_class != nullptr && std::ranges::find(hero_class->starter_skills, skill_id) !=
                                        hero_class->starter_skills.end();
  };
  OfferRank best;
  for (std::size_t index = 0; index < field.offers.size(); ++index) {
    const SurvivorsOffer& offer = field.offers[index];
    // Un robot juge pour le héros qu'il voit en scène : l'offre d'un autre passe
    // après.
    if (offer.hero_index != field.stage) continue;
    OfferRank rank;
    switch (offer.kind) {
      case OfferKind::kNewCard:
      case OfferKind::kCardLevel:
        rank = {OfferTier::kCard, RankIn(profile_.card_order, offer.id)};
        if (offer.kind == OfferKind::kNewCard && CompletesEvolution(field, offer.id)) {
          rank = {OfferTier::kEvolutionCard, 0};
        }
        break;
      case OfferKind::kSkillLevel: {
        // Sans ses sorts de zone, un skill de départ assez monté attend.
        const bool held_back = wants_area && starter(offer.id) &&
                               offer.next_level > profile_.starter_level_before_area;
        if (held_back || FindEvolutionOf(rules, offer.id) == nullptr) {
          rank = {OfferTier::kOtherSkill, 0};
          break;
        }
        // Le plus avancé d'abord : le plus haut niveau atteint passe devant.
        const OwnedSkill* owned = OwnedSkillOf(field.hero, offer.id);
        const std::size_t level = owned != nullptr ? owned->level : 0;
        rank = {OfferTier::kEvolvingSkill, kMostSkillLevels - std::min(level, kMostSkillLevels)};
        break;
      }
      case OfferKind::kNewSkill:
        if (slot_free) {
          const OfferTier tier =
              wants_area && area(offer.id) ? OfferTier::kAreaSkill : OfferTier::kFreshSkill;
          rank = {tier, RankIn(profile_.skill_order, offer.id)};
        }
        break;
      case OfferKind::kHeal:
        rank = {hurt ? OfferTier::kWanted : OfferTier::kUnwanted, 0};
        break;
      case OfferKind::kZeny:
        rank = {hurt ? OfferTier::kUnwanted : OfferTier::kWanted, 0};
        break;
    }
    if (index == 0 || rank < best) {
      best = rank;
      answer.offer_index = static_cast<std::uint8_t>(index);
    }
  }
  return answer;
}

// LES CARTES DU COUP DE L'ARME (Mantis, Orc Skeleton, Nightmare), Smokie et le
// Golden Thief Bug, que
// toutes les classes tirent, ferment chaque ordre de cartes : le robot garde ses
// préférences, et ne les prend qu'en dernier.

// Le pari de la Dead Branch, que chaque classe prend à ces PV en % ou au-dessus.
constexpr std::int32_t kBotBranchAbovePct = 80;

const SurvivorsBotProfile& MageBotProfile() {
  // Les skills et les cartes dans l'ordre de préférence du Magicien (robot).
  static constexpr std::array<std::uint16_t, 13> kSkillOrder{19, 13, 10, 11, 18, 15, 14,
                                                             20, 90, 21, 86, 17, 87};
  static constexpr std::array<std::uint16_t, 17> kCardOrder{4019, 4072, 4003, 4197, 4009, 4022,
                                                            4266, 4179, 4183, 4147, 4016, 4001,
                                                            4079, 4085, 4127, 4044, 4128};
  // Ses sorts de zone — Napalm Beat, Fire Wall, Thunderstorm, Fire Ball — : il
  // en veut deux avant de monter un bolt au-delà du niveau 3, qui ne frappe
  // qu'une cible.
  static constexpr std::array<std::uint16_t, 4> kAreaSkills{11, 18, 21, 17};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(8),
                                            .panic_radius_units = Cells(3),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .area_skills = kAreaSkills,
                                            .area_skills_wanted = 2,
                                            .starter_level_before_area = 3,
                                            .branch_above_pct = kBotBranchAbovePct};
  return kProfile;
}

const SurvivorsBotProfile& KnightBotProfile() {
  // Les coups qui portent quand il fuit d'abord ; les cônes, qui ne frappent
  // que devant lui, à la fin, sauf Brandish Spear, qui fait son union avec
  // Bowling Bash. Two-Hand Quicken entre à la place que cette union libère.
  static constexpr std::array<std::uint16_t, 9> kSkillOrder{5, 7, 62, 56, 57, 8, 60, 59, 58};
  // Les cartes qui ouvrent les évolutions de ces skills d'abord : les
  // emplacements sont comptés, et une carte prise tard n'y trouverait plus de
  // place.
  static constexpr std::array<std::uint16_t, 17> kCardOrder{4072, 4019, 4179, 4003, 4183, 4031,
                                                            4022, 4266, 4197, 4147, 4016, 4001,
                                                            4079, 4085, 4127, 4044, 4128};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(3),
                                            .panic_radius_units = CellTenths(15),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .branch_above_pct = kBotBranchAbovePct};
  return kProfile;
}

const SurvivorsBotProfile& ThiefBotProfile() {
  // Ses deux coups de départ d'abord, le nuage, l'union qu'Envenom fait avec
  // Sprinkle Sand, puis Back Slide, qui frappe ce qui le talonne quand il fuit.
  // Il tient la horde au bout de ses coups de dague ; sous 30 % de PV, il la tient
  // au large, où seuls ses coups à distance portent.
  static constexpr std::array<std::uint16_t, 10> kSkillOrder{48,  52, 140, 149, 150,
                                                             138, 51, 137, 152, 49};
  // L'esquive d'abord : c'est elle qui le fait tenir devant le boss final. Puis les
  // cartes qui ouvrent les évolutions de ces skills, puis le critique.
  static constexpr std::array<std::uint16_t, 18> kCardOrder{4102, 4019, 4022, 4183, 4266, 4072,
                                                            4044, 4003, 4009, 4197, 4179, 4147,
                                                            4016, 4001, 4079, 4085, 4127, 4128};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(4),
                                            .panic_radius_units = Cells(2),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .retreat_below_pct = 30,
                                            .retreat_radius_units = Cells(7),
                                            .branch_above_pct = kBotBranchAbovePct};
  return kProfile;
}

const SurvivorsBotProfile& ArcherBotProfile() {
  // Ses tirs d'abord, le faucon, puis les pièges, qui ne servent qu'en fuyant.
  // Charge Arrow et Skid Trap font son union.
  static constexpr std::array<std::uint16_t, 9> kSkillOrder{46,  47,  148, 129, 117,
                                                            115, 116, 45,  121};
  // Les cartes qui ouvrent ses évolutions d'abord, la relève de Phreeoni en tête.
  static constexpr std::array<std::uint16_t, 17> kCardOrder{4121, 4094, 4115, 4051, 4021, 4010,
                                                            4072, 4003, 4197, 4147, 4016, 4001,
                                                            4079, 4085, 4127, 4044, 4128};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(7),
                                            .panic_radius_units = Cells(3),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .branch_above_pct = kBotBranchAbovePct};
  return kProfile;
}

const SurvivorsBotProfile& MerchantBotProfile() {
  // Ses coups de départ, l'homoncule de Filir, les plantes, la potion, puis
  // l'acide et la bombe, qui font son union. Les autres homoncules restent
  // derrière : le premier pris ferme les autres.
  static constexpr std::array<std::uint16_t, 13> kSkillOrder{42,  153, 8009, 232,  231,  230, 229,
                                                             233, 155, 236,  8013, 8001, 8005};
  // La carte des homoncules et celle des plantes d'abord, puis celles qui
  // ouvrent ses autres évolutions.
  static constexpr std::array<std::uint16_t, 17> kCardOrder{4216, 4293, 4043, 4196, 4036, 4417,
                                                            4072, 4003, 4197, 4147, 4016, 4001,
                                                            4079, 4085, 4127, 4044, 4128};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(4),
                                            .panic_radius_units = Cells(2),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .branch_above_pct = kBotBranchAbovePct};
  return kProfile;
}

const SurvivorsBotProfile& CrusaderBotProfile() {
  // Ses coups de départ, puis Reflect Shield, ce qui le fait encaisser et
  // rendre, la dévotion en équipe, Grand Cross, le soin et la parade ; Shield
  // Charge, qui fait son union avec Shield Boomerang, est déjà tenu. Les autres
  // postures viennent en dernier. En équipe, il reste à quatre cases du
  // coéquipier le plus proche, sous sa dévotion.
  static constexpr std::array<std::uint16_t, 10> kSkillOrder{253, 251, 250, 252, 255,
                                                             254, 28,  249, 257, 258};
  // Les cartes qui ouvrent ses évolutions d'abord, puis le Peco Peco et les
  // passifs du Magicien.
  static constexpr std::array<std::uint16_t, 18> kCardOrder{4358, 4565, 4319, 4572, 4116, 4354,
                                                            4031, 4003, 4197, 4147, 4016, 4001,
                                                            4072, 4079, 4085, 4127, 4044, 4128};
  static const SurvivorsBotProfile kProfile{.skill_order = kSkillOrder,
                                            .card_order = kCardOrder,
                                            .threat_radius_units = Cells(3),
                                            .panic_radius_units = CellTenths(15),
                                            .gem_reach_units = Cells(10),
                                            .edge_margin_units = Cells(20),
                                            .heal_below_pct = 50,
                                            .steady_steps = 5,
                                            .retreat_below_pct = 40,
                                            .retreat_radius_units = Cells(6),
                                            .branch_above_pct = kBotBranchAbovePct,
                                            .group_radius_units = Cells(4)};
  return kProfile;
}

const SurvivorsBotProfile* BotProfileOf(std::string_view class_key) {
  if (class_key == "mage") return &MageBotProfile();
  if (class_key == "knight") return &KnightBotProfile();
  if (class_key == "thief") return &ThiefBotProfile();
  if (class_key == "archer") return &ArcherBotProfile();
  if (class_key == "merchant") return &MerchantBotProfile();
  if (class_key == "crusader") return &CrusaderBotProfile();
  return nullptr;
}

std::uint32_t PlayBot(SurvivorsPlay& play, SurvivorsBot& bot, std::uint32_t most_steps,
                      const std::function<void(const SurvivorsRun&)>& on_step) {
  std::uint32_t played = 0;
  while (played < most_steps) {
    const SurvivorsField& field = play.run().field();
    if (field.phase == SurvivorsPhase::kOver) break;
    if (field.phase == SurvivorsPhase::kChoosing) {
      if (!play.Answer(bot.Choose(field))) break;
      continue;
    }
    if (play.Advance(kSurvivorsStepMs, bot.Steer(field)) == 0) break;
    ++played;
    if (on_step) on_step(play.run());
  }
  return played;
}

}  // namespace ro::sim
