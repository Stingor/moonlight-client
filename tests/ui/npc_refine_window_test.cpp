// LA FENÊTRE D'AFFINAGE : fermée, rien ; ouverte, le cadre du jeu se dessine, et
// ses boutons rendent leur intention — sauf quand une demande attend.

#include "ro/ui/npc_refine_window.h"

#include <array>
#include <cstdint>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/ui_context.h"

using ro::ui::NpcRefineView;
using ro::ui::NpcRefineWindowAction;
using ro::ui::NpcRefineWindowState;
using ro::ui::RefineMaterialView;
using ro::ui::RefinePhase;
using ro::ui::RefinePieceView;
using ro::ui::SkinImage;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr int kSettleFrames = 3;
constexpr std::uint16_t kSwordSlot = 12;
constexpr std::uint32_t kChoiceSeq = 7;
// La barre de titre du jeu, comprise dans ses mesures.
constexpr float kTitlePixels = 17.0F;
// Le bouton Affiner du cadre, et son image.
constexpr float kRefineLeft = 84.0F;
constexpr float kRefineTop = 262.0F;
constexpr float kRefineWidth = 96.0F;
constexpr float kRefineHeight = 40.0F;
// La deuxième case de minerai.
constexpr float kSecondSlotX = 11.0F + 49.0F + 20.0F;
constexpr float kSlotY = 55.0F + 20.0F;
// Une texture quelconque : rien ne se rend dans un essai.
constexpr ImTextureID kFakeTexture = 1;

struct Probe {
  ro::ui::UiContext ui;
  const ro::ui::SkinArt art;
  NpcRefineWindowState state;
  std::array<RefineMaterialView, 2> materials{
      RefineMaterialView{.item = {.item_id = 984, .name = "Oridecon"}, .owned = 2, .needed = 1},
      RefineMaterialView{
          .item = {.item_id = 7620, .name = "Enriched Oridecon"}, .owned = 1, .needed = 1}};
  std::array<RefinePieceView, 1> pieces{RefinePieceView{
      .client_slot = kSwordSlot, .item = {.item_id = 1116, .name = "+7 Sword"}, .chosen = true}};
  NpcRefineView view;

  Probe() {
    ro::ui::OpenNpcRefineOn(state, 1);
    view.phase = RefinePhase::kReady;
    view.materials = materials;
    view.chosen_material = 0;
    view.piece = pieces[0].item;
    view.piece_slot = kSwordSlot;
    view.headline = "Succès";
    view.headline_rate = "40%";
    view.caption = "+7 Sword";
    view.refine_lit = true;
    view.refine_cost = "20,000";
    view.refine_label = "Affiner";
    view.cancel_label = "Annuler";
    view.pieces_title = "Pièces";
    view.pieces = pieces;
    view.choice_seq = kChoiceSeq;
    const SkinImage button{.id = kFakeTexture, .width = kRefineWidth, .height = kRefineHeight};
    view.art.refine_button = {button, button, button};
  }

  NpcRefineWindowAction Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    NpcRefineWindowAction action = ro::ui::DrawNpcRefineWindow(state, view, art);
    ui.EndFrame();
    return action;
  }

  void Settle() {
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      static_cast<void>(Frame());
    }
  }

  // Un clic en ce point, mesuré en pixels d'art depuis le coin du cadre. Rend
  // ce que l'appui et le relâché ont demandé ensemble.
  NpcRefineWindowAction ClickAt(float art_x, float art_y) {
    const ImGuiWindow* window = Window();
    REQUIRE(window != nullptr);
    const float origin_y = window->Pos.y + window->TitleBarHeight - kTitlePixels;
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(window->Pos.x + art_x, origin_y + art_y);
    static_cast<void>(Frame());
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    NpcRefineWindowAction asked = Frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    const NpcRefineWindowAction released = Frame();
    asked.refine = asked.refine || released.refine;
    asked.pick_material = asked.pick_material >= 0 ? asked.pick_material : released.pick_material;
    asked.choice_seq = asked.choice_seq != 0 ? asked.choice_seq : released.choice_seq;
    return asked;
  }

  [[nodiscard]] static const ImGuiWindow* Window() {
    for (ImGuiWindow* window : GImGui->Windows) {
      const std::string_view name(window->Name);
      if (window->WasActive && name.find("###npc_refine") != std::string_view::npos &&
          name.find('/') == std::string_view::npos) {
        return window;
      }
    }
    return nullptr;
  }
};

}  // namespace

TEST_CASE("Fenêtre d'affinage : fermée, elle ne dessine rien", "[ui][npc_refine]") {
  Probe probe;
  probe.state.open = false;
  const NpcRefineWindowAction action = probe.Frame();
  CHECK(Probe::Window() == nullptr);
  CHECK_FALSE(action.close);
}

TEST_CASE("Fenêtre d'affinage : Affiner rend la demande et le rang du choix", "[ui][npc_refine]") {
  Probe probe;
  probe.Settle();
  REQUIRE(Probe::Window() != nullptr);
  const NpcRefineWindowAction asked =
      probe.ClickAt(kRefineLeft + kRefineWidth / 2.0F, kRefineTop + kRefineHeight / 2.0F);
  CHECK(asked.refine);
  CHECK(asked.choice_seq == kChoiceSeq);
}

TEST_CASE("Fenêtre d'affinage : une demande en attente retient tout", "[ui][npc_refine]") {
  Probe probe;
  probe.view.held = true;
  probe.Settle();
  const NpcRefineWindowAction asked =
      probe.ClickAt(kRefineLeft + kRefineWidth / 2.0F, kRefineTop + kRefineHeight / 2.0F);
  CHECK_FALSE(asked.refine);
  const NpcRefineWindowAction slot = probe.ClickAt(kSecondSlotX, kSlotY);
  CHECK(slot.pick_material == -1);
}

TEST_CASE("Fenêtre d'affinage : une case de minerai se choisit", "[ui][npc_refine]") {
  Probe probe;
  probe.Settle();
  const NpcRefineWindowAction asked = probe.ClickAt(kSecondSlotX, kSlotY);
  CHECK(asked.pick_material == 1);
}

TEST_CASE("Fenêtre d'affinage : le volet se replie et la fenêtre rétrécit", "[ui][npc_refine]") {
  Probe probe;
  probe.Settle();
  const float unfolded = Probe::Window()->Size.x;
  probe.state.pieces_folded = true;
  probe.Settle();
  CHECK(Probe::Window()->Size.x < unfolded);
}
