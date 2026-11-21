// LE CHAMP D'UNE QUANTITÉ, BORNÉ PENDANT LA FRAPPE : le texte tapé au-delà de
// la borne se ramène à elle sous les yeux, sans attendre la validation.

#include "ro/ui/count_field.h"

#include <optional>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/card_album_window.h"
#include "ro/ui/ui_context.h"

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr int kMost = 30;

// Une image : le champ, focalisé à la première.
struct Probe {
  ro::ui::UiContext ui;
  int amount = 1;
  bool focus = true;

  void Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ImGui::Begin("count");
    if (focus) {
      ImGui::SetKeyboardFocusHere();
      focus = false;
    }
    static_cast<void>(ro::ui::CountField("##combien", amount, kMost));
    ImGui::End();
    ui.EndFrame();
  }

  // Le texte que le champ actif MONTRE.
  [[nodiscard]] std::string Shown() const {
    const ImGuiInputTextState& state = GImGui->InputTextState;
    return std::string(state.TextA.Data != nullptr ? state.TextA.Data : "");
  }
};

}  // namespace

TEST_CASE("Quantité : un nombre tapé au-delà de la borne devient la borne", "[ui][count]") {
  CHECK(ro::ui::CountTextBeyond("31", kMost) == std::optional<std::string>("30"));
  CHECK(ro::ui::CountTextBeyond("99999999999999999999", kMost) == std::optional<std::string>("30"));
  CHECK_FALSE(ro::ui::CountTextBeyond("30", kMost).has_value());
  CHECK_FALSE(ro::ui::CountTextBeyond("7", kMost).has_value());
  // Un champ vide reste vide : on est peut-être en train de taper.
  CHECK_FALSE(ro::ui::CountTextBeyond("", kMost).has_value());
}

TEST_CASE("Quantité : le champ se ramène à la borne PENDANT la frappe", "[ui][count]") {
  Probe probe;
  probe.Frame();
  probe.Frame();
  for (const char typed : std::string_view("99999")) {
    ImGui::GetIO().AddInputCharacter(static_cast<unsigned>(typed));
    probe.Frame();
  }
  // Le champ a gardé le focus, et montre la borne, pas « 99999 ».
  CHECK(GImGui->ActiveId != 0);
  CHECK(probe.Shown() == "30");
  CHECK(probe.amount == kMost);
}

TEST_CASE("Quantité : une lettre ne s'écrit pas", "[ui][count]") {
  Probe probe;
  probe.Frame();
  probe.Frame();
  ImGui::GetIO().AddInputCharacter(static_cast<unsigned>('7'));
  probe.Frame();
  ImGui::GetIO().AddInputCharacter(static_cast<unsigned>('x'));
  probe.Frame();
  CHECK(probe.Shown() == "7");
  CHECK(probe.amount == 7);
}

TEST_CASE("Quantité : la place de la destination borne un déplacement", "[ui][count]") {
  CHECK(ro::ui::MovableAmount(50, std::nullopt) == 50);
  CHECK(ro::ui::MovableAmount(50, 20) == 20);
  CHECK(ro::ui::MovableAmount(10, 20) == 10);
  // Plus aucune place : un exemplaire est proposé, et le serveur dit pourquoi.
  CHECK(ro::ui::MovableAmount(50, 0) == 1);

  ro::ui::CardAlbumPocketView pocket;
  pocket.reserve = 80;
  CHECK(ro::ui::PocketWithdrawMost(pocket) == 80);
  pocket.room_in_bag = 25;
  CHECK(ro::ui::PocketWithdrawMost(pocket) == 25);
}
