#pragma once

#include <cstdint>

#include "ro/sim/actor.h"

// LE SAUT, purement cosmétique : le corps monte et redescend, sa case ne bouge
// pas. Ni la portée, ni les collisions, ni les chemins n'en tiennent compte.
namespace ro::sim {

// LA DURÉE D'UN SAUT, montée et descente.
//
// ⚠ C'EST AUSSI LE DÉLAI QUE LE SERVEUR IMPOSE entre deux sauts d'un même
// joueur, et il jette sans rien dire ceux qui arrivent plus tôt. Un arc plus
// court laisserait relancer un saut que les autres ne verraient pas.
inline constexpr std::uint32_t kJumpDurationMs = 600;

// La hauteur du sommet, en unités du monde : deux cases.
inline constexpr float kJumpCrestUnits = 10.0F;

// LE CORPS SE TASSE AU SOL avant de le quitter, pendant ce temps compté depuis
// le début du saut.
inline constexpr std::uint32_t kJumpCrouchMs = 80;

// IL RETOMBE CE TEMPS AVANT LA FIN DU SAUT, et l'emploie à amortir sa réception.
inline constexpr std::uint32_t kJumpLandingMs = 60;

// L'instant où il touche le sol, depuis le début du saut.
inline constexpr std::uint32_t kJumpTouchdownMs = kJumpDurationMs - kJumpLandingMs;

// LE SOMMET DE L'ARC, à mi-chemin entre le décollage et la réception.
inline constexpr std::uint32_t kJumpCrestMs = (kJumpCrouchMs + kJumpTouchdownMs) / 2;

// LA FORME D'UN SAUT : ses temps, sa hauteur et la déformation du corps au bout
// de chaque phase. Les valeurs par défaut sont celles du jeu ; l'établi du staff
// en pose d'autres pour les essayer.
//
// ⚠ LA DURÉE TOTALE N'EN EST PAS : elle est fixée par le serveur. Les temps
// ci-dessous sont pris dedans, et `JumpStretchAt` les ramène à des bornes où
// chaque phase garde une durée.
struct JumpShape {
  float crest_units = kJumpCrestUnits;
  std::uint32_t crouch_ms = kJumpCrouchMs;
  // Le temps que met le corps tassé à s'étirer en quittant le sol.
  std::uint32_t push_ms = 30;
  std::uint32_t landing_ms = kJumpLandingMs;
  // Le temps que met le corps à s'écraser en touchant le sol ; le reste de la
  // réception le redresse.
  std::uint32_t impact_ms = 20;
  // Les hauteurs du corps, en part de sa hauteur debout : tassé au décollage,
  // étiré en poussant, étiré en retombant, écrasé à la réception.
  float crouch_height = 0.82F;
  float push_height = 1.10F;
  float fall_height = 1.06F;
  float landing_height = 0.88F;
  // LA LARGEUR SUIT LA HAUTEUR À CETTE PUISSANCE, en sens contraire : 0 laisse
  // la largeur intacte, 1 garde l'aire du sprite.
  float volume_keeping = 0.6F;
  // La part de sa taille que l'ombre perd quand le corps est au sommet.
  float shadow_shrink_at_crest = 0.45F;
};

// LA DÉFORMATION DU CORPS pendant un saut, ancrée à ses pieds : un pour aucune.
struct JumpStretch {
  float height_scale = 1.0F;
  float width_scale = 1.0F;
  // L'ombre rétrécit quand le corps s'éloigne du sol.
  float shadow_scale = 1.0F;
};

// Vrai tant que l'arc de son dernier saut n'est pas retombé.
[[nodiscard]] bool Airborne(const Actor& actor, std::uint32_t now_ms);

// LA HAUTEUR DU CORPS AU-DESSUS DE SON SOL à `now_ms`, en unités du monde ;
// zéro hors d'un saut, et zéro tant qu'il se tasse ou amortit sa réception.
//
// 🔴 UNE PARABOLE FERMÉE, ET NON UNE CHUTE SOUS GRAVITÉ. La hauteur ne dépend
// que du temps écoulé : le corps retombe toujours sur le sol de la case où il
// se trouve à ce moment-là, même s'il a marché sur une pente pendant le saut.
// Une gravité simulée demanderait de savoir où atterrir, ce qu'un saut qui ne
// déplace personne n'a pas à décider.
[[nodiscard]] float JumpLiftAt(const Actor& actor, std::uint32_t now_ms,
                               const JumpShape& shape = {});

// LA DÉFORMATION DU CORPS à `now_ms` : il se tasse, pousse en s'étirant,
// reprend sa forme au sommet, s'étire en retombant, puis s'écrase à la
// réception avant de se redresser. Il garde à peu près son volume : il
// s'élargit quand il se tasse. Aucune hors d'un saut.
[[nodiscard]] JumpStretch JumpStretchAt(const Actor& actor, std::uint32_t now_ms,
                                        const JumpShape& shape = {});

}  // namespace ro::sim
