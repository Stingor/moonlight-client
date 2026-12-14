#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "ro/sim/npc_refine.h"

namespace ro::sim {

// L'EFFET QU'UN AFFINAGE OU UNE FABRICATION SÈME SUR LE JOUEUR LUI-MÊME.
//
// 🔴 SUR SOI, CE N'EST PAS L'EFFET DIVERS QUI LE MONTRE. Le serveur annonce la
// réussite ou l'échec à toute la zone par ZC_NOTIFY_EFFECT, mais le client ne
// cherche l'acteur de cet effet que parmi les AUTRES — voir
// ro/sim/misc_effect.h. Le joueur voit le sien par la RÉPONSE qui ne va qu'à
// lui : le résultat d'affinage (ZC_ACK_ITEMREFINING) ou celui de la
// fabrication (ZC_ACK_REQMAKINGITEM).
//
// Rejoué, l'effet repart de zéro : une série de potions ne les empile pas.

// Les effets, dans la table du client.
inline constexpr std::uint16_t kRefineSucceededEffect = 154;    // bs_RefineSuccess.str
inline constexpr std::uint16_t kRefineFailedEffect = 155;       // bs_RefineFailed.str
inline constexpr std::uint16_t kPharmacySucceededEffect = 305;  // p_success.str
inline constexpr std::uint16_t kPharmacyFailedEffect = 306;     // p_failed.str
inline constexpr std::uint16_t kRuneMakeSucceededEffect = 1015;
inline constexpr std::uint16_t kRuneMakeFailedEffect = 1016;
inline constexpr std::uint16_t kMaterialChangeSucceededEffect = 1017;
inline constexpr std::uint16_t kMaterialChangeFailedEffect = 1018;

// L'effet d'un résultat d'affinage, ou ZÉRO quand le client n'en montre aucun.
//
// ⚠ SEULEMENT FENÊTRE D'AFFINAGE FERMÉE : ouverte, c'est elle qui joue le
// marteau et le résultat, et rien ne paraît sur le personnage. C'est donc le
// chemin de Upgrade Weapon et des affineurs par script.
//
// ⚠ L'ÉCHEC SANS PERTE NE MONTRE RIEN : la pièce reste telle quelle.
[[nodiscard]] constexpr std::uint16_t RefineResultEffectId(NpcRefineResult result) noexcept {
  switch (result) {
    case NpcRefineResult::kSucceeded:
      return kRefineSucceededEffect;
    case NpcRefineResult::kBroken:
    case NpcRefineResult::kDowngraded:
      return kRefineFailedEffect;
    case NpcRefineResult::kFailed:
      return 0;
  }
  return 0;
}

// L'effet d'un résultat de fabrication, par son code : forge, pharmacie, runes
// et conversion de matériaux, chacun en paire réussite puis échec. ZÉRO pour
// tout autre code — la cuisine et les autres métiers n'en ont pas ici.
inline constexpr std::array<std::uint16_t, 8> kMakeResultEffects = {
    kRefineSucceededEffect,         kRefineFailedEffect,          // forge
    kPharmacySucceededEffect,       kPharmacyFailedEffect,        // pharmacie
    kRuneMakeSucceededEffect,       kRuneMakeFailedEffect,        // runes
    kMaterialChangeSucceededEffect, kMaterialChangeFailedEffect,  // matériaux
};

[[nodiscard]] constexpr std::uint16_t MakeResultEffectId(std::int16_t code) noexcept {
  if (code < 0 || static_cast<std::size_t>(code) >= kMakeResultEffects.size()) {
    return 0;
  }
  return kMakeResultEffects[static_cast<std::size_t>(code)];
}

}  // namespace ro::sim
