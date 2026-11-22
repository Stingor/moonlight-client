// LA RETOUCHE D'UNE QUÊTE, dessinée hors écran : la saisie se remplit de la
// vue à l'ouverture, « Enregistrer » le demande, et une vue d'une autre quête
// ne dessine rien.

#include "ro/ui/quest_editor_window.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/ui_context.h"

using ro::ui::QuestEditorAnswer;
using ro::ui::QuestEditorState;
using ro::ui::QuestEditorView;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kPlainPiecePixels = 8.0F;
constexpr int kSettleFrames = 4;
constexpr float kScanStep = 3.0F;
constexpr std::uint32_t kQuestId = 2147;
constexpr std::uint32_t kOtherQuestId = 2148;

[[nodiscard]] ro::ui::SkinArt PlainArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPlainPiecePixels, .height = kPlainPiecePixels});
  }
  return art;
}

struct EditorProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = PlainArt();
  QuestEditorState state;
  QuestEditorView view{.quest_id = kQuestId,
                       .known = true,
                       .title = "Attitude to the New World",
                       .summary = "1 Strong Vine",
                       .description = "Defeat <MOBL>1988:0:Nepenthes</MOBL>.\nCome back."};

  EditorProbe() { ro::ui::OpenQuestEditor(state, kQuestId); }

  QuestEditorAnswer Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    const QuestEditorAnswer answer = ro::ui::DrawQuestEditor(state, view, art);
    ui.EndFrame();
    return answer;
  }

  void Settle() {
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
  }
};

[[nodiscard]] ImGuiWindow* EditorWindow() {
  for (ImGuiWindow* window : GImGui->Windows) {
    if (window->Active &&
        std::string_view(window->Name).find(ro::ui::kQuestEditorId) != std::string_view::npos) {
      return window;
    }
  }
  return nullptr;
}

// Balaie la fenêtre jusqu'à survoler l'élément `id`.
[[nodiscard]] std::optional<ImVec2> FindHovered(EditorProbe& probe, const ImGuiWindow& window,
                                                ImGuiID id) {
  ImGuiIO& io = ImGui::GetIO();
  for (float y = window.Pos.y + 1.0F; y < window.Pos.y + window.Size.y; y += kScanStep) {
    for (float x = window.Pos.x + 1.0F; x < window.Pos.x + window.Size.x; x += kScanStep * 2.0F) {
      io.AddMousePosEvent(x, y);
      static_cast<void>(probe.Frame());
      if (GImGui->HoveredId == id) {
        return ImVec2(x, y);
      }
    }
  }
  return std::nullopt;
}

}  // namespace

TEST_CASE("Retouche de quête : la saisie se remplit de la vue à l'ouverture", "[ui][quetes]") {
  EditorProbe probe;
  probe.Settle();
  REQUIRE(EditorWindow() != nullptr);
  CHECK(std::string_view(probe.state.title.data()) == probe.view.title);
  CHECK(std::string_view(probe.state.summary.data()) == probe.view.summary);
  CHECK(std::string_view(probe.state.description.data()) == probe.view.description);
  CHECK(probe.state.filled);
}

TEST_CASE("Retouche de quête : « Enregistrer » le demande", "[ui][quetes]") {
  EditorProbe probe;
  probe.Settle();
  ImGuiWindow* window = EditorWindow();
  REQUIRE(window != nullptr);
  const std::optional<ImVec2> save = FindHovered(probe, *window, window->GetID("Enregistrer"));
  REQUIRE(save.has_value());
  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  const QuestEditorAnswer pressed = probe.Frame();
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  const QuestEditorAnswer released = probe.Frame();
  CHECK((pressed.save || released.save));
  CHECK_FALSE((pressed.forget || released.forget));
}

TEST_CASE("Retouche de quête : la vue d'une autre quête ne dessine rien", "[ui][quetes]") {
  EditorProbe probe;
  probe.view.quest_id = kOtherQuestId;
  probe.Settle();
  CHECK(EditorWindow() == nullptr);
  CHECK_FALSE(probe.state.filled);
}
