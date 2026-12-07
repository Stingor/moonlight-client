#pragma once

// L'ÉTOILE D'UN FAVORI, la même partout où un objet la montre : la ligne d'un
// storage, la colonne des favoris de l'armurerie.

#include <array>
#include <cmath>

#include <imgui.h>

namespace ro::ui {

// ⚠ DESSINÉE ET NON PEINTE : l'installation n'a pas d'image d'étoile à cette
// taille. Cinq branches, un contour sombre pour qu'elle se détache d'une icône
// claire.
inline constexpr ImU32 kFavoriteStarBody = IM_COL32(255, 205, 40, 255);
inline constexpr ImU32 kFavoriteStarEdge = IM_COL32(60, 40, 0, 220);
inline constexpr float kFavoriteStarRadius = 5.0F;

// Pleine : le corps doré et son contour. Creuse : le contour seul, de la
// couleur donnée — la place d'une étoile qu'on peut poser.
inline void DrawFavoriteStar(ImDrawList* into, ImVec2 center, float radius, bool filled = true,
                             ImU32 hollow_edge = kFavoriteStarEdge) {
  constexpr int kStarPoints = 5;
  // Le creux d'une étoile à cinq branches : la moitié du rayon, à peu de chose
  // près — c'est ce rapport qui la fait lire comme une étoile et non comme une
  // fleur.
  constexpr float kStarInnerRatio = 0.5F;
  constexpr float kHalfTurn = 3.14159265358979F;
  // ⚠ LA PREMIÈRE POINTE EN HAUT : un quart de tour en arrière, sinon l'étoile
  // est posée sur la pointe et se lit de travers.
  constexpr float kQuarterTurn = kHalfTurn * 0.5F;
  std::array<ImVec2, kStarPoints * 2> points{};
  for (int rank = 0; rank < kStarPoints * 2; ++rank) {
    const float angle = static_cast<float>(rank) * kHalfTurn / kStarPoints - kQuarterTurn;
    const float reach = rank % 2 == 0 ? radius : radius * kStarInnerRatio;
    points[static_cast<std::size_t>(rank)] =
        ImVec2(center.x + std::cos(angle) * reach, center.y + std::sin(angle) * reach);
  }
  // 🔴 CONCAVE : un remplissage convexe s'étale en éventail depuis la pointe du
  // haut et peint les deux creux qui la bordent.
  if (filled) {
    into->AddConcavePolyFilled(points.data(), static_cast<int>(points.size()), kFavoriteStarBody);
  }
  into->AddPolyline(points.data(), static_cast<int>(points.size()),
                    filled ? kFavoriteStarEdge : hollow_edge, ImDrawFlags_Closed, 1.0F);
}

}  // namespace ro::ui
