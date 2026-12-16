#pragma once

#include <optional>

#include "ro/ui/skin_art.h"

namespace ro::ui {

// LA PARTIE EST GAGNÉE : s'arrêter là, ou continuer dans la Nuit sans fin.
// Tout ce que la victoire rapporte est déjà versé quand la fenêtre paraît, et
// elle le dit.
//
// Seul, elle attend le joueur aussi longtemps qu'il faut. En équipe, c'est un
// vote : les voix de chaque côté, la sienne, et le temps qu'il reste. Un clic
// peut encore changer sa voix.

struct SurvivorsNightView {
  bool accepts_input = false;
  // EN COOP, le vote ; sans votants, le choix est celui du joueur seul.
  int voters = 0;
  int votes_go = 0;
  int votes_end = 0;
  std::optional<bool> my_vote;  // continuer, ou terminer
  float time_left = 0.0F;       // de 1 à 0
};

// Continuer, ou terminer ; rien tant que le joueur n'a pas cliqué.
[[nodiscard]] std::optional<bool> DrawSurvivorsNightWindow(const SurvivorsNightView& view,
                                                           const SkinArt& art);

}  // namespace ro::ui
