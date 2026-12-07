// LA LÉGENDE DU PIED DE L'ARMURERIE se replie et se rouvre par son bouton.

#include <optional>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kSweepStepPixels;
using ro::ui::ArmoryTab;

namespace {

constexpr int kSmallSample = 14;
// La bande du pied, depuis le bas de la fenêtre, et le pas d'un balayage.
constexpr float kFooterBandPixels = 30.0F;
constexpr float kClickStepPixels = 6.0F;

// CLIQUE LE BOUTON DE LA LÉGENDE : le pied, balayé de gauche à droite et de bas
// en haut, jusqu'à ce qu'un clic la renverse. Rend l'endroit du clic.
std::optional<ImVec2> ClickFold(ArmoryProbe& probe) {
  const ImGuiWindow& window = ArmoryProbe::Window();
  const bool before = probe.state.legend_shown;
  const float bottom = window.Pos.y + window.Size.y;
  for (float y = bottom - 1.0F; y > bottom - kFooterBandPixels; y -= kSweepStepPixels) {
    for (float x = window.Pos.x; x < window.Pos.x + window.Size.x; x += kClickStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      if (GImGui->HoveredId == 0) {
        continue;
      }
      static_cast<void>(probe.Click());
      if (probe.state.legend_shown != before) {
        return ImVec2(x, y);
      }
    }
  }
  return std::nullopt;
}

}  // namespace

TEST_CASE("Armurerie : la légende du pied se replie et se rouvre", "[ui][armory]") {
  for (const ArmoryTab tab : {ArmoryTab::kSets, ArmoryTab::kPieces}) {
    ArmoryProbe probe(kSmallSample, tab);
    probe.Settle();
    REQUIRE(probe.state.legend_shown);
    REQUIRE(ClickFold(probe).has_value());
    CHECK_FALSE(probe.state.legend_shown);
    // REPLIÉE, son bouton reste au pied pour la rouvrir.
    probe.Settle();
    REQUIRE(ClickFold(probe).has_value());
    CHECK(probe.state.legend_shown);
  }
}
