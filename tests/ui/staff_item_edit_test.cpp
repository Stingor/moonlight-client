// LE GESTE DU STAFF SUR UN ITEM : Ctrl et Maj tenues, le décrire ouvre sa fiche à
// l'édition.

#include <cstdint>

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/description_window.h"
#include "ro/ui/ui_context.h"

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;

}  // namespace

TEST_CASE("Description : Ctrl et Maj tenues, le staff édite la fiche au lieu de la lire",
          "[ui][description]") {
  ro::ui::UiContext ui;
  constexpr std::uint32_t kKnife = 1201;
  const auto describe = [&ui](ro::ui::DescriptionWindowState& state, bool ctrl, bool shift) {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ImGui::GetIO().KeyCtrl = ctrl;
    ImGui::GetIO().KeyShift = shift;
    ro::ui::OpenItemDescription(state, kKnife, 0, ro::ui::ItemHolder::kInventory);
    ui.EndFrame();
  };
  ro::ui::DescriptionWindowState staff;
  staff.staff_edits = true;
  describe(staff, true, true);
  CHECK(staff.edit_asked == kKnife);
  CHECK_FALSE(staff.open);

  // Ctrl seul décrit, au staff comme à tous ; et les deux touches aussi, sans le droit.
  ro::ui::DescriptionWindowState reading;
  reading.staff_edits = true;
  describe(reading, true, false);
  CHECK(reading.edit_asked == 0);
  CHECK(reading.open);
  ro::ui::DescriptionWindowState player;
  describe(player, true, true);
  CHECK(player.edit_asked == 0);
  CHECK(player.open);
}
