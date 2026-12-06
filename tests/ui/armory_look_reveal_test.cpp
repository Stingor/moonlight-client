// LE PANNEAU DE RÉVÉLATION de l'armurerie, dessiné hors jeu sur une vue
// d'essai : il se montre par-dessus n'importe quel onglet, sa vignette suit le
// fondu de la silhouette à la couleur, et un clic sur lui — et sur lui seul —
// le ferme.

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
                                    .notice = "Look ouvert : Chapeau de lune."};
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

}  // namespace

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
