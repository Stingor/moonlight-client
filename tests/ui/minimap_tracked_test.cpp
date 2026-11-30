// LA MINIMAP ET CE QUE LE JOUEUR SUIT : la destination d'une quête ou d'une
// étape suivie se marque à la case de son PNJ, se nomme au survol, guide au
// clic, et s'éteint avec les marques de quête.

#include <array>
#include <cstddef>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/minimap_window.h"
#include "ro/ui/ui_context.h"

using ro::ui::MinimapAnswer;
using ro::ui::MinimapCell;
using ro::ui::MinimapTracked;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kPlainPiecePixels = 8.0F;
constexpr int kSettleFrames = 4;
constexpr int kMapCells = 100;
constexpr float kPlayerCell = 50.0F;
constexpr float kSidePixels = 220.0F;
constexpr MinimapCell kNpcCell{.x = 30, .y = 70};
// Un coin de carte sans rien dessus.
constexpr MinimapCell kEmptyCell{.x = 80, .y = 20};

[[nodiscard]] ro::ui::SkinArt PlainArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPlainPiecePixels, .height = kPlainPiecePixels});
  }
  return art;
}

struct TrackedProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = PlainArt();
  ro::ui::MinimapSettings settings;
  ro::ui::MinimapWindowState state;
  std::array<MinimapTracked, 1> tracked = {
      MinimapTracked{.cell = kNpcCell, .label = "Encounter in a Strange Land · Hisie"}};
  ro::ui::MinimapView view{.map_name = "ecl_tdun04",
                           .cells_width = kMapCells,
                           .cells_height = kMapCells,
                           .player_cell_x = kPlayerCell,
                           .player_cell_y = kPlayerCell,
                           .tracked = tracked};
  std::string logged;

  TrackedProbe() { settings.side_px = static_cast<int>(kSidePixels); }

  MinimapAnswer Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ImGui::LogToBuffer();
    MinimapAnswer answer = ro::ui::DrawMinimapWindow(settings, state, view, art);
    logged = ImGui::GetCurrentContext()->LogBuffer.c_str();
    ImGui::LogFinish();
    ui.EndFrame();
    return answer;
  }

  void Settle() {
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
  }

  // Le point de l'écran d'une cellule, au zoom 1 et sans image : la carte
  // remplit le carré, l'axe vertical inversé.
  [[nodiscard]] static ImVec2 CellPoint(MinimapCell cell) {
    const ImGuiWindow* window = ImGui::FindWindowByName("###minimap");
    REQUIRE(window != nullptr);
    const ImVec2 origin = window->DC.CursorStartPos;
    const auto cells = static_cast<float>(kMapCells);
    return {origin.x + static_cast<float>(cell.x) / cells * kSidePixels,
            origin.y + (cells - static_cast<float>(cell.y)) / cells * kSidePixels};
  }

  // Un clic gauche complet ; rend la première réponse qui guide.
  MinimapAnswer Click(ImVec2 at) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(at.x, at.y);
    static_cast<void>(Frame());
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    MinimapAnswer pressed = Frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    MinimapAnswer released = Frame();
    return pressed.guide_to.has_value() ? pressed : released;
  }
};

}  // namespace

TEST_CASE("Minimap : une destination suivie guide vers SA cellule au clic", "[ui][minimap]") {
  TrackedProbe probe;
  probe.Settle();
  const MinimapAnswer answer = probe.Click(TrackedProbe::CellPoint(kNpcCell));
  REQUIRE(answer.guide_to.has_value());
  CHECK(answer.guide_to->x == kNpcCell.x);
  CHECK(answer.guide_to->y == kNpcCell.y);
  // AILLEURS SUR LA CARTE, le clic ne guide nulle part.
  CHECK_FALSE(probe.Click(TrackedProbe::CellPoint(kEmptyCell)).guide_to.has_value());
}

TEST_CASE("Minimap : survolée, une destination suivie dit ce qu'elle sert", "[ui][minimap]") {
  TrackedProbe probe;
  probe.Settle();
  const ImVec2 at = TrackedProbe::CellPoint(kNpcCell);
  ImGui::GetIO().AddMousePosEvent(at.x, at.y);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.Frame());
  CHECK(probe.logged.find("Hisie") != std::string::npos);
}

TEST_CASE("Minimap : le réglage des quêtes éteint aussi les destinations suivies",
          "[ui][minimap]") {
  TrackedProbe probe;
  probe.settings.show_quests = false;
  probe.Settle();
  CHECK_FALSE(probe.Click(TrackedProbe::CellPoint(kNpcCell)).guide_to.has_value());
}
