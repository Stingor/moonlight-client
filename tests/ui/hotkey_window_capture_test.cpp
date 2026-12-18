// La capture d'une touche, fenêtre des raccourcis fermée.

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/hotkey_window.h"
#include "ro/ui/skin_art.h"

namespace {

constexpr int kWaitedRank = 7;

}  // namespace

TEST_CASE("la fenêtre fermée annule sa propre capture", "[ui][hotkeys]") {
  ro::ui::HotkeyWindowState state;
  state.capturing = kWaitedRank;
  const ro::ui::SkinArt art;
  static_cast<void>(ro::ui::DrawHotkeyWindow(state, ro::ui::HotkeyWindowView{}, art));
  CHECK(state.capturing < 0);
}

TEST_CASE("une capture armée ailleurs survit à la fenêtre fermée", "[ui][hotkeys]") {
  ro::ui::HotkeyWindowState state;
  state.capturing = kWaitedRank;
  state.captured_elsewhere = true;
  const ro::ui::SkinArt art;
  static_cast<void>(ro::ui::DrawHotkeyWindow(state, ro::ui::HotkeyWindowView{}, art));
  CHECK(state.capturing == kWaitedRank);
  CHECK(state.captured_elsewhere);
}

TEST_CASE("la marque d'ailleurs retombe avec la capture", "[ui][hotkeys]") {
  ro::ui::HotkeyWindowState state;
  state.captured_elsewhere = true;
  const ro::ui::SkinArt art;
  static_cast<void>(ro::ui::DrawHotkeyWindow(state, ro::ui::HotkeyWindowView{}, art));
  CHECK_FALSE(state.captured_elsewhere);
  // Une capture posée ensuite par la fenêtre elle-même ne survit plus à sa fermeture.
  state.capturing = kWaitedRank;
  static_cast<void>(ro::ui::DrawHotkeyWindow(state, ro::ui::HotkeyWindowView{}, art));
  CHECK(state.capturing < 0);
}
