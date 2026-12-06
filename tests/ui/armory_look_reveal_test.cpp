// LE PANNEAU DE RÉVÉLATION de l'armurerie, dessiné hors jeu sur une vue
// d'essai : il se montre par-dessus n'importe quel onglet, sa vignette suit le
// fondu de la silhouette à la couleur, et un clic sur lui — et sur lui seul —
// le ferme.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryLookRevealView;
using ro::ui::ArmoryTab;

namespace {

constexpr int kPieceCount = 14;
constexpr std::uint32_t kLookItem = 19'500;
// La texture du pantin révélé : aucune autre ne la porte.
constexpr std::uint32_t kLookTexture = 0x5EE7;
constexpr float kVignetteWidth = 64.0F;
constexpr float kVignetteHeight = 96.0F;
constexpr int kTotalLooks = 2820;
constexpr ImU32 kUntinted = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kChannelMask = 0xFFU;
// À mi-fondu, depuis le teint de silhouette (0, 0, 0, 150) : à mi-chemin de
// 255, arrondi.
constexpr ImU32 kHalfwayRed = 128U;
constexpr ImU32 kHalfwayAlpha = 203U;

// Un look révélé, au fondu `colour`, et la vue qui le montre.
struct Revealed {
  explicit Revealed(float colour) {
    look.look.item_id = kLookItem;
    look.look.name = "Chapeau de lune";
    look.look.acquired = true;
    look.look.vignette = ro::ui::SkinImage{.id = static_cast<ImTextureID>(kLookTexture),
                                           .width = kVignetteWidth,
                                           .height = kVignetteHeight};
    look.rank = 37;
    look.colour = colour;
  }
  [[nodiscard]] ro::ui::ArmoryRevealView View() const {
    return ro::ui::ArmoryRevealView{.looks = std::span<const ArmoryLookRevealView>(&look, 1),
                                    .total = kTotalLooks,
                                    .notice = "Nouveau dans la collection : Chapeau de lune."};
  }
  ArmoryLookRevealView look;
};

// LES SOMMETS posés avec la texture du look à la dernière image.
[[nodiscard]] std::vector<ImDrawVert> VerticesOfLook() {
  std::vector<ImDrawVert> vertices;
  const ImDrawData* const data = ImGui::GetDrawData();
  REQUIRE(data != nullptr);
  for (const ImDrawList* list : data->CmdLists) {
    for (const ImDrawCmd& command : list->CmdBuffer) {
      if (command.UserCallback != nullptr || command.TexRef._TexData != nullptr ||
          command.TexRef._TexID != static_cast<ImTextureID>(kLookTexture)) {
        continue;
      }
      for (unsigned element = 0; element < command.ElemCount; ++element) {
        const ImDrawIdx index = list->IdxBuffer[static_cast<int>(command.IdxOffset + element)];
        vertices.push_back(list->VtxBuffer[static_cast<int>(command.VtxOffset + index)]);
      }
    }
  }
  return vertices;
}

[[nodiscard]] bool AllTinted(const std::vector<ImDrawVert>& vertices, ImU32 wanted) {
  if (vertices.empty()) {
    return false;
  }
  for (const ImDrawVert& vertex : vertices) {
    if (vertex.col != wanted) {
      return false;
    }
  }
  return true;
}

// Le milieu de la vignette révélée, là où le joueur cliquerait.
[[nodiscard]] ImVec2 MiddleOfLook() {
  const std::vector<ImDrawVert> vertices = VerticesOfLook();
  REQUIRE_FALSE(vertices.empty());
  constexpr float kFar = std::numeric_limits<float>::max();
  ImRect drawn(ImVec2(kFar, kFar), ImVec2(-kFar, -kFar));
  for (const ImDrawVert& vertex : vertices) {
    drawn.Add(vertex.pos);
  }
  return drawn.GetCenter();
}

// LE BORD DU PANNEAU, relu dans la liste de dessin : l'épaisseur du trait à
// gauche, et la hauteur où sa ligne droite commence sous le coin arrondi.
struct EdgeMeasure {
  float thickness = 0.0F;
  float corner = 0.0F;
};

[[nodiscard]] EdgeMeasure MeasureEdge() {
  // La couleur du bord, sans son opacité : la frange lissée la fait varier.
  constexpr ImU32 kEdgeRgb = IM_COL32(214, 170, 60, 0);
  constexpr float kSameColumn = 0.01F;
  // Les sommets d'un même point du trait : le point d'arc n'est pas tout à fait
  // horizontal, et ses voisins sont à plusieurs pixels.
  constexpr float kSamePoint = 1.0F;
  std::vector<ImVec2> edge;
  const ImDrawData* const data = ImGui::GetDrawData();
  REQUIRE(data != nullptr);
  for (const ImDrawList* list : data->CmdLists) {
    for (const ImDrawVert& vertex : list->VtxBuffer) {
      if ((vertex.col & ~IM_COL32_A_MASK) == kEdgeRgb) {
        edge.push_back(vertex.pos);
      }
    }
  }
  REQUIRE_FALSE(edge.empty());
  constexpr float kFar = std::numeric_limits<float>::max();
  ImRect bounds(ImVec2(kFar, kFar), ImVec2(-kFar, -kFar));
  for (const ImVec2& at : edge) {
    bounds.Add(at);
  }
  // Le point le plus à gauche du côté gauche, le plus haut : là où la ligne
  // droite quitte le coin. Son trait y est presque horizontal.
  float start_y = kFar;
  for (const ImVec2& at : edge) {
    if (at.x - bounds.Min.x < kSameColumn) {
      start_y = std::min(start_y, at.y);
    }
  }
  float inner_x = bounds.Min.x;
  for (const ImVec2& at : edge) {
    if (std::abs(at.y - start_y) < kSamePoint && at.x < bounds.GetCenter().x) {
      inner_x = std::max(inner_x, at.x);
    }
  }
  return EdgeMeasure{.thickness = inner_x - bounds.Min.x, .corner = start_y - bounds.Min.y};
}

}  // namespace

TEST_CASE("Révélation : le bord et ses coins suivent l'échelle de l'interface",
          "[ui][armory][looks]") {
  // Le trait d'origine fait 2 pixels, son coin 5 : à l'échelle 2, le trait
  // gagne 2 pixels, et la ligne droite commence 5 + 1 pixels plus bas.
  constexpr float kThicknessGain = 2.0F;
  constexpr float kCornerGain = 6.0F;
  constexpr float kTolerance = 0.25F;
  const Revealed revealed(1.0F);
  std::array<EdgeMeasure, 2> measured;
  for (const int scale : {1, 2}) {
    ArmoryProbe probe(kPieceCount, ArmoryTab::kPieces);
    probe.ui.SetInterfaceScale(static_cast<float>(scale));
    probe.sample.view.reveal = revealed.View();
    probe.Settle();
    measured[static_cast<std::size_t>(scale - 1)] = MeasureEdge();
  }
  CAPTURE(measured[0].thickness, measured[1].thickness, measured[0].corner, measured[1].corner);
  CHECK(std::abs(measured[1].thickness - measured[0].thickness - kThicknessGain) < kTolerance);
  CHECK(std::abs(measured[1].corner - measured[0].corner - kCornerGain) < kTolerance);
}

TEST_CASE("Révélation : le panneau se montre par-dessus n'importe quel onglet",
          "[ui][armory][looks]") {
  const Revealed revealed(1.0F);
  for (const ArmoryTab tab : {ArmoryTab::kPieces, ArmoryTab::kSets, ArmoryTab::kOnMe}) {
    ArmoryProbe probe(kPieceCount, tab);
    probe.sample.view.reveal = revealed.View();
    probe.Settle();
    CHECK(probe.state.tab == tab);
    CHECK(AllTinted(VerticesOfLook(), kUntinted));
  }
}

TEST_CASE("Révélation : sans look révélé, rien ne se montre", "[ui][armory][looks]") {
  ArmoryProbe probe(kPieceCount, ArmoryTab::kPieces);
  probe.Settle();
  CHECK(VerticesOfLook().empty());
}

TEST_CASE("Révélation : la vignette suit le fondu, de la silhouette à la couleur",
          "[ui][armory][looks]") {
  CHECK(ro::ui::ArmoryLookFadeTint(0.0F) == ro::ui::kArmoryLookSilhouetteTint);
  CHECK(ro::ui::ArmoryLookFadeTint(1.0F) == kUntinted);
  const ImU32 halfway = ro::ui::ArmoryLookFadeTint(0.5F);
  CHECK(halfway != ro::ui::kArmoryLookSilhouetteTint);
  CHECK(halfway != kUntinted);
  // Chaque composante est à mi-chemin : le noir s'éclaircit, l'opacité monte.
  CHECK(((halfway >> IM_COL32_R_SHIFT) & kChannelMask) == kHalfwayRed);
  CHECK(((halfway >> IM_COL32_A_SHIFT) & kChannelMask) == kHalfwayAlpha);

  for (const float colour : {0.0F, 0.5F, 1.0F}) {
    ArmoryProbe probe(kPieceCount, ArmoryTab::kPieces);
    const Revealed revealed(colour);
    probe.sample.view.reveal = revealed.View();
    probe.Settle();
    CHECK(AllTinted(VerticesOfLook(), ro::ui::ArmoryLookFadeTint(colour)));
  }
}

TEST_CASE("Révélation : un clic sur le panneau le ferme, un clic ailleurs non",
          "[ui][armory][looks]") {
  ArmoryProbe probe(kPieceCount, ArmoryTab::kPieces);
  const Revealed revealed(1.0F);
  probe.sample.view.reveal = revealed.View();
  probe.Settle();

  const ImGuiWindow& window = ArmoryProbe::Window();
  // Le titre de la fenêtre : loin du panneau, et sans geste.
  static_cast<void>(probe.MoveTo(ImVec2(window.Pos.x + window.Size.x * 0.5F, window.Pos.y + 4.0F)));
  CHECK_FALSE(probe.Click().reveal_closed);

  static_cast<void>(probe.MoveTo(MiddleOfLook()));
  CHECK(probe.Click().reveal_closed);
}

TEST_CASE("Révélation : le rang se lit dans la collection et le surplus en costumes",
          "[ui][armory][looks]") {
  CHECK(ro::ui::ArmoryLookRankLabel(37, kTotalLooks) == "Collection 37 / 2820");
  CHECK(ro::ui::ArmoryLookMoreLabel(1) == "+1 costume");
  CHECK(ro::ui::ArmoryLookMoreLabel(3) == "+3 costumes");
}
