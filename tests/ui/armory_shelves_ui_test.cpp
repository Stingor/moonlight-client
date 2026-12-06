// LES DEUX ÉTAGÈRES DE L'ARMURERIE, VUES DE L'INTERFACE : le titre compte
// chacune sous son plafond, et l'Inventory ne propose pas d'envoyer à
// l'armurerie un objet dont l'étagère est pleine. Le dépôt par glisser est
// dans `armory_deposit_targets_test.cpp`, la place d'un set dans
// `armory_place_choices_test.cpp`.

#include <array>
#include <cstdint>
#include <span>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/ui_context.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kArmoryFrameSeconds;
using ro::test_support::kArmoryViewport;
using ro::ui::ArmoryTab;

namespace {

constexpr int kSampleSize = 14;
constexpr int kCostumeCount = 5;
constexpr int kCapacity = 3000;
constexpr std::uint16_t kCapSlot = 7;
constexpr std::uint32_t kCap = 2220;
// Le pas du balayage : plus fin qu'une case du sac, plus fin qu'une entrée du
// menu.
constexpr float kCellScanPixels = 8.0F;
constexpr float kMenuScanPixels = 2.0F;
// Les libellés non traduits : aucun catalogue n'est chargé.
constexpr const char* kToArmoryLabel = "Vers l'armurerie";
constexpr const char* kWearLabel = "Équiper";

// Un sac d'une case, une coiffe que l'armurerie prendrait, ouvert.
struct BagMenuProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = ro::test_support::PlainArmoryArt();
  ro::ui::InventoryWindowState state;
  ro::ui::InventoryWindowView view;
  std::array<ro::ui::InventoryCellView, 1> cells{};

  BagMenuProbe() {
    state.open = true;
    view.armory_accepts = true;
    cells[0] = ro::ui::InventoryCellView{
        .client_slot = kCapSlot, .name = "Coiffe", .amount = 1, .wearable = true};
    cells[0].armory_takes = true;
    cells[0].item_id = kCap;
  }

  void Frame() {
    ui.BeginFrame(kArmoryViewport, kArmoryFrameSeconds);
    static_cast<void>(
        ro::ui::DrawInventoryWindow(state, view, cells, ro::ui::InventoryTally{}, art));
    ui.EndFrame();
  }
};

// OUVRE LE MENU DE LA CASE par un clic droit, en balayant la fenêtre du sac
// jusqu'à tomber sur elle. Faux si aucun menu ne s'est ouvert.
[[nodiscard]] bool OpenCellMenu(BagMenuProbe& probe) {
  for (int frame = 0; frame < 4; ++frame) {
    probe.Frame();
  }
  const ImGuiWindow* const window = ImGui::FindWindowByName("###inventory");
  REQUIRE(window != nullptr);
  const ImVec2 from = window->Pos;
  const ImVec2 size = window->Size;
  ImGuiIO& io = ImGui::GetIO();
  for (float y = from.y + window->TitleBarHeight; y < from.y + size.y; y += kCellScanPixels) {
    for (float x = from.x; x < from.x + size.x; x += kCellScanPixels) {
      io.AddMousePosEvent(x, y);
      probe.Frame();
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
      probe.Frame();
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
      probe.Frame();
      if (!GImGui->OpenPopupStack.empty()) {
        probe.Frame();
        return true;
      }
    }
  }
  return false;
}

// LE MENU OUVERT PROPOSE-T-IL CETTE ENTRÉE : la survole-t-on en le balayant ?
[[nodiscard]] bool MenuOffers(BagMenuProbe& probe, const char* label) {
  REQUIRE_FALSE(GImGui->OpenPopupStack.empty());
  ImGuiWindow* const menu = GImGui->OpenPopupStack.back().Window;
  REQUIRE(menu != nullptr);
  const ImGuiID wanted = menu->GetID(label);
  const float middle_x = menu->Pos.x + menu->Size.x * 0.5F;
  for (float y = menu->Pos.y; y < menu->Pos.y + menu->Size.y; y += kMenuScanPixels) {
    ImGui::GetIO().AddMousePosEvent(middle_x, y);
    probe.Frame();
    if (GImGui->HoveredId == wanted) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("Armurerie, étagères : le titre compte chaque étagère sous son plafond",
          "[ui][armory][shelves]") {
  ArmoryProbe probe(kSampleSize, ArmoryTab::kPieces);
  for (int rank = 0; rank < kCostumeCount; ++rank) {
    probe.sample.pieces[static_cast<std::size_t>(rank)].costume = true;
  }
  probe.sample.view.piece_capacity = kCapacity;
  probe.sample.view.costume_capacity = kCapacity;
  probe.Settle();
  const std::string sets = std::to_string(ro::test_support::kSampleSetCount) + "/" +
                           std::to_string(ro::test_support::kSampleSetCapacity) + " sets";
  CHECK(probe.state.title ==
        "Armurerie  9/3000 pièces · 5/3000 costumes · " + sets + "###" + ro::ui::kArmoryWindowId);

  // Tant que la liste n'a pas dit le plafond des costumes, la partie costumes
  // ne s'écrit pas.
  probe.sample.view.costume_capacity = 0;
  probe.Settle();
  CHECK(probe.state.title ==
        "Armurerie  9/3000 pièces · " + sets + "###" + ro::ui::kArmoryWindowId);

  // Une fois la liste reçue, un plafond nul s'écrit : l'étagère est fermée.
  probe.sample.view.shelves_known = true;
  probe.Settle();
  CHECK(probe.state.title ==
        "Armurerie  9/3000 pièces · 5/0 costumes · " + sets + "###" + ro::ui::kArmoryWindowId);
  probe.sample.view.piece_capacity = 0;
  probe.Settle();
  CHECK(probe.state.title ==
        "Armurerie  9/0 pièces · 5/0 costumes · " + sets + "###" + ro::ui::kArmoryWindowId);
}

TEST_CASE("Armurerie, étagères : l'Inventory ne propose pas une étagère pleine",
          "[ui][armory][shelves]") {
  BagMenuProbe probe;
  SECTION("l'étagère a de la place") {
    REQUIRE(OpenCellMenu(probe));
    CHECK(MenuOffers(probe, kWearLabel));
    CHECK(MenuOffers(probe, kToArmoryLabel));
  }
  SECTION("l'étagère de l'objet est pleine") {
    const std::array<std::uint16_t, 1> full = {kCapSlot};
    probe.view.armory_full_slots = full;
    REQUIRE(OpenCellMenu(probe));
    // Le menu est bien celui de la case : il propose de l'équiper.
    CHECK(MenuOffers(probe, kWearLabel));
    CHECK_FALSE(MenuOffers(probe, kToArmoryLabel));
  }
}
