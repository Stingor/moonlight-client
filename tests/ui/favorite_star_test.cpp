// L'ÉTOILE D'UN FAVORI SE REMPLIT SANS DÉBORDER : ses creux restent vides.
//
// Ce qui se vérifie est la GÉOMÉTRIE du remplissage — ses triangles —, sur une
// liste de dessin seule.

#include "ro/ui/favorite_star.h"

#include <cmath>
#include <cstddef>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "support/lone_draw_list.h"

using ro::test::LoneDrawList;
using ro::ui::DrawFavoriteStar;
using ro::ui::kFavoriteStarBody;

namespace {

constexpr ImVec2 kCenter(100.0F, 100.0F);
// Grande, pour que le creux soit loin de tout trait.
constexpr float kRadius = 50.0F;
constexpr float kHalfTurn = 3.14159265358979F;
// Une branche sur dix sommets : un dixième de tour, soit un cinquième de demi-tour.
constexpr float kVertexTurn = kHalfTurn / 5.0F;

// Le sommet de rang `rank`, en partant de la pointe du haut, dans le sens des
// aiguilles d'une montre.
[[nodiscard]] ImVec2 StarVertex(int rank) {
  const float angle = static_cast<float>(rank) * kVertexTurn - kHalfTurn * 0.5F;
  const float reach = rank % 2 == 0 ? kRadius : kRadius * 0.5F;
  return {kCenter.x + std::cos(angle) * reach, kCenter.y + std::sin(angle) * reach};
}

[[nodiscard]] float Cross(ImVec2 from, ImVec2 to, ImVec2 point) {
  return (to.x - from.x) * (point.y - from.y) - (to.y - from.y) * (point.x - from.x);
}

[[nodiscard]] bool Inside(ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 point) {
  const float ab = Cross(a, b, point);
  const float bc = Cross(b, c, point);
  const float ca = Cross(c, a, point);
  return (ab >= 0.0F && bc >= 0.0F && ca >= 0.0F) || (ab <= 0.0F && bc <= 0.0F && ca <= 0.0F);
}

// LE CORPS DORÉ COUVRE-T-IL CE POINT ? Seuls ses triangles comptent, pas ceux
// du contour.
[[nodiscard]] bool BodyCovers(const ImDrawList& drawn, ImVec2 point) {
  for (std::size_t rank = 0; rank + 2 < static_cast<std::size_t>(drawn.IdxBuffer.Size);
       rank += 3) {
    const ImDrawVert& a = drawn.VtxBuffer[drawn.IdxBuffer[static_cast<int>(rank)]];
    const ImDrawVert& b = drawn.VtxBuffer[drawn.IdxBuffer[static_cast<int>(rank + 1)]];
    const ImDrawVert& c = drawn.VtxBuffer[drawn.IdxBuffer[static_cast<int>(rank + 2)]];
    if (a.col == kFavoriteStarBody && b.col == kFavoriteStarBody && c.col == kFavoriteStarBody &&
        Inside(a.pos, b.pos, c.pos, point)) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("L'étoile d'un favori remplit son corps, pas ses creux", "[ui][favorites]") {
  LoneDrawList bench;
  DrawFavoriteStar(&bench.into, kCenter, kRadius);
  CHECK(BodyCovers(bench.into, kCenter));
  // LES DEUX CREUX QUI BORDENT LA POINTE DU HAUT : entre elle, le sommet
  // rentrant voisin et la pointe suivante, de chaque côté.
  const auto notch = [](int tip, int inner, int next) {
    const ImVec2 a = StarVertex(tip);
    const ImVec2 b = StarVertex(inner);
    const ImVec2 c = StarVertex(next);
    return ImVec2((a.x + b.x + c.x) / 3.0F, (a.y + b.y + c.y) / 3.0F);
  };
  constexpr int kTop = 0;
  CHECK_FALSE(BodyCovers(bench.into, notch(kTop, 1, 2)));
  CHECK_FALSE(BodyCovers(bench.into, notch(kTop, -1, -2)));
}
