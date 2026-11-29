#pragma once

#include <span>
#include <string_view>

#include "ro/ui/skin_art.h"
#include "ro/ui/skin_look.h"

namespace ro::ui {

// LES PASTILLES DES ÉVÉNEMENTS EN COURS : une par événement que le serveur
// annonce — WoE, event exp, event drop, invasion, Happy Hour —, sous la
// minimap, avec son compte à rebours. Le survol en dit davantage.
//
// ⚠ ELLES SUIVENT LA MINIMAP : collées sous son bord droit tant qu'elle est à
// l'écran, et dans le coin haut droit quand elle est fermée. Déplacer la
// minimap les emmène.
//
// `app` compose les textes ; `ui` ne sait rien des événements.

inline constexpr const char* kServerEventBadgesId = "##server_events";

struct ServerEventBadgeView {
  // « Event exp x2 », « WoE ».
  std::string_view title;
  // Le château, la carte envahie ; vide sinon.
  std::string_view detail;
  // « 42 min », « 1 h 05 » ; vide quand la fin n'est pas connue.
  std::string_view countdown;
  // Ce que le survol explique.
  std::string_view tooltip;
  // La couleur de sa marque, résolue sur l'habillage du joueur.
  SkinTone tone = SkinTone::kInfo;
};

void DrawServerEventBadges(std::span<const ServerEventBadgeView> badges, const SkinArt& skin);

}  // namespace ro::ui
