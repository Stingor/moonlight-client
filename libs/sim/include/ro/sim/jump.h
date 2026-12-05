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
[[nodiscard]] float JumpLiftAt(const Actor& actor, std::uint32_t now_ms);

// LA DÉFORMATION DU CORPS à `now_ms` : il se tasse, pousse en s'étirant,
// reprend sa forme au sommet, s'étire en retombant, puis s'écrase à la
// réception avant de se redresser. Il garde à peu près son volume : il
// s'élargit quand il se tasse. Aucune hors d'un saut.
[[nodiscard]] JumpStretch JumpStretchAt(const Actor& actor, std::uint32_t now_ms);

}  // namespace ro::sim
