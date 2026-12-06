// LE SÉLECTEUR D'UNE PLACE, dessiné hors jeu sur une armurerie d'essai.
//
// Ce qui se vérifie sans écran : un clic sur une place ouvre son sélecteur, et
// la pièce qu'on y choisit part à cette place ; « Ôter du set » libère une
// place tenue ; tant que la session ne tient pas l'armurerie, ou qu'un geste
// sur le set attend sa réponse, aucun clic ne l'ouvre.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryProbe;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlaceBar;
using ro::ui::ArmoryPlaceChoice;
using ro::ui::ArmorySetPlaceView;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr std::uint16_t kFirstSet = 1;
// Le pas d'un balayage qui clique : une place, une ligne du sélecteur, sont
// bien plus grandes.
constexpr float kClickStepPixels = 12.0F;
constexpr float kRowStepPixels = 6.0F;

using Wanted = std::function<bool(ArmoryLayer, std::uint8_t)>;

struct PickerProbe : ArmoryProbe {
  PickerProbe() : ArmoryProbe(kSmallSample, ArmoryTab::kSets) { Reopen(); }

  [[nodiscard]] const ArmorySetView& Set() const { return sample.sets[kFirstSet - 1U]; }

  // La fiche du premier set, rouverte si un clic l'a quittée.
  void Reopen() {
    if (!state.open_set.has_value()) {
      state.open_set = kFirstSet;
      state.sheet_layer = Set().kind;
      Settle();
    }
  }

  // La fenêtre active dont le nom contient `name`, ou nul.
  [[nodiscard]] static const ImGuiWindow* Active(std::string_view name) {
    const ImGuiWindow* found = nullptr;
    for (const ImGuiWindow* window : GImGui->Windows) {
      if (window->WasActive &&
          std::string_view(window->Name).find(name) != std::string_view::npos) {
        found = window;
      }
    }
    return found;
  }

  // PROMÈNE LA SOURIS sur `window`, et clique chaque objet qu'elle survole pour
  // la première fois, jusqu'à ce que `done` dise oui ; `after_miss` se joue
  // après chaque clic qui ne l'a pas dit.
  std::optional<ArmoryWindowAction> ClickEach(
      const ImGuiWindow& window, const std::function<bool(const ArmoryWindowAction&)>& done,
      const std::function<void()>& after_miss = {}) {
    const ImVec2 least(window.Pos.x + kEdgeInsetPixels, window.Pos.y + 2.0F);
    const ImVec2 most(window.Pos.x + window.Size.x - kEdgeInsetPixels,
                      window.Pos.y + window.Size.y - 2.0F);
    std::vector<ImGuiID> clicked;
    for (float y = least.y; y < most.y; y += kRowStepPixels) {
      for (float x = least.x; x < most.x; x += kClickStepPixels) {
        static_cast<void>(MoveTo(ImVec2(x, y)));
        const ImGuiID hovered = GImGui->HoveredId;
        if (hovered == 0 || std::ranges::find(clicked, hovered) != clicked.end()) {
          continue;
        }
        clicked.push_back(hovered);
        const ArmoryWindowAction action = Click();
        if (done(action)) {
          return action;
        }
        if (after_miss) {
          after_miss();
        }
      }
    }
    return std::nullopt;
  }

  // CLIQUE LES PLACES DE LA FICHE jusqu'à ouvrir le sélecteur d'une place que
  // `wanted` retient ; les autres sélecteurs se referment aussitôt, et l'étage
  // montré reste celui du set.
  [[nodiscard]] std::optional<std::uint8_t> OpenPicker(const Wanted& wanted) {
    const ImGuiWindow* sheet = Active("##fiche");
    REQUIRE(sheet != nullptr);
    const std::optional<ArmoryWindowAction> opened = ClickEach(
        *sheet,
        [this, &wanted](const ArmoryWindowAction&) {
          return state.picker.place.has_value() && wanted(state.picker.layer, *state.picker.place);
        },
        [this] {
          if (std::exchange(state.picker.place, std::nullopt).has_value()) {
            static_cast<void>(Frame());
          }
          Reopen();
          state.sheet_layer = Set().kind;
        });
    if (!opened.has_value()) {
      return std::nullopt;
    }
    static_cast<void>(Frame());
    return state.picker.place;
  }
};

}  // namespace

TEST_CASE("Armurerie : la pièce choisie part à la place cliquée", "[ui][armory]") {
  PickerProbe probe;
  const std::optional<std::uint8_t> place =
      probe.OpenPicker([&probe](ArmoryLayer layer, std::uint8_t candidate) {
        const auto found = ro::ui::ArmoryPlaceChoicesOf(probe.state, probe.sample.view, probe.Set(),
                                                        layer, candidate, {});
        return std::ranges::any_of(found.choices, [](const ArmoryPlaceChoice& choice) {
          return choice.bar == ArmoryPlaceBar::kNone;
        });
      });
  REQUIRE(place.has_value());
  const ArmoryLayer layer = probe.state.picker.layer;
  CHECK(GImGui->OpenPopupStack.Size == 1);
  const ImGuiWindow* list = PickerProbe::Active("/##choix");
  REQUIRE(list != nullptr);

  const std::optional<ArmoryWindowAction> action = probe.ClickEach(
      *list, [](const ArmoryWindowAction& shown) { return shown.verb == ArmoryVerb::kSetPlace; });
  REQUIRE(action.has_value());
  CHECK(action->set_no == kFirstSet);
  CHECK(action->layer == layer);
  CHECK(action->place == *place);
  const auto piece =
      std::ranges::find(probe.sample.view.pieces, action->piece_no, &ArmoryPieceView::piece_no);
  REQUIRE(piece != probe.sample.view.pieces.end());
  CHECK(ro::ui::ArmoryPieceFits(*piece, layer, *place));
  CHECK(ro::ui::ArmoryPlaceBarOf(probe.state, probe.sample.view, probe.Set(), *piece, layer,
                                 *place) == ArmoryPlaceBar::kNone);
  probe.Settle();
  CHECK(GImGui->OpenPopupStack.Size == 0);
  CHECK_FALSE(probe.state.picker.place.has_value());
}

TEST_CASE("Armurerie : « Ôter du set » libère la place cliquée", "[ui][armory]") {
  PickerProbe probe;
  const std::optional<std::uint8_t> place =
      probe.OpenPicker([&probe](ArmoryLayer layer, std::uint8_t candidate) {
        const ArmorySetPlaceView* declared =
            ro::ui::FindArmorySetPlace(probe.Set(), layer, candidate);
        return declared != nullptr && declared->piece_no.has_value();
      });
  REQUIRE(place.has_value());
  const ArmoryLayer layer = probe.state.picker.layer;
  REQUIRE(GImGui->OpenPopupStack.Size == 1);
  const ImGuiWindow* picker = GImGui->OpenPopupStack.back().Window;
  REQUIRE(picker != nullptr);

  const std::optional<ArmoryWindowAction> action = probe.ClickEach(
      *picker,
      [](const ArmoryWindowAction& shown) { return shown.verb == ArmoryVerb::kClearPlace; });
  REQUIRE(action.has_value());
  CHECK(action->set_no == kFirstSet);
  CHECK(action->layer == layer);
  CHECK(action->place == *place);
}

TEST_CASE("Armurerie : le sélecteur reste fermé tant qu'un geste est impossible", "[ui][armory]") {
  PickerProbe probe;
  SECTION("la session ne tient pas l'armurerie") { probe.sample.view.blocked = true; }
  SECTION("un geste sur le set attend sa réponse") {
    probe.sample.sets[kFirstSet - 1U].pending = true;
  }
  probe.Settle();
  const ImGuiWindow* sheet = PickerProbe::Active("##fiche");
  REQUIRE(sheet != nullptr);
  const std::optional<ArmoryWindowAction> opened = probe.ClickEach(
      *sheet, [&probe](const ArmoryWindowAction&) { return probe.state.picker.place.has_value(); },
      [&probe] { probe.Reopen(); });
  CHECK_FALSE(opened.has_value());
  CHECK(GImGui->OpenPopupStack.Size == 0);
}
