#pragma once

#include <imgui.h>

// LA PASTILLE D'UNE NOUVEAUTÉ : un rond rouge cerné de blanc, comme une
// notification.
//
// ⚠ UNE SEULE FORME POUR TOUTE L'INTERFACE. Le joueur apprend ce signe une fois
// — « il y a du neuf ici » —, et deux rouges ou deux cernes voisins lui feraient
// chercher ce qui les distingue.
//
// En-tête PRIVÉ : il vit dans `src/` et non dans `include/`, parce que personne
// hors de cette bibliothèque n'a à peindre une pastille.
namespace ro::ui {

// Son rayon et son cerne, en pixels d'interface à l'échelle 1.
inline constexpr float kNoticeDotRadiusPixels = 4.0F;
inline constexpr float kNoticeDotRingPixels = 1.0F;
inline constexpr ImU32 kNoticeDotFill = IM_COL32(220, 50, 40, 255);
inline constexpr ImU32 kNoticeDotRing = IM_COL32(255, 255, 255, 255);

// Peint la pastille DANS le coin haut-droit `corner` de ce qui la porte : elle
// ne déborde pas sur la voisine, et le cadre de son porteur ne la rogne pas.
inline void PaintNoticeDot(ImDrawList* into, ImVec2 corner, float scale) {
  const float radius = kNoticeDotRadiusPixels * scale;
  const float ring = kNoticeDotRingPixels * scale;
  const ImVec2 center(corner.x - radius - ring, corner.y + radius + ring);
  into->AddCircleFilled(center, radius + ring, kNoticeDotRing);
  into->AddCircleFilled(center, radius, kNoticeDotFill);
}

}  // namespace ro::ui
