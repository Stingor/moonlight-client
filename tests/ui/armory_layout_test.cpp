// LA MISE EN PAGE DE L'ARMURERIE, dessinée hors jeu sur une armurerie d'essai.
//
// Ce qui se vérifie sans écran : à la taille d'une capture du joueur comme à
// la taille minimale, rien de ce que l'onglet pose ne descend sous le haut du
// pied de la fenêtre, où la légende se dessine — même quand une police plus
// grande ne laisse plus la place qu'il faut : la fenêtre grandit alors.

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/skin_widgets.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryTab;

namespace {

constexpr int kSmallSample = 11;
// La taille de la fenêtre sur la capture du joueur, en pixels d'écran.
constexpr ImVec2 kCaptureSize(690.0F, 590.0F);
// UN HABILLAGE PLUS GRAND : une police deux fois plus grande, et des pièces
// d'art de la hauteur de celles du jeu. À la taille minimale, la table
// n'aurait plus que son plancher de quatre pixels.
constexpr float kLargeFontScale = 2.0F;
constexpr float kLargeArtPixels = 22.0F;
// Une ligne d'avis, posée au-dessus des onglets.
constexpr std::string_view kNotice = "Une pièce rangée dans l'armurerie.";

// Le bas de ce que la fenêtre a posé, et le haut de son pied.
struct Bottoms {
  float content = 0.0F;
  float footer_top = 0.0F;
};

[[nodiscard]] Bottoms Measure(ArmoryProbe& probe, ImVec2 size) {
  probe.also = [size] { ImGui::SetWindowSize("###armory", size); };
  probe.Settle();
  probe.also = nullptr;
  const ImGuiWindow& window = ArmoryProbe::Window();
  return {.content = window.DC.CursorMaxPos.y,
          .footer_top = window.Pos.y + window.Size.y - ro::ui::SkinFooterHeight(probe.art)};
}

}  // namespace

TEST_CASE("Armurerie : rien ne descend sous le pied de la fenêtre", "[ui][armory]") {
  for (const float font_scale : {1.0F, kLargeFontScale}) {
    for (const ArmoryTab tab : {ArmoryTab::kSets, ArmoryTab::kPieces, ArmoryTab::kOnMe}) {
      for (const bool noticed : {false, true}) {
        ArmoryProbe probe(kSmallSample, tab);
        // Chaque sonde a son contexte : la police ne survit pas à l'essai.
        ImGui::GetIO().FontGlobalScale = font_scale;
        if (font_scale != 1.0F) {
          for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
            probe.art.Set(
                static_cast<ro::render::SkinPiece>(rank),
                ro::ui::SkinImage{.id = 1, .width = kLargeArtPixels, .height = kLargeArtPixels});
          }
        }
        if (noticed) {
          probe.sample.view.notice = kNotice;
        }
        const ImVec2 least(ro::ui::kArmoryLeastWidthPixels, ro::ui::kArmoryLeastHeightPixels);
        for (const ImVec2 size : {kCaptureSize, least}) {
          CAPTURE(font_scale, static_cast<int>(tab), noticed, size.x, size.y);
          const Bottoms bottoms = Measure(probe, size);
          CHECK(bottoms.content <= bottoms.footer_top);
        }
      }
    }
  }
}
