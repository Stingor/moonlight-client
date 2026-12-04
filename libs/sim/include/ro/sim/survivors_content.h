#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace ro::sim {

// LE CONTENU D'UNE ARÈNE COMPLÈTE : comportements des monstres, scripts des
// boss, événements, élites, évolutions, coffres, plantes et objets au sol.
// Des données, comme le reste des règles, que survivors_rules.h assemble.
//
// Chaque champ a un défaut INERTE : une règle qui ne le pose pas se joue comme
// une règle qui l'ignore. Un ajout se fait en FIN d'énumération ou de
// structure, pour que les tables désignées existantes compilent sans retouche.

// La façon dont un monstre approche le héros.
enum class FoeMove : std::uint8_t {
  kChase,    // poursuite par le champ de marche
  kStill,    // immobile
  kFlyer,    // droit sur le héros, en oscillant ; les murs l'arrêtent sauf kFoePassesWalls
  kThief,    // prend les gemmes libres, et rend leur XP à sa mort
  kRanged,   // se tient à distance et tire, après une annonce
  kCharger,  // fonce en ligne droite, après une annonce
  kBlinker,  // saute vers le héros, après une annonce
};

// Les traits d'un monstre, un masque d'entiers.
inline constexpr std::uint8_t kFoeKnockbackImmune = 1U << 0U;
inline constexpr std::uint8_t kFoeFreezeImmune = 1U << 1U;
inline constexpr std::uint8_t kFoePassesWalls = 1U << 2U;
inline constexpr std::uint8_t kFoeHides = 1U << 3U;
inline constexpr std::uint8_t kFoeOverHorde = 1U << 4U;  // hors de la séparation
// Il vole au-dessus des mares de lave, que les murs bordent toujours : un mur
// l'arrête.
inline constexpr std::uint8_t kFoeCrossesLava = 1U << 5U;

// Ce qu'un monstre fait d'autre que marcher. Un comportement à acte (tir,
// charge, bond, cachette) se répète toutes les `period_ms`, annoncé
// `telegraph_ms` avant de jouer, et dure `active_ms`.
struct FoeBehaviour {
  FoeMove move = FoeMove::kChase;
  std::uint8_t traits = 0;
  std::uint8_t pack = 1;  // nés ensemble par un tirage de vague
  std::uint32_t period_ms = 0;
  std::uint32_t telegraph_ms = 0;
  std::uint32_t active_ms = 0;
  std::int32_t reach_units = 0;  // tir, charge, bond, déclenchement
  std::int32_t dash_units_per_s = 0;
  std::int32_t shot_damage = 0;
  std::int32_t shot_units_per_s = 0;
  std::int32_t shot_radius_units = 0;
  std::int32_t puddle_damage = 0;  // flaque laissée à la mort
  std::int32_t puddle_radius_units = 0;
  std::uint32_t puddle_ms = 0;
  std::uint32_t puddle_period_ms = 0;
};

// Un comportement qui joue un acte à intervalle : il lui faut une période.
[[nodiscard]] constexpr bool HasActs(const FoeBehaviour& behaviour) noexcept {
  return behaviour.move == FoeMove::kRanged || behaviour.move == FoeMove::kCharger ||
         behaviour.move == FoeMove::kBlinker || (behaviour.traits & kFoeHides) != 0;
}

enum class BossMoveKind : std::uint8_t { kSummon, kLeap, kCharge, kQuake, kHowl, kFlee };
inline constexpr std::uint8_t kWholeHpPct = 100;
// Les coups qu'un boss suit un à un : CheckSurvivorsRules refuse un script plus
// long.
inline constexpr std::size_t kMostBossMoves = 8;

// Un coup d'un boss scripté. Actif tant que
// to_hp_pct < PV restants (en %) <= from_hp_pct.
struct BossMoveRule {
  BossMoveKind kind = BossMoveKind::kSummon;
  std::uint8_t from_hp_pct = kWholeHpPct;
  std::uint8_t to_hp_pct = 0;
  std::uint32_t first_ms = 0;
  std::uint32_t period_ms = 0;
  std::uint32_t telegraph_ms = 0;
  std::uint32_t effect_ms = 0;
  std::uint16_t foe_id = 0;  // invoqué, ou espèce qu'un hurlement presse
  std::uint8_t count = 0;    // invoqués, cercles de séisme
  std::int32_t reach_units = 0;
  std::int32_t radius_units = 0;
  std::int32_t damage = 0;
  std::int32_t boost_pct = 0;
  // LE GEL, sur un séisme seulement : le héros que le cercle blesse marche
  // `slow_pct` % moins vite pendant `slow_ms`. Il n'est jamais figé.
  std::int32_t slow_pct = 0;
  std::uint32_t slow_ms = 0;
  // LA COULÉE, sur un séisme seulement : chaque cercle, une fois tombé, laisse
  // un sol BRÛLANT pendant `burn_ms`. Il blesse de `burn_damage`, au plus une
  // fois toutes les `burn_period_ms`, le héros qui s'y tient, puis s'éteint.
  // Il ne ferme aucun passage.
  std::uint32_t burn_ms = 0;
  std::uint32_t burn_period_ms = 0;
  std::int32_t burn_damage = 0;
};

// Les bornes du gel, que CheckSurvivorsRules impose.
inline constexpr std::int32_t kMostFrostSlowPct = 50;
inline constexpr std::uint32_t kMostFrostMs = 3000;
// Les bornes de la coulée : une durée au plus, une période au moins.
inline constexpr std::uint32_t kMostBurnMs = 8000;
inline constexpr std::uint32_t kLeastBurnPeriodMs = 250;

// Un coup qui a besoin d'une espèce : celle qu'il invoque ou qu'il presse.
[[nodiscard]] constexpr bool NamesFoe(BossMoveKind kind) noexcept {
  return kind == BossMoveKind::kSummon || kind == BossMoveKind::kHowl;
}

// LA RUPTURE DES CUVES (kTanks) : les `count` pièces de terrain `piece_id`
// les plus proches du héros, à moins de `radius_units`, cèdent l'une après
// l'autre ; un `foe_id` naît de chacune, dans une flaque d'acide. Une cuve ne
// cède qu'une fois par partie ; sans cuve à portée, l'événement est soldé.
// LA TENAILLE (kPincer) : deux essaims, l'un sur un côté tiré du cadre,
// l'autre sur le côté opposé ; la première moitié des `count` sur le premier.
// L'ÉRUPTION (kEruption) : sans monstre ni boss, chacun des séismes de
// `flows` tombe une fois autour du héros, comme le coup d'un boss, et laisse
// sa coulée ; `foe_id` et `count` n'y servent pas.
enum class EventKind : std::uint8_t { kSwarm, kRaid, kRing, kGroup, kTanks, kPincer, kEruption };
// Une naissance groupée, une fois, à at_ms.
struct EventRule {
  std::uint32_t at_ms = 0;
  EventKind kind = EventKind::kGroup;
  std::uint16_t foe_id = 0;
  std::uint8_t count = 0;
  std::int32_t radius_units = 0;        // anneau, portée des cuves
  std::uint16_t piece_id = 0;           // les cuves
  std::span<const BossMoveRule> flows;  // l'éruption
};

// UN ÉVÉNEMENT DE RÉSERVE : ses naissances, chacune `at_ms` APRÈS l'instant
// que la partie tire, à la seconde, dans [from_ms, to_ms].
struct EventDraw {
  std::uint32_t from_ms = 0;
  std::uint32_t to_ms = 0;
  std::span<const EventRule> parts;
};
// UN ACTE DU DÉROULÉ : la partie tire `picks` événements distincts de sa
// réserve, au plus sa taille.
struct EventActRule {
  std::span<const EventDraw> pool;
  std::uint8_t picks = 0;
};

// Une élite à first_ms, puis toutes les interval_ms jusqu'à last_ms compris ;
// un intervalle nul n'en fait naître aucune. Les majorations sont en %.
struct EliteRule {
  std::uint32_t first_ms = 0;
  std::uint32_t interval_ms = 0;
  std::uint32_t last_ms = 0;
  std::int32_t hp_pct = 0;
  std::int32_t touch_pct = 0;
  std::int32_t exp_pct = 0;
};

// Un skill au plus haut niveau, et sa carte possédée, donnent l'évolué.
// UNE ÉVOLUTION : le skill au plus haut niveau et sa carte possédée donnent
// l'évolué. UNE UNION nomme à la place de la carte un second skill, lui aussi
// au plus haut niveau : l'évolué prend la place du premier, et la place du
// second se libère.
struct EvolutionRule {
  std::uint16_t skill_id = 0;
  std::uint16_t card_item_id = 0;  // 0 pour une union
  std::uint16_t evolved_skill_id = 0;
  std::uint16_t partner_skill_id = 0;  // le second skill d'une union ; 0 sinon
};

enum class PickupKind : std::uint8_t {
  kChest,
  kMeat,
  kGold,
  kManual,
  kHaste,
  kHolyWater,
  kMagnetAll,
  // Une carte tombée d'un monstre : hors du plafond des objets, jamais
  // effacée avant la fin, ignorée par l'aimant et par les voleurs. Elle n'a
  // pas de PickupRule : son objet est la carte elle-même.
  kCard,
  kBerry,  // Yggdrasil Berry : tous les PV
  // Dead Branch : ramassée, elle invoque un mini-boss près du héros
  // (DeadBranchRule). Hors du plafond des objets, comme un coffre.
  kDeadBranch,
};
// Un objet au sol, ramassé au contact.
struct PickupRule {
  PickupKind kind = PickupKind::kGold;
  std::uint16_t item_id = 0;  // identifiant d'objet RO : nom, icône côté app
  std::int32_t amount = 0;    // PV, Zeny ou majoration en %
  std::uint32_t duration_ms = 0;
  std::int32_t reach_units = 0;
};

// Une plante, posée au départ, qui lâche son objet une fois cassée.
struct PlantRule {
  std::uint16_t foe_id = 0;  // classe RO : nom et sprite côté app
  PickupKind pickup = PickupKind::kGold;
  std::uint32_t weight = 0;
  // Elle ne pousse que par les cartes : son poids est `weight` × kSproutPct %
  // du héros en scène, nul sans carte.
  bool sprouted_by_cards = false;
};

// Les gains qu'un coffre donne au plus : la nouvelle d'un coffre les porte tous.
inline constexpr std::size_t kMostChestGains = 5;
inline constexpr std::uint32_t kChestDrawBound = 10000;

// Le coffre qu'une élite ou un mini-boss lâche. Un objet nul : aucun coffre.
// Les seuils se lisent sur un tirage dans [0, kChestDrawBound).
struct ChestRule {
  std::uint16_t item_id = 0;
  std::uint32_t evolution_from_ms = 0;
  std::uint32_t triple_per_10000 = 0;
  std::uint32_t quintuple_per_10000 = 0;
  std::uint8_t single = 1;
  std::uint8_t triple = 3;
  std::uint8_t quintuple = static_cast<std::uint8_t>(kMostChestGains);
};

// LA DEAD BRANCH, un pari : elle pousse comme une plante et tombe d'une élite
// sur `elite_odds`, de `from_ms` à `to_ms` compris, `most_per_run` fois au plus
// par partie, plantes et élites ensemble. La ramasser fait naître, à
// `summon_cells` cases devant le héros, l'un des mini-boss que la partie peut
// tirer, sans escorte, aux PV au moins du dernier mini-boss paru. Un objet
// nul : aucune Dead Branch.
struct DeadBranchRule {
  std::uint16_t item_id = 0;
  std::uint32_t from_ms = 0;
  std::uint32_t to_ms = 0;
  std::uint8_t most_per_run = 0;
  std::uint32_t elite_odds = 0;  // 0 : aucune élite ne la lâche
  std::int32_t summon_cells = 0;
};

// LE GOLDEN THIEF BUG, un MVP de passage : une partie sur `odds`, tirée au
// départ, il paraît à une seconde tirée de [from_ms, to_ms], suit son script
// et s'en va au bout de `life_ms` s'il vit encore. Il lâche le coffre
// `chest_item_id` à la place de celui d'un mini-boss. Une espèce nulle : aucun.
struct GoldenThiefBugRule {
  std::uint16_t foe_id = 0;
  std::uint32_t odds = 0;
  std::uint32_t from_ms = 0;
  std::uint32_t to_ms = 0;
  std::uint32_t life_ms = 0;
  std::uint32_t walk_ms_per_cell = 0;
  std::span<const BossMoveRule> moves;
  std::uint16_t chest_item_id = 0;
};

}  // namespace ro::sim
