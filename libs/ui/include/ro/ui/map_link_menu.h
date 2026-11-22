#pragma once

#include <string>

#include "ro/ui/chat_link.h"

namespace ro::ui {

// ── LES GESTES D'UNE CELLULE DE CARTE ───────────────────────────────────────
//
// Une carte nommée dans une table — une apparition, un butin propre à une
// carte — porte les gestes de tout lien de lieu du client : le clic y guide, le
// Maj+clic pose son lien dans la saisie, le survol demande son infobulle (nom
// lisible et plan), et le clic droit ouvre le menu d'un lieu. Toutes les
// cartes y sont désignées par leur NOM INTERNE.

// Ce que la fenêtre garde du menu, d'une image à l'autre. ⚠ ARMÉ DANS LA TABLE,
// OUVERT HORS D'ELLE : une cellule change la pile d'identifiants, et le
// surgissant ne s'y retrouverait pas.
struct MapLinkMenu {
  bool armed = false;
  std::string map;
  // La tête du menu : le nom tel que la cellule le montrait.
  std::string label;
};

// Ce que les cellules de carte d'une fenêtre ont demandé à cette image.
struct MapLinkAsk {
  // Le clic, et « Y aller » du menu, qui vaut le clic.
  std::string guide_map;
  // Le Maj+clic.
  std::string link_map;
  std::string hovered_map;
  // Une autre entrée du menu, et sa carte.
  ChatLinkGesture menu_gesture = ChatLinkGesture::kNothing;
  std::string menu_map;
};

}  // namespace ro::ui
