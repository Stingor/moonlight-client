// LE SÉLECTEUR D'UNE PLACE, dessiné hors jeu sur une armurerie d'essai.
//
// Ce qui se vérifie sans écran : un clic sur une place ouvre son sélecteur, et
// la pièce qu'on y choisit part à cette place ; « Ôter du set » libère une
// place tenue ; tant que la session ne tient pas l'armurerie, ou qu'un geste
// sur le set attend sa réponse, aucun clic ne l'ouvre. Un objet du sac s'y choisit
// dans son groupe, et part en dépôt pour la place ; tiré de l'Inventory sur une
// place, il fait de même, et une pièce sur moi s'y pose sans dépôt ; lâché sur
// une place qui ne le prend pas, la fenêtre le range, et l'intention dit
// pourquoi la place l'a refusé.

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
#include "ro/ui/shortcut_bar.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryBagSource;
using ro::test_support::ArmoryProbe;
using ro::test_support::DropHere;
using ro::test_support::GrabFromBag;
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

// Le sac d'essai se tient à droite de la fiche, plus large que l'onglet
// Pièces.
constexpr float kBagFromRightPixels = 120.0F;

// UN OBJET DU SAC QUE L'ARMURERIE N'A PAS ENCORE, qui va à toute place.
constexpr std::uint16_t kBagItemSlot = 33;
[[nodiscard]] ArmoryPieceView LooseItem() {
  ArmoryPieceView item;
  item.bag_item = true;
  item.bag_slot = kBagItemSlot;
  item.item_id = 1201;
  item.name = "Sacoche unique";
  item.place = ro::ui::ArmoryPlace::kOnMe;
  item.general_places = static_cast<std::uint16_t>((1U << ro::ui::kArmoryPlaceCount) - 1U);
  item.costume_places = ro::ui::kArmoryCostumePlaces;
  return item;
}

// UN OBJET DU SAC QUI NE VA À AUCUNE PLACE.
[[nodiscard]] ArmoryPieceView PlacelessItem() {
  ArmoryPieceView item = LooseItem();
  item.general_places = 0;
  item.costume_places = 0;
  return item;
}

// UNE PLACE TENUE DE LA FICHE, trouvée à la souris avant tout glisser ; rien
// si la fiche n'en a pas.
[[nodiscard]] std::optional<ImVec2> HeldPlace(PickerProbe& probe) {
  const ImGuiWindow* sheet = PickerProbe::Active("##fiche");
  REQUIRE(sheet != nullptr);
  for (float y = sheet->Pos.y + 2.0F; y < sheet->Pos.y + sheet->Size.y; y += kRowStepPixels) {
    for (float x = sheet->Pos.x + kEdgeInsetPixels; x < sheet->Pos.x + sheet->Size.x;
         x += kClickStepPixels) {
      if (probe.MoveTo(ImVec2(x, y)).hovered_piece.has_value()) {
        return ImVec2(x, y);
      }
    }
  }
  return std::nullopt;
}

// TIRE L'OBJET DU SAC sur la fiche, la balaie jusqu'à une place qui l'accepte,
// et l'y lâche ; rien si aucune ne s'est allumée. Une place est une cible plus
// petite que la fiche : la fenêtre entière, qui prend aussi l'objet, ne compte
// pas.
[[nodiscard]] std::optional<ArmoryWindowAction> DropOnSheet(PickerProbe& probe,
                                                            ArmoryBagSource& bag) {
  GrabFromBag(probe, bag);
  const ImGuiWindow* sheet = PickerProbe::Active("##fiche");
  REQUIRE(sheet != nullptr);
  const ImRect inside(sheet->Pos,
                      ImVec2(sheet->Pos.x + sheet->Size.x, sheet->Pos.y + sheet->Size.y));
  bool over_target = false;
  for (float y = inside.Min.y + 2.0F; y < inside.Max.y && !over_target; y += kRowStepPixels) {
    for (float x = inside.Min.x + kEdgeInsetPixels; x < inside.Max.x && !over_target;
         x += kClickStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      over_target = GImGui->DragDropAcceptIdCurr != 0 &&
                    GImGui->DragDropAcceptIdCurrRectSurface < inside.GetArea();
    }
  }
  const ArmoryWindowAction dropped = DropHere(probe);
  if (!over_target) {
    return std::nullopt;
  }
  return dropped;
}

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

TEST_CASE("Armurerie : l'objet du sac choisi dans le sélecteur part en dépôt pour la place",
          "[ui][armory]") {
  PickerProbe probe;
  const std::vector<ArmoryPieceView> bag = {LooseItem()};
  probe.sample.view.bag_items = bag;
  const std::optional<std::uint8_t> place =
      probe.OpenPicker([&probe](ArmoryLayer layer, std::uint8_t candidate) {
        const auto found = ro::ui::ArmoryPlaceChoicesOf(probe.state, probe.sample.view, probe.Set(),
                                                        layer, candidate, {});
        return !found.bag_choices.empty() && found.bag_choices[0].bar == ArmoryPlaceBar::kNone;
      });
  REQUIRE(place.has_value());
  const ArmoryLayer layer = probe.state.picker.layer;
  // La recherche ne laisse que lui, sous le titre de son groupe.
  std::ranges::copy(std::string_view("sacoche"), probe.state.picker.search);
  static_cast<void>(probe.Frame());
  const ImGuiWindow* list = PickerProbe::Active("/##choix");
  REQUIRE(list != nullptr);

  const std::optional<ArmoryWindowAction> action = probe.ClickEach(
      *list,
      [](const ArmoryWindowAction& shown) { return shown.verb == ArmoryVerb::kDepositToPlace; });
  REQUIRE(action.has_value());
  CHECK(action->bag_slot == kBagItemSlot);
  CHECK(action->set_no == kFirstSet);
  CHECK(action->layer == layer);
  CHECK(action->place == *place);
}

TEST_CASE("Armurerie : un objet tiré de l'Inventory sur une place s'y range, ou s'y pose",
          "[ui][armory]") {
  PickerProbe probe;
  const std::vector<ArmoryPieceView> bag = {LooseItem()};
  probe.sample.view.bag_items = bag;
  ArmoryBagSource source{.from_right_px = kBagFromRightPixels};

  SECTION("un objet du sac : déposé pour la place") {
    source.slot = kBagItemSlot;
    const std::optional<ArmoryWindowAction> dropped = DropOnSheet(probe, source);
    REQUIRE(dropped.has_value());
    CHECK(dropped->verb == ArmoryVerb::kDepositToPlace);
    CHECK(dropped->bag_slot == kBagItemSlot);
    CHECK(dropped->set_no == kFirstSet);
    CHECK(ro::ui::ArmoryPieceFits(bag[0], dropped->layer, dropped->place));
    CHECK(dropped->unplaced_reason.empty());
  }
  SECTION("un objet porté, tiré de l'équipement : rangé puis posé") {
    source.slot = kBagItemSlot;
    source.from = ro::ui::ItemHolder::kEquipment;
    source.worn = true;
    const std::optional<ArmoryWindowAction> dropped = DropOnSheet(probe, source);
    REQUIRE(dropped.has_value());
    CHECK(dropped->verb == ArmoryVerb::kDepositToPlace);
    CHECK(dropped->bag_slot == kBagItemSlot);
  }
  SECTION("une pièce sur moi : posée sans dépôt") {
    constexpr std::uint16_t kOnMeSlot = 44;
    const auto on_me = std::ranges::find_if(probe.sample.pieces, [](const ArmoryPieceView& piece) {
      return piece.place == ro::ui::ArmoryPlace::kOnMe && !piece.lost && !piece.pending;
    });
    REQUIRE(on_me != probe.sample.pieces.end());
    on_me->bag_slot = kOnMeSlot;
    on_me->general_places = bag[0].general_places;
    on_me->costume_places = bag[0].costume_places;
    source.slot = kOnMeSlot;
    const std::optional<ArmoryWindowAction> dropped = DropOnSheet(probe, source);
    REQUIRE(dropped.has_value());
    CHECK(dropped->verb == ArmoryVerb::kSetPlace);
    CHECK(dropped->piece_no == on_me->piece_no);
  }
  SECTION("les gestes fermés : aucune place ne s'allume") {
    source.slot = kBagItemSlot;
    probe.sample.view.blocked = true;
    CHECK_FALSE(DropOnSheet(probe, source).has_value());
  }
  SECTION("une place du sac que l'armurerie ne connaît pas : rien") {
    source.slot = kBagItemSlot + 1;
    CHECK_FALSE(DropOnSheet(probe, source).has_value());
  }
}

TEST_CASE("Armurerie : un objet lâché sur une place qui ne le prend pas se range, et dit pourquoi",
          "[ui][armory]") {
  PickerProbe probe;
  const std::vector<ArmoryPieceView> bag = {PlacelessItem()};
  probe.sample.view.bag_items = bag;
  const std::optional<ImVec2> place = HeldPlace(probe);
  REQUIRE(place.has_value());
  ArmoryBagSource source{.from_right_px = kBagFromRightPixels};
  source.slot = kBagItemSlot;
  GrabFromBag(probe, source);
  // Deux images au-dessus : la cible prend l'objet à la seconde.
  static_cast<void>(probe.MoveTo(*place));
  static_cast<void>(probe.MoveTo(*place));
  const ArmoryWindowAction dropped = DropHere(probe);
  // LA FENÊTRE LE RANGE ; la place dit pourquoi elle ne l'a pas pris.
  CHECK(dropped.verb == ArmoryVerb::kDeposit);
  CHECK(dropped.bag_slot == kBagItemSlot);
  CHECK(dropped.set_no == kFirstSet);
  CHECK(dropped.unplaced_reason == "Elle ne va pas à cette place.");
}
