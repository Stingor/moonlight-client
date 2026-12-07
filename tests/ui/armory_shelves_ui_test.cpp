// LES DEUX ÉTAGÈRES DE L'ARMURERIE, VUES DE L'INTERFACE : une jauge compte
// chacune sous son plafond, et change de couleur à son approche, sous un
// titre court ; et l'Inventory ne propose pas d'envoyer à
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
using ro::ui::ArmoryGaugeKind;
using ro::ui::ArmoryGaugeTone;
using ro::ui::ArmoryGaugeView;
using ro::ui::ArmoryTab;

namespace {

constexpr int kSampleSize = 14;
constexpr int kCostumeCount = 5;
constexpr int kCapacity = 3000;
// Neuf pièces : sous dix, elles passent le seuil d'approche ; sous neuf, elles
// remplissent l'étagère.
constexpr int kNearCapacity = 10;
constexpr int kFullCapacity = 9;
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

  ro::ui::InventoryWindowAction Frame() {
    ui.BeginFrame(kArmoryViewport, kArmoryFrameSeconds);
    ro::ui::InventoryWindowAction action =
        ro::ui::DrawInventoryWindow(state, view, cells, ro::ui::InventoryTally{}, art);
    ui.EndFrame();
    return action;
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
      static_cast<void>(probe.Frame());
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
      static_cast<void>(probe.Frame());
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
      static_cast<void>(probe.Frame());
      if (!GImGui->OpenPopupStack.empty()) {
        probe.Frame();
        return true;
      }
    }
  }
  return false;
}

// ALT + CLIC DROIT en balayant la fenêtre du sac : la première action qui
// demande quelque chose, ou une action vide si aucune case n'a répondu.
[[nodiscard]] ro::ui::InventoryWindowAction AltRightClick(BagMenuProbe& probe) {
  for (int frame = 0; frame < 4; ++frame) {
    static_cast<void>(probe.Frame());
  }
  const ImGuiWindow* const window = ImGui::FindWindowByName("###inventory");
  REQUIRE(window != nullptr);
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Alt, true);
  ro::ui::InventoryWindowAction found;
  for (float y = window->Pos.y + window->TitleBarHeight; y < window->Pos.y + window->Size.y;
       y += kCellScanPixels) {
    for (float x = window->Pos.x; x < window->Pos.x + window->Size.x; x += kCellScanPixels) {
      io.AddMousePosEvent(x, y);
      static_cast<void>(probe.Frame());
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
      static_cast<void>(probe.Frame());
      io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
      found = probe.Frame();
      if (found.to_armory_slot != 0 || found.verb != ro::ui::ItemVerb::kNothing) {
        io.AddKeyEvent(ImGuiMod_Alt, false);
        return found;
      }
    }
  }
  io.AddKeyEvent(ImGuiMod_Alt, false);
  static_cast<void>(probe.Frame());
  return found;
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

TEST_CASE("Armurerie, étagères : une jauge compte chaque étagère sous son plafond",
          "[ui][armory][shelves]") {
  ArmoryProbe probe(kSampleSize, ArmoryTab::kPieces);
  for (int rank = 0; rank < kCostumeCount; ++rank) {
    probe.sample.pieces[static_cast<std::size_t>(rank)].costume = true;
  }
  probe.sample.view.piece_capacity = kCapacity;
  probe.sample.view.costume_capacity = kCapacity;
  probe.Settle();
  const auto& gauges = probe.state.gauges;
  const auto gauge = [&gauges](ArmoryGaugeKind kind) -> const ArmoryGaugeView& {
    return gauges[static_cast<std::size_t>(kind)];
  };
  const std::string sets = std::to_string(ro::test_support::kSampleSetCount) + "/" +
                           std::to_string(ro::test_support::kSampleSetCapacity) + " sets";
  // LE TITRE EST COURT : les comptes sont passés aux jauges.
  CHECK(probe.state.title == std::string("Armurerie###") + ro::ui::kArmoryWindowId);
  CHECK(gauge(ArmoryGaugeKind::kPieces).label == "9/3000 pièces");
  CHECK(gauge(ArmoryGaugeKind::kCostumes).label == "5/3000 costumes");
  CHECK(gauge(ArmoryGaugeKind::kSets).label == sets);
  CHECK(gauge(ArmoryGaugeKind::kPieces).tone == ArmoryGaugeTone::kCalm);
  CHECK(gauge(ArmoryGaugeKind::kSets).share > 0.0F);

  // Tant que la liste n'a pas dit le plafond des costumes, leur jauge ne se
  // montre pas.
  probe.sample.view.costume_capacity = 0;
  probe.Settle();
  CHECK_FALSE(gauge(ArmoryGaugeKind::kCostumes).shown);
  CHECK(gauge(ArmoryGaugeKind::kPieces).shown);

  // Une fois la liste reçue, un plafond nul s'écrit, et la jauge est pleine :
  // l'étagère est fermée.
  probe.sample.view.shelves_known = true;
  probe.Settle();
  CHECK(gauge(ArmoryGaugeKind::kCostumes).label == "5/0 costumes");
  CHECK(gauge(ArmoryGaugeKind::kCostumes).tone == ArmoryGaugeTone::kFull);

  // PRÈS DU PLAFOND, la jauge prévient, puis se dit pleine.
  probe.sample.view.piece_capacity = kNearCapacity;
  probe.Settle();
  CHECK(gauge(ArmoryGaugeKind::kPieces).tone == ArmoryGaugeTone::kNear);
  probe.sample.view.piece_capacity = kFullCapacity;
  probe.Settle();
  CHECK(gauge(ArmoryGaugeKind::kPieces).tone == ArmoryGaugeTone::kFull);
  CHECK(gauge(ArmoryGaugeKind::kPieces).share == 1.0F);
}

TEST_CASE("Armurerie, étagères : les seuils de couleur d'une jauge", "[ui][armory][shelves]") {
  using ro::ui::ArmoryGaugeToneOf;
  CHECK(ArmoryGaugeToneOf(79, 100) == ArmoryGaugeTone::kCalm);
  CHECK(ArmoryGaugeToneOf(80, 100) == ArmoryGaugeTone::kNear);
  CHECK(ArmoryGaugeToneOf(94, 100) == ArmoryGaugeTone::kNear);
  CHECK(ArmoryGaugeToneOf(95, 100) == ArmoryGaugeTone::kFull);
  CHECK(ArmoryGaugeToneOf(120, 100) == ArmoryGaugeTone::kFull);
  // Sans plafond, la couleur ne dit rien : c'est la jauge qui sait si
  // l'étagère est fermée.
  CHECK(ArmoryGaugeToneOf(5, 0) == ArmoryGaugeTone::kCalm);
}

TEST_CASE("Armurerie : Alt + clic droit dans l'Inventory range à l'armurerie en dernier",
          "[ui][armory][shelves]") {
  BagMenuProbe probe;
  SECTION("l'armurerie ouverte, rien d'autre") {
    const ro::ui::InventoryWindowAction action = AltRightClick(probe);
    CHECK(action.to_armory_slot == kCapSlot);
    CHECK(action.verb == ro::ui::ItemVerb::kNothing);
  }
  SECTION("le storage ouvert passe devant") {
    probe.view.storage_open = true;
    probe.cells[0].room_in_storage = 1;
    const ro::ui::InventoryWindowAction action = AltRightClick(probe);
    CHECK(action.verb == ro::ui::ItemVerb::kToStorage);
    CHECK(action.to_armory_slot == 0);
  }
  SECTION("un objet que l'armurerie ne prend pas ne part pas") {
    probe.cells[0].armory_takes = false;
    CHECK(AltRightClick(probe).to_armory_slot == 0);
  }
  SECTION("l'armurerie fermée") {
    probe.view.armory_accepts = false;
    CHECK(AltRightClick(probe).to_armory_slot == 0);
  }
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
