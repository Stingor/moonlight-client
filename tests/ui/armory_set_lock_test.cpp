// LE VERROU D'UN SET, dessiné hors jeu : verrouillé, le set ne change ni de
// pièces ni de nom, et ne se supprime pas — ses places ne s'ouvrent pas, ne
// prennent rien, ne s'ôtent ni par le menu, ni par Alt + clic droit, ni par la
// zone « Ôter du set », et l'infobulle dit pourquoi. Porter, Dupliquer et la
// marque restent ouverts ; le verrou se lève de la fiche comme du menu de la
// carte, la marque telle qu'elle est.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kDragTravelPixels;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr int kTwoSets = 2;
constexpr std::uint16_t kLocked = 1;
constexpr std::uint8_t kGreen = static_cast<std::uint8_t>(ro::ui::ArmorySetHue::kGreen);
constexpr float kSweepStepPixels = 6.0F;
constexpr float kButtonStepPixels = 12.0F;
// Hors de la fenêtre : un clic ici referme les menus.
constexpr ImVec2 kOutside{1590.0F, 890.0F};
// Le balayage d'un menu : à cette distance de son bord gauche.
constexpr float kMenuInsetPixels = 30.0F;
constexpr std::string_view kReason = "Ce set est verrouillé";

[[nodiscard]] const ImGuiWindow* OpenMenu() {
  return GImGui->OpenPopupStack.empty() ? nullptr : GImGui->OpenPopupStack.back().Window;
}

// LA RAISON DU VERROU, comptée dans le texte d'une image : la ligne d'aide de
// la fiche la dit toujours une fois.
[[nodiscard]] int ReasonCount(std::string_view logged) {
  int count = 0;
  for (std::size_t at = logged.find(kReason); at != std::string_view::npos;
       at = logged.find(kReason, at + kReason.size())) {
    ++count;
  }
  return count;
}
constexpr int kHelpLineOnly = 1;

struct LockProbe : ArmoryProbe {
  explicit LockProbe(bool locked) : ArmoryProbe(kSmallSample, ArmoryTab::kSets, kTwoSets) {
    sample.view.organize = true;
    sample.sets[kLocked - 1U].color = kGreen;
    sample.sets[kLocked - 1U].locked = locked;
    ++sample.view.revision;
    Reopen();
  }

  // LA FICHE DU SET, telle qu'à l'ouverture, menus et boîtes refermés.
  void Reopen() {
    if (!GImGui->OpenPopupStack.empty()) {
      ImGui::ClosePopupToLevel(0, true);
    }
    static_cast<void>(MoveTo(kOutside));
    static_cast<void>(Click());
    state.open_set = kLocked;
    state.sheet_layer = sample.sets[kLocked - 1U].kind;
    state.renaming = false;
    state.copying = false;
    state.delete_asked = false;
    state.picker.place.reset();
    Settle();
  }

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

  // UNE PLACE OCCUPÉE, sous la souris.
  [[nodiscard]] std::optional<ImVec2> FindPlace() {
    const ImGuiWindow& sheet = Sheet();
    for (float y = sheet.Pos.y + 2.0F; y < sheet.Pos.y + sheet.Size.y; y += kSweepStepPixels) {
      for (float x = sheet.Pos.x + kEdgeInsetPixels; x < sheet.Pos.x + sheet.Size.x;
           x += kSweepStepPixels) {
        if (MoveTo(ImVec2(x, y)).hovered_piece.has_value()) {
          return ImVec2(x, y);
        }
      }
    }
    return std::nullopt;
  }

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

  // LE TEXTE QUE L'IMAGE ÉCRIT, infobulles comprises.
  [[nodiscard]] std::string LoggedFrame() {
    ui.BeginFrame(viewport, ro::test_support::kArmoryFrameSeconds);
    ImGui::LogToBuffer();
    static_cast<void>(ro::ui::DrawArmoryWindow(state, sample.view, art));
    std::string logged = GImGui->LogBuffer.c_str();
    ImGui::LogFinish();
    ui.EndFrame();
    return logged;
  }

  // CE QUE RENDENT LES BOUTONS D'UNE BANDE DE LA FICHE, chacun cliqué une fois.
  struct Reached {
    bool renaming = false;
    bool copying = false;
    bool delete_asked = false;
    std::optional<ArmoryWindowAction> style;
    bool set_gesture = false;
  };
  [[nodiscard]] Reached ClickSheet() {
    Reached reached;
    std::set<ImGuiID> clicked;
    const ImGuiWindow& sheet = Sheet();
    const float left = sheet.Pos.x + kEdgeInsetPixels;
    const float right = sheet.Pos.x + sheet.Size.x;
    const float bottom = sheet.Pos.y + sheet.Size.y;
    for (float y = sheet.Pos.y + 2.0F; y < bottom; y += kSweepStepPixels) {
      for (float x = left; x < right; x += kButtonStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        const ImGuiID hovered = GImGui->HoveredId;
        if (hovered == 0 || !clicked.insert(hovered).second) {
          continue;
        }
        const ArmoryWindowAction action = Click();
        reached.renaming = reached.renaming || state.renaming;
        reached.copying = reached.copying || state.copying;
        // LA SUPPRESSION DEMANDÉE ouvre sa boîte dans la même image.
        const ImGuiWindow* const box = OpenMenu();
        reached.delete_asked =
            reached.delete_asked || (box != nullptr && (box->Flags & ImGuiWindowFlags_Modal) != 0);
        if (action.verb == ArmoryVerb::kStyleSet) {
          reached.style = action;
        }
        reached.set_gesture = reached.set_gesture || action.verb == ArmoryVerb::kWearSet ||
                              action.verb == ArmoryVerb::kTakeSet ||
                              action.verb == ArmoryVerb::kStoreSet;
        Reopen();
      }
    }
    return reached;
  }
};

}  // namespace

TEST_CASE("Armurerie, verrou : les places d'un set verrouillé ne changent pas",
          "[ui][armory][organize]") {
  LockProbe probe(true);
  const std::optional<ImVec2> place = probe.FindPlace();
  REQUIRE(place.has_value());

  SECTION("l'infobulle dit pourquoi") { CHECK(ReasonCount(probe.LoggedFrame()) > kHelpLineOnly); }
  SECTION("un clic n'ouvre pas son sélecteur") {
    static_cast<void>(probe.Click());
    probe.Settle();
    CHECK_FALSE(probe.state.picker.place.has_value());
    CHECK(OpenMenu() == nullptr);
  }
  SECTION("Alt + clic droit n'ôte rien") {
    CHECK(probe.RightClick(ImGuiMod_Alt).verb == ArmoryVerb::kNothing);
  }
  SECTION("son menu n'ôte rien") {
    static_cast<void>(probe.RightClick(ImGuiKey_None));
    probe.Settle();
    const ImGuiWindow* const menu = OpenMenu();
    REQUIRE(menu != nullptr);
    const ImVec2 least(menu->Pos.x + kMenuInsetPixels, menu->Pos.y + 2.0F);
    const ImVec2 most(least.x + 1.0F, menu->Pos.y + menu->Size.y);
    CHECK_FALSE(probe.ClickUntil(ArmoryVerb::kClearPlace, least, most, 1.0F).has_value());
  }
  SECTION("son sélecteur, resté ouvert, ne pose ni n'ôte rien") {
    // LE VERROU ARRIVE quand le sélecteur d'une place occupée est ouvert.
    const auto& places = probe.sample.sets[kLocked - 1U].places;
    const auto held = std::ranges::find_if(
        places, [](const ro::ui::ArmorySetPlaceView& at) { return at.piece_no.has_value(); });
    REQUIRE(held != places.end());
    probe.state.picker.set_no = kLocked;
    probe.state.picker.layer = held->layer;
    probe.state.picker.place = held->place;
    probe.state.picker.asked = true;
    probe.Settle();
    const ImGuiWindow* const picker = OpenMenu();
    REQUIRE(picker != nullptr);
    const ImVec2 corner = picker->Pos;
    const ImVec2 extent = picker->Size;
    bool changed = false;
    for (float y = corner.y + 2.0F; y < corner.y + extent.y && !changed; y += kSweepStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(corner.x + kMenuInsetPixels, y)));
      const ArmoryVerb verb = probe.Click().verb;
      changed = verb == ArmoryVerb::kClearPlace || verb == ArmoryVerb::kSetPlace ||
                verb == ArmoryVerb::kDepositToPlace;
    }
    CHECK_FALSE(changed);
  }
  SECTION("tirée de sa place, rien ne la prend") {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    static_cast<void>(probe.Frame());
    static_cast<void>(probe.MoveTo(ImVec2(place->x + kDragTravelPixels, place->y)));
    static_cast<void>(probe.MoveTo(ImVec2(place->x + kDragTravelPixels, place->y + 1.0F)));
    const ImGuiWindow& sheet = LockProbe::Sheet();
    bool accepted = false;
    for (float y = sheet.Pos.y + 2.0F; y < sheet.Pos.y + sheet.Size.y && !accepted;
         y += kSweepStepPixels) {
      for (float x = sheet.Pos.x + kEdgeInsetPixels; x < sheet.Pos.x + sheet.Size.x && !accepted;
           x += 4.0F * kSweepStepPixels) {
        static_cast<void>(probe.MoveTo(ImVec2(x, y)));
        static_cast<void>(probe.Frame());
        accepted = GImGui->DragDropAcceptIdCurr != 0;
      }
    }
    CHECK_FALSE(accepted);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    static_cast<void>(probe.Frame());
  }
}

TEST_CASE("Armurerie, verrou : ni renommer ni supprimer ; porter, dupliquer et déverrouiller",
          "[ui][armory][organize]") {
  LockProbe probe(true);
  const LockProbe::Reached reached = probe.ClickSheet();
  CHECK_FALSE(reached.renaming);
  CHECK_FALSE(reached.delete_asked);
  CHECK(reached.copying);
  CHECK(reached.set_gesture);
  REQUIRE(reached.style.has_value());
  CHECK(reached.style->set_no == kLocked);
  CHECK_FALSE(reached.style->locked);
  CHECK(reached.style->color == kGreen);
}

TEST_CASE("Armurerie, verrou : non verrouillé, renommer et supprimer s'ouvrent",
          "[ui][armory][organize]") {
  LockProbe probe(false);
  const LockProbe::Reached reached = probe.ClickSheet();
  CHECK(reached.renaming);
  CHECK(reached.delete_asked);
  REQUIRE(reached.style.has_value());
  CHECK(reached.style->locked);
}

TEST_CASE("Armurerie, verrou : le menu de la carte le pose, la marque telle quelle",
          "[ui][armory][organize]") {
  LockProbe probe(false);
  probe.state.open_set.reset();
  probe.Settle();
  REQUIRE(probe.FindSetCard(kLocked).has_value());
  static_cast<void>(probe.Click(ImGuiMouseButton_Right));
  probe.Settle();
  const ImGuiWindow* const menu = OpenMenu();
  REQUIRE(menu != nullptr);
  // LE VERROU EST LE DERNIER CHOIX : le balayage remonte du bas du menu.
  std::optional<ArmoryWindowAction> chosen;
  const float x = menu->Pos.x + kMenuInsetPixels;
  for (float y = menu->Pos.y + menu->Size.y - 2.0F; y > menu->Pos.y && !chosen.has_value();
       y -= ro::test_support::kSweepStepPixels) {
    static_cast<void>(probe.MoveTo(ImVec2(x, y)));
    if (const ArmoryWindowAction action = probe.Click(); action.verb == ArmoryVerb::kStyleSet) {
      chosen = action;
    }
  }
  REQUIRE(chosen.has_value());
  CHECK(chosen->set_no == kLocked);
  CHECK(chosen->locked);
  CHECK(chosen->color == kGreen);
}
