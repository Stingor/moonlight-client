// LES GESTES RAPIDES D'UNE PLACE OCCUPÉE, dessinés hors jeu sur une armurerie
// d'essai.
//
// Ctrl + clic droit décrit la pièce ; Alt + clic droit l'ôte du set, par le
// même verbe que le menu ; le clic droit seul ouvre toujours le menu. Tirée de
// sa place, la pièce va à la zone « Ôter du set », qui n'apparaît que pendant
// ce glisser, et nulle part ailleurs sur la fiche : une autre place ne la
// prend pas. L'infobulle de la place dit ces raccourcis. Tant que la session
// ne tient pas l'armurerie, aucun de ces gestes n'agit.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kDragTravelPixels;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryLayer;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr std::uint16_t kFirstSet = 1;
constexpr float kSweepStepPixels = 6.0F;

// UNE PLACE OCCUPÉE, trouvée sous la souris : où viser, et ce qu'elle tient.
struct FoundPlace {
  ImVec2 at{0.0F, 0.0F};
  std::uint32_t piece_no = 0;
  std::uint32_t item_id = 0;
  ArmoryLayer layer = ArmoryLayer::kGeneral;
  std::uint8_t place = 0;
};

struct GestureProbe : ArmoryProbe {
  GestureProbe() : ArmoryProbe(kSmallSample, ArmoryTab::kSets) {
    state.open_set = kFirstSet;
    state.sheet_layer = Set().kind;
    Settle();
  }

  [[nodiscard]] const ArmorySetView& Set() const { return sample.sets[kFirstSet - 1U]; }

  [[nodiscard]] static const ImGuiWindow& Sheet() {
    const ImGuiWindow* found = nullptr;
    for (const ImGuiWindow* window : GImGui->Windows) {
      if (window->WasActive &&
          std::string_view(window->Name).find("##fiche") != std::string_view::npos) {
        found = window;
      }
    }
    REQUIRE(found != nullptr);
    return *found;
  }

  // LES PLACES OCCUPÉES de la fiche, de haut en bas : la première qu'on
  // trouve dont la pièce diffère de `other`.
  [[nodiscard]] std::optional<FoundPlace> FindPlace(std::uint32_t other = 0) {
    const ImGuiWindow& sheet = Sheet();
    for (float y = sheet.Pos.y + 2.0F; y < sheet.Pos.y + sheet.Size.y; y += kSweepStepPixels) {
      for (float x = sheet.Pos.x + kEdgeInsetPixels; x < sheet.Pos.x + sheet.Size.x;
           x += kSweepStepPixels) {
        const ArmoryWindowAction shown = MoveTo(ImVec2(x, y));
        if (!shown.hovered_piece.has_value() || *shown.hovered_piece == other) {
          continue;
        }
        for (const ArmorySetPlaceView& declared : Set().places) {
          if (declared.piece_no == shown.hovered_piece) {
            return FoundPlace{.at = ImVec2(x, y),
                              .piece_no = *shown.hovered_piece,
                              .item_id = shown.hovered_id,
                              .layer = declared.layer,
                              .place = declared.place};
          }
        }
      }
    }
    return std::nullopt;
  }

  // UN CLIC DROIT, `modifier` tenue ; rend l'intention de l'image du
  // relâchement.
  ArmoryWindowAction RightClick(ImGuiKey modifier) {
    ImGuiIO& io = ImGui::GetIO();
    if (modifier != ImGuiKey_None) {
      io.AddKeyEvent(modifier, true);
    }
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    static_cast<void>(Frame());
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    const ArmoryWindowAction released = Frame();
    if (modifier != ImGuiKey_None) {
      io.AddKeyEvent(modifier, false);
    }
    static_cast<void>(Frame());
    return released;
  }

  // LA PIÈCE TIRÉE de sa place : la souris l'agrippe et s'en écarte.
  void Grab(const FoundPlace& found) {
    static_cast<void>(MoveTo(found.at));
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    static_cast<void>(Frame());
    static_cast<void>(MoveTo(ImVec2(found.at.x + kDragTravelPixels, found.at.y)));
    static_cast<void>(MoveTo(ImVec2(found.at.x + kDragTravelPixels, found.at.y + 1.0F)));
  }

  ArmoryWindowAction Release() {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    return Frame();
  }

  // LA PIÈCE TENUE, promenée sur la fiche jusqu'à ce qu'une cible la prenne ;
  // rend l'endroit, rien si aucune ne l'a prise.
  [[nodiscard]] std::optional<ImVec2> SweepUntilAccepted() {
    const ImGuiWindow& sheet = Sheet();
    for (float y = sheet.Pos.y + 2.0F; y < sheet.Pos.y + sheet.Size.y; y += kSweepStepPixels) {
      for (float x = sheet.Pos.x + kEdgeInsetPixels; x < sheet.Pos.x + sheet.Size.x;
           x += 4.0F * kSweepStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        static_cast<void>(Frame());
        if (GImGui->DragDropAcceptIdCurr != 0) {
          return ImVec2(x, y);
        }
      }
    }
    return std::nullopt;
  }

  // LE TEXTE QUE L'IMAGE ÉCRIT, infobulles comprises. ⚠ LU AVANT LA FIN DE
  // L'IMAGE : le journal se referme avec la fenêtre implicite où il s'ouvre.
  [[nodiscard]] std::string LoggedFrame() {
    ui.BeginFrame(viewport, ro::test_support::kArmoryFrameSeconds);
    ImGui::LogToBuffer();
    static_cast<void>(ro::ui::DrawArmoryWindow(state, sample.view, art));
    std::string logged = GImGui->LogBuffer.c_str();
    ImGui::LogFinish();
    ui.EndFrame();
    return logged;
  }
};

}  // namespace

TEST_CASE("Armurerie : Alt + clic droit ôte la pièce de sa place", "[ui][armory]") {
  GestureProbe probe;
  const std::optional<FoundPlace> found = probe.FindPlace();
  REQUIRE(found.has_value());
  const ArmoryWindowAction action = probe.RightClick(ImGuiMod_Alt);
  CHECK(action.verb == ArmoryVerb::kClearPlace);
  CHECK(action.set_no == kFirstSet);
  CHECK(action.layer == found->layer);
  CHECK(action.place == found->place);
  // Le menu ne s'ouvre pas : le geste le court-circuite.
  CHECK(GImGui->OpenPopupStack.Size == 0);
}

TEST_CASE("Armurerie : Ctrl + clic droit décrit la pièce d'une place", "[ui][armory]") {
  GestureProbe probe;
  const std::optional<FoundPlace> found = probe.FindPlace();
  REQUIRE(found.has_value());
  const ArmoryWindowAction action = probe.RightClick(ImGuiMod_Ctrl);
  CHECK(action.describe_id == found->item_id);
  CHECK(action.verb == ArmoryVerb::kNothing);
  CHECK(GImGui->OpenPopupStack.Size == 0);
}

TEST_CASE("Armurerie : le clic droit seul ouvre toujours le menu de la place", "[ui][armory]") {
  GestureProbe probe;
  REQUIRE(probe.FindPlace().has_value());
  const ArmoryWindowAction action = probe.RightClick(ImGuiKey_None);
  CHECK(action.verb == ArmoryVerb::kNothing);
  CHECK(action.describe_id == 0);
  CHECK(GImGui->OpenPopupStack.Size == 1);
}

TEST_CASE("Armurerie : l'armurerie non tenue, Alt + clic droit n'ôte rien", "[ui][armory]") {
  GestureProbe probe;
  const std::optional<FoundPlace> found = probe.FindPlace();
  REQUIRE(found.has_value());
  probe.sample.view.blocked = true;
  CHECK(probe.RightClick(ImGuiMod_Alt).verb == ArmoryVerb::kNothing);
}

TEST_CASE("Armurerie : l'infobulle d'une place occupée dit ses raccourcis", "[ui][armory]") {
  GestureProbe probe;
  REQUIRE(probe.FindPlace().has_value());
  const std::string logged = probe.LoggedFrame();
  CHECK(logged.find("Ctrl + clic droit : description") != std::string::npos);
  CHECK(logged.find("Alt + clic droit ou glisser : ôter du set") != std::string::npos);
}

TEST_CASE("Armurerie : tirée de sa place, la pièce s'ôte sur la zone « Ôter du set »",
          "[ui][armory]") {
  GestureProbe probe;
  const std::optional<FoundPlace> found = probe.FindPlace();
  REQUIRE(found.has_value());

  SECTION("la zone la prend et l'ôte") {
    probe.Grab(*found);
    const ImGuiPayload* carried = ImGui::GetDragDropPayload();
    REQUIRE(carried != nullptr);
    REQUIRE(carried->IsDataType(ro::ui::kArmoryPieceDragPayload));
    // La zone est la seule cible de la fiche qui la prenne : aucune place.
    const std::optional<ImVec2> target = probe.SweepUntilAccepted();
    REQUIRE(target.has_value());
    const ArmoryWindowAction dropped = probe.Release();
    CHECK(dropped.verb == ArmoryVerb::kClearPlace);
    CHECK(dropped.set_no == kFirstSet);
    CHECK(dropped.layer == found->layer);
    CHECK(dropped.place == found->place);
  }
  SECTION("lâchée sur une autre place occupée, rien ne s'échange") {
    const std::optional<FoundPlace> other = probe.FindPlace(found->piece_no);
    REQUIRE(other.has_value());
    probe.Grab(*found);
    static_cast<void>(probe.MoveTo(other->at));
    static_cast<void>(probe.MoveTo(other->at));
    CHECK(GImGui->DragDropAcceptIdCurr == 0);
    const ArmoryWindowAction dropped = probe.Release();
    CHECK(dropped.verb == ArmoryVerb::kNothing);
    CHECK_FALSE(probe.state.picker.place.has_value());
  }
  SECTION("sans glisser, la zone n'est pas là") {
    const float before = GestureProbe::Sheet().ContentSize.y;
    probe.Grab(*found);
    static_cast<void>(probe.Frame());
    const float during = GestureProbe::Sheet().ContentSize.y;
    CHECK(during > before);
    static_cast<void>(probe.Release());
  }
}
