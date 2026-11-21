#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "ro/render/item_drop.h"
#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_news.h"
#include "ro/sim/survivors_run.h"
#include "ro/sim/survivors_state.h"

#include "survivors/arena_effect_plan.h"

// CE QU'UNE CARTE TOMBÉE FAIT VOIR ET ENTENDRE DANS L'ARÈNE (Q6), décidé sans
// GPU ni son : une lueur tant qu'elle est au sol, un son à sa chute, un éclat
// et un son quand le héros la prend, puis son illustration au HUD. Un coffre
// au sol luit de la même colonne.
namespace moonclient {

// LA LUEUR D'UNE CARTE OU D'UN COFFRE AU SOL : la colonne violette d'un butin
// rare, sa flaque et son son de chute.
inline constexpr std::uint16_t kRareGlowPillar = ro::render::kItemDropPillarPurple;
// LES COLONNES DES AUTRES BUTINS QUI COMPTENT, une couleur par usage : le soin
// en rouge, la Yggdrasil Berry en vert, la vitesse en bleu, ce qui rapporte
// les gemmes en jaune — le Bubble Gum, et l'Emperium.
inline constexpr std::uint16_t kHealGlowPillar = ro::render::kItemDropPillarRed;
inline constexpr std::uint16_t kBerryGlowPillar = ro::render::kItemDropPillarGreen;
inline constexpr std::uint16_t kHasteGlowPillar = ro::render::kItemDropPillarBlue;
inline constexpr std::uint16_t kGemsGlowPillar = ro::render::kItemDropPillarYellow;

// LE SON D'UNE CARTE RAMASSÉE : celui de la récompense des mini-jeux.
inline constexpr std::string_view kCardPickupSound = "_heal_effect.wav";

// LES LUEURS ALLUMÉES au plus, les plus anciens butins d'abord : une lueur
// dure tant que son butin reste, et compte parmi les effets vivants.
inline constexpr std::size_t kMostArenaRareGlows = 16;

// L'ACTEUR DU MONDE PRIVÉ qui porte la lueur d'un coffre : cette base plus le
// numéro du coffre. Les coffres sont numérotés avec les monstres à partir de
// 1, comme le héros et les orbes du monde privé : sans base, un coffre
// prendrait leur acteur. Une carte, numérotée à partir de kFirstCardSerial,
// porte sa lueur par son propre numéro.
// Tout autre butin au sol porte la sienne de la même façon, par son numéro.
inline constexpr std::uint32_t kFirstChestGlowActorId = 0x40000000U;
// L'ACTEUR D'UN EMPERIUM au sol : cette base plus un numéro que
// `ArenaGemGlowIds` lui donne, une gemme n'ayant pas de numéro à elle.
inline constexpr std::uint32_t kFirstGemGlowActorId = 0x60000000U;
static_assert(kFirstChestGlowActorId < kFirstGemGlowActorId);
static_assert(kFirstGemGlowActorId < ro::sim::kFirstCardSerial);
static_assert(kFirstZoneGroundActorId < kFirstChestGlowActorId);

// Un butin au sol à faire luire : l'acteur du monde privé qui porte sa lueur,
// sa place et la colonne qui la montre.
struct ArenaRareGlow {
  std::uint32_t actor_id = 0;
  ro::sim::FieldPoint at;
  std::uint16_t pillar_effect_id = kRareGlowPillar;
};

// LE NUMÉRO DE LUEUR DE CHAQUE EMPERIUM AU SOL, tenu d'une image à l'autre par
// sa place : une gemme que l'aimant n'a pas saisie ne bouge pas, et une gemme
// saisie perd sa lueur. Deux gemmes à la même place partagent la leur.
class ArenaGemGlowIds {
 public:
  // Le numéro de la gemme à `at`, attribué à sa première demande.
  [[nodiscard]] std::uint32_t IdAt(ro::sim::FieldPoint at);
  // Oublie les places qu'aucun appel à `IdAt` n'a demandées depuis le
  // précédent `Settle`.
  void Settle();

 private:
  struct Known {
    ro::sim::FieldPoint at;
    std::uint32_t actor_id = 0;
    bool asked = false;
  };
  std::vector<Known> known_;
  std::uint32_t next_actor_id_ = kFirstGemGlowActorId;
};

// LES LUEURS DE L'IMAGE, rangées dans `out` (vidé), au plus
// `kMostArenaRareGlows` : d'abord les cartes et les coffres dans l'ordre de
// chute, puis le soin, la Yggdrasil Berry, la Speed Potion et le Bubble Gum,
// puis les Emperium que l'aimant n'a pas saisis. Aucune sans effets ni sans
// piliers.
//
// ⚠ « EFFETS RÉDUITS » LES GARDE : une lueur n'est pas l'éclat d'un coup mais
// le seul signe qu'un butin attend, et un butin non ramassé est perdu.
void PlanArenaRareGlows(std::span<const ro::sim::SurvivorsPickup> pickups,
                        std::span<const ro::sim::SurvivorsGem> gems, ArenaEffectSwitches switches,
                        ArenaGemGlowIds& gem_ids, std::vector<ArenaRareGlow>& out);

// LES SONS DES CARTES d'une image : un son de chute si une carte au moins est
// tombée, un son de ramassage si une au moins a été prise. Vides sinon.
struct ArenaCardSounds {
  std::string_view drop;
  std::string_view pickup;
};
[[nodiscard]] ArenaCardSounds CardSoundsOf(const ro::sim::SurvivorsNews& news) noexcept;

// LA VIGNETTE D'UNE CARTE RAMASSÉE (Q6) : son illustration au HUD pendant
// trois secondes de l'horloge de présentation, qui se fige avec la partie.
inline constexpr std::uint64_t kCardVignetteMs = 3000;
// Les cartes en attente au plus : au-delà, la nouvelle se perd, la carte
// entre quand même à l'Album.
inline constexpr std::size_t kMostCardVignettes = 4;

struct CardVignetteShown {
  std::uint16_t card_item_id = 0;
  // De 0 à 1 le long de ses trois secondes.
  float fraction = 0.0F;
};

// LA FILE DES VIGNETTES : chaque carte ramassée a ses trois secondes à son
// tour, dans l'ordre de ramassage. Une horloge qui recule est celle d'une
// partie neuve : la file se vide.
class CardVignettes {
 public:
  // Les cartes ramassées des nouvelles que l'appelant vient de prendre, une
  // fois chacune.
  void Notice(std::span<const ro::sim::SurvivorsCardNews> found, std::uint64_t now_ms);
  // La vignette à montrer à `now_ms` ; les vignettes finies s'en vont.
  [[nodiscard]] std::optional<CardVignetteShown> ShownAt(std::uint64_t now_ms);
  void Clear() noexcept;
  [[nodiscard]] std::size_t waiting() const noexcept { return waiting_.size(); }

 private:
  // Vide la file si l'horloge a reculé depuis le dernier appel.
  void Follow(std::uint64_t now_ms) noexcept;

  std::vector<std::uint16_t> waiting_;
  // L'instant où la première vignette de la file a paru.
  std::uint64_t front_since_ms_ = 0;
  std::uint64_t last_now_ms_ = 0;
};

}  // namespace moonclient
