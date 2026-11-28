#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ro/sim/survivors_content.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"

namespace ro::sim {

// LES NOUVELLES D'UNE PARTIE : des FAITS, que app traduit en effets, nombres et
// sons. La simulation ne les relit jamais ; app les prend par TakeNews. Au-delà
// d'un plafond, une nouvelle est écartée et seulement comptée dans `dropped`.
inline constexpr std::size_t kMostNewsHits = 512;
inline constexpr std::size_t kMostNewsFalls = 256;
inline constexpr std::size_t kMostNewsCasts = 256;

struct SurvivorsHit {
  std::uint32_t foe_serial = 0;
  FieldPoint at;
  std::int32_t amount = 0;
  std::int32_t efficiency_pct = 100;
  std::uint16_t skill_id = 0;
  bool froze = false;           // le coup a gelé le monstre
  bool knocked = false;         // le coup l'a repoussé
  std::uint8_t hero_index = 0;  // le héros qui l'a porté ; 0 en solo
  bool critical = false;        // un critique : `amount` compte déjà double
  bool poison_tick = false;     // un tic de poison, et non un coup
  bool reflected = false;       // un renvoi : le coup que le monstre portait lui revient
};
struct SurvivorsFall {
  std::uint32_t foe_serial = 0;
  std::uint16_t foe_id = 0;
  FieldPoint at;
  FoeRank rank = FoeRank::kCommon;
  std::uint8_t hero_index = 0;  // le dernier héros qui l'a blessé ; 0 en solo
};
// Un ajout se fait en FIN d'énumération.
enum class CastKind : std::uint8_t {
  kStrike,
  kShot,
  kOrbitOn,
  kOrbitOff,
  kBlast,
  kWallOn,
  kRingOn,
  kNova,
  kZoneOff,
  kStormOn,
  kConeOn,
  kBlockOn,
  kStanceOn,
  kBackSlide,
  kSummonOn,
  kSummonStrike,
  kSummonOff,
  kMend,
  kSummonSwap,
};
// Un lancer : UNE nouvelle par frappe (kStrike, rebond compris) et par tir
// (kShot), pas une par salve, avec le monstre visé et, pour une frappe, le pas
// où elle tombe (0 pour un tir). Une orbite publie kOrbitOn à l'entrée de sa
// phase active et kOrbitOff à sa sortie, `from` et `to` au héros. Un éclat
// (kBlast) et une nova (kNova) portent leur centre dans `to` et leur pas de
// chute ; un mur (kWallOn) ses deux bouts, un pilier (kRingOn) son centre dans
// `from` et `to`, un orage (kStormOn) aussi, et chaque zone publie kZoneOff,
// aux mêmes points, quand elle s'éteint. Un cône (kConeOn) porte le héros dans
// `from`, la pointe de son axe dans `to` et sa demi-ouverture en caps dans
// `spread_steps` ; un bloc de barrière (kBlockOn), une zone, sa case dans
// `from` et `to`. Une posture (kStanceOn) et un réflexe de survie, qui publie la
// même sorte, portent le héros dans `from` et `to`, au pas où ils prennent. Un
// cône tourné vers l'arrière (kBackSlide) a les mesures d'un cône : le corps du
// héros glisse de `from` vers `to` et revient, sans que sa position change.
// Une invocation publie kSummonOn à sa naissance et kSummonOff à son départ, sa
// place dans `from` et `to` ; chacun de ses coups (kSummonStrike) porte sa place
// dans `from`, le monstre visé dans `to` et `target_serial`. Toutes trois
// nomment l'allié par `summon_serial`. Un soin (kMend), d'un héros ou d'un allié,
// porte le soignant dans `from` et le soigné dans `to`. Un échange de place
// (kSummonSwap) porte l'ancienne place du héros dans `from` et la nouvelle dans
// `to`.
struct SurvivorsCast {
  std::uint16_t skill_id = 0;
  CastKind kind = CastKind::kStrike;
  FieldPoint from;
  FieldPoint to;
  std::uint32_t target_serial = 0;
  std::uint32_t land_step = 0;
  std::uint8_t spread_steps = 0;
  std::uint8_t hero_index = 0;      // le héros qui lance ; 0 en solo
  std::uint32_t summon_serial = 0;  // l'allié invoqué qui agit ; 0 : aucun
};
inline constexpr std::size_t kMostNewsWarnings = 128;
// Un ajout se fait en FIN d'énumération.
enum class WarningKind : std::uint8_t { kCharge, kLeap, kShot, kQuake };
// UNE ANNONCE : un coup qui tombera à `strike_step`, que app dessine au sol
// d'ici là. Une charge va de `from` à `to`, un bond s'y pose, un tir y vise
// (avec son rayon), un séisme frappe le cercle de centre `to` et de rayon
// `radius_units`.
struct SurvivorsWarning {
  WarningKind kind = WarningKind::kCharge;
  std::uint32_t source_serial = 0;
  FieldPoint from;
  FieldPoint to;
  std::int32_t radius_units = 0;
  std::uint32_t strike_step = 0;
  // Un séisme qui gèle le héros qu'il blesse.
  bool freezes = false;
};
inline constexpr std::size_t kMostNewsChests = 32;
inline constexpr std::size_t kMostNewsEvolutions = 16;
inline constexpr std::size_t kMostNewsPickups = 64;
enum class ChestGainKind : std::uint8_t { kEvolution, kSkillLevel, kCardLevel, kZeny };
// UN GAIN DE COFFRE : une évolution (l'Id de l'évolué, niveau 1), la montée
// d'un skill ou d'une carte possédés (l'Id et le niveau atteint), ou des zenys
// (Id et niveau nuls).
struct SurvivorsChestGain {
  ChestGainKind kind = ChestGainKind::kZeny;
  std::uint16_t id = 0;
  std::uint8_t level = 0;
  [[nodiscard]] bool operator==(const SurvivorsChestGain&) const = default;
};
// Un coffre ouvert en `at`, et ses gains dans l'ordre où ils s'appliquent.
struct SurvivorsChestNews {
  FieldPoint at;
  std::array<SurvivorsChestGain, kMostChestGains> gains = {};
  std::uint8_t gain_count = 0;
};
// L'emplacement `slot` passe du skill de base à son évolué.
struct SurvivorsEvolutionNews {
  std::uint8_t slot = 0;
  std::uint16_t from_skill_id = 0;
  std::uint16_t to_skill_id = 0;
  std::uint8_t hero_index = 0;  // le héros qui évolue ; 0 en solo
};
// Un objet ramassé en `at`.
struct SurvivorsPickupNews {
  PickupKind kind = PickupKind::kGold;
  std::uint16_t item_id = 0;
  FieldPoint at;
  std::uint8_t hero_index = 0;  // le héros qui l'a pris ; 0 en solo
};
inline constexpr std::size_t kMostNewsBossMoves = 64;
// Un coup de boss parti : annoncé (bond, charge, séisme) ou joué tout de suite
// (invocation, hurlement, fuite).
struct SurvivorsBossMoveNews {
  std::uint32_t serial = 0;
  BossMoveKind kind = BossMoveKind::kSummon;
};
inline constexpr std::size_t kMostNewsCards = 16;
// Une carte tombée en `at`, ou ramassée là : ramassée, elle entre dans
// l'Album, sans effet sur la partie.
struct SurvivorsCardNews {
  std::uint16_t card_item_id = 0;
  FieldPoint at;
};
// Le héros relevé en `at` par une vie de réserve ; il lui en reste
// `lives_left`.
struct SurvivorsReviveNews {
  FieldPoint at;
  std::uint8_t lives_left = 0;
};
struct SurvivorsNews {
  std::vector<SurvivorsHit> hits;
  std::vector<SurvivorsFall> falls;
  std::vector<SurvivorsCast> casts;
  std::vector<SurvivorsWarning> warnings;
  std::vector<SurvivorsChestNews> chests;
  std::vector<SurvivorsEvolutionNews> evolutions;
  std::vector<SurvivorsPickupNews> pickups_taken;
  std::vector<std::uint32_t> boss_arrivals;  // serials
  // Les boss partis sans être tués (BossRule::leaves_after_ms) : leurs serials.
  std::vector<std::uint32_t> boss_departures;
  std::vector<SurvivorsBossMoveNews> boss_moves;
  std::uint16_t level_ups = 0;
  // Les héros qui viennent de renaître (ClassRule::reborn_level) : le niveau est
  // commun, mais chaque classe a le sien.
  std::array<bool, kMostHeroes> reborn_by_hero = {};
  std::uint32_t gems_gathered = 0;
  std::int32_t hero_hurt = 0;  // somme des dégâts encaissés
  // Les mêmes, par héros.
  std::array<std::int32_t, kMostHeroes> hurt_by_hero = {};
  // Les coups que chaque héros a esquivés.
  std::array<std::uint32_t, kMostHeroes> dodged_by_hero = {};
  // Les PV que chaque héros a pris sur lui à la place d'un coéquipier, par sa
  // dévotion : déjà comptés dans `hurt_by_hero`.
  std::array<std::int32_t, kMostHeroes> devoted_by_hero = {};
  std::uint32_t dropped = 0;  // nouvelles écartées par les plafonds
  std::vector<SurvivorsCardNews> cards_found;
  std::vector<SurvivorsReviveNews> revives;
  // Les héros tombés à terre à ce pas, en coop.
  std::vector<std::uint8_t> heroes_down;
  // Les cartes tombées au sol, sous le plafond des cartes ramassées.
  std::vector<SurvivorsCardNews> cards_dropped;
};

// Ce héros vient d'évoluer ou de renaître : son corps change.
[[nodiscard]] inline bool HeroChangedBody(const SurvivorsNews& news,
                                          std::size_t hero_index) noexcept {
  if (hero_index < news.reborn_by_hero.size() && news.reborn_by_hero[hero_index]) return true;
  for (const SurvivorsEvolutionNews& evolution : news.evolutions) {
    if (evolution.hero_index == hero_index) return true;
  }
  return false;
}

// Ajoute à `into` les nouvelles de `more`, plus récentes : une image peut couvrir
// plusieurs tics.
void AppendSurvivorsNews(SurvivorsNews& into, SurvivorsNews&& more);

}  // namespace ro::sim
