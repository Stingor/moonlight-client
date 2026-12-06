// TOUTE LA FENÊTRE DE L'ARMURERIE PREND CE QUE L'INVENTORY Y LÂCHE, quel que
// soit l'onglet : Costumes, Pièces, Sur moi, Sets, fiche ouverte ou non. Même
// règle que la zone de dépôt, même DEPOSIT. Une liste — la table de l'onglet
// Pièces, celle de l'onglet Sur moi, la grille des sets — est une cible plus
// petite : c'est elle qui reçoit l'objet lâché sur elle, et elle qui s'éclaire.
//
// Une place de fiche ouverte garde son sens : voir
// `armory_place_picker_test.cpp`, où une place passe devant la fenêtre.

#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryBagSource;
using ro::test_support::ArmoryProbe;
using ro::test_support::DropHere;
using ro::test_support::GrabFromBag;
using ro::test_support::kEdgeInsetPixels;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
constexpr std::uint16_t kBagSlot = 7;
// Le liseré d'une cible qu'on peut viser, celui que la fenêtre dessine
// (`kArmoryDropLitColor`).
constexpr ImU32 kLitEdgeColor = IM_COL32(74, 136, 220, 255);

// LA FENÊTRE-ENFANT dont le nom contient `name` — la table ou la grille —,
// nulle si elle n'est pas dessinée.
[[nodiscard]] const ImGuiWindow* ActiveChild(std::string_view name) {
  const ImGuiWindow* found = nullptr;
  for (const ImGuiWindow* window : GImGui->Windows) {
    if (window->WasActive && std::string_view(window->Name).find(name) != std::string_view::npos) {
      found = window;
    }
  }
  return found;
}

// LE LISERÉ DESSINÉ DANS LA LISTE en fait-il le tour : ses sommets couvrent-ils
// `inside`, la liste moins une marge ?
[[nodiscard]] bool PaintedAround(const ImGuiWindow& list, const ImRect& inside) {
  constexpr float kFar = std::numeric_limits<float>::max();
  ImRect painted(ImVec2(kFar, kFar), ImVec2(-kFar, -kFar));
  bool any = false;
  for (const ImDrawVert& vertex : list.DrawList->VtxBuffer) {
    if (vertex.col == kLitEdgeColor) {
      painted.Add(vertex.pos);
      any = true;
    }
  }
  return any && painted.Contains(inside);
}

// CE QU'UN OBJET DU SAC LÂCHÉ AU MILIEU DE LA LISTE PRODUIT, et si la cible
// posée sous lui couvrait toute la liste, éclairage compris.
struct ListDrop {
  bool accepted = false;
  bool covers_list = false;
  // La cible qui reçoit l'objet est plus petite que la fenêtre : la liste, et
  // non la fenêtre entière.
  bool list_wins = false;
  bool lit = false;
  // Le liseré dessiné sur la liste en fait tout le tour.
  bool painted_around = false;
  ArmoryWindowAction dropped;
};

[[nodiscard]] ListDrop DropOnList(ArmoryProbe& probe, ArmoryBagSource& bag, std::string_view list) {
  GrabFromBag(probe, bag);
  const ImGuiWindow* const child = ActiveChild(list);
  REQUIRE(child != nullptr);
  const ImVec2 least(child->Pos.x + kEdgeInsetPixels, child->Pos.y + kEdgeInsetPixels);
  const ImVec2 most(child->Pos.x + child->Size.x - kEdgeInsetPixels,
                    child->Pos.y + child->Size.y - kEdgeInsetPixels);
  const ImVec2 middle((least.x + most.x) * 0.5F, (least.y + most.y) * 0.5F);

  ListDrop result;
  // Deux images au-dessus : la cible prend l'objet à la première, et ne
  // s'éclaire qu'à partir de la seconde.
  static_cast<void>(probe.MoveTo(middle));
  static_cast<void>(probe.MoveTo(middle));
  const ImGuiContext& imgui = *GImGui;
  result.accepted = imgui.DragDropAcceptIdCurr != 0;
  result.covers_list = result.accepted && imgui.DragDropTargetRect.Contains(ImRect(least, most));
  result.list_wins = result.accepted &&
                     imgui.DragDropAcceptIdCurrRectSurface < ArmoryProbe::Window().Rect().GetArea();
  result.lit = result.accepted && imgui.DragDropPayload.Preview;
  result.painted_around = PaintedAround(*child, ImRect(least, most));
  result.dropped = DropHere(probe);
  return result;
}

}  // namespace

TEST_CASE("Armurerie : un objet de l'Inventory lâché sur une liste se dépose", "[ui][armory]") {
  ArmoryBagSource bag{.slot = kBagSlot};

  SECTION("la table de l'onglet Pièces") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    const ListDrop drop = DropOnList(probe, bag, "##pieces");
    CHECK(drop.accepted);
    CHECK(drop.covers_list);
    CHECK(drop.list_wins);
    CHECK(drop.lit);
    CHECK(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kDeposit);
    CHECK(drop.dropped.bag_slot == kBagSlot);
  }
  SECTION("la table de l'onglet Sur moi") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kOnMe);
    const ListDrop drop = DropOnList(probe, bag, "##sur_moi");
    CHECK(drop.covers_list);
    CHECK(drop.list_wins);
    CHECK(drop.lit);
    CHECK(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kDeposit);
    CHECK(drop.dropped.bag_slot == kBagSlot);
  }
  SECTION("la grille des sets, sans fiche ouverte") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kSets);
    const ListDrop drop = DropOnList(probe, bag, "##grille");
    CHECK(drop.covers_list);
    CHECK(drop.list_wins);
    CHECK(drop.lit);
    CHECK(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kDeposit);
    CHECK(drop.dropped.bag_slot == kBagSlot);
  }
  SECTION("une pièce portée se dépose aussi") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    bag.worn = true;
    const ListDrop drop = DropOnList(probe, bag, "##pieces");
    CHECK(drop.dropped.verb == ArmoryVerb::kDeposit);
  }
}

TEST_CASE("Armurerie : une liste ne prend pas ce que la zone refuserait", "[ui][armory]") {
  ArmoryBagSource bag{.slot = kBagSlot};

  SECTION("ce que l'armurerie refuserait") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    bag.armory_takes = false;
    const ListDrop drop = DropOnList(probe, bag, "##pieces");
    CHECK_FALSE(drop.accepted);
    CHECK_FALSE(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
  }
  // `app` nomme les places du sac dont l'étagère n'a plus de place.
  const std::array<std::uint16_t, 1> full = {kBagSlot};
  SECTION("ce que son étagère, pleine, refuserait : la table") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    probe.sample.view.shelf_full_slots = full;
    const ListDrop drop = DropOnList(probe, bag, "##pieces");
    CHECK_FALSE(drop.accepted);
    CHECK_FALSE(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
  }
  SECTION("ce que son étagère, pleine, refuserait : la grille") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kSets);
    probe.sample.view.shelf_full_slots = full;
    const ListDrop drop = DropOnList(probe, bag, "##grille");
    CHECK_FALSE(drop.accepted);
    CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
  }
  SECTION("l'étagère pleine d'un autre objet ne retient pas celui-ci") {
    const std::array<std::uint16_t, 1> other = {kBagSlot + 1};
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    probe.sample.view.shelf_full_slots = other;
    CHECK(DropOnList(probe, bag, "##pieces").dropped.verb == ArmoryVerb::kDeposit);
  }
  SECTION("l'armurerie non tenue : la table") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
    probe.sample.view.blocked = true;
    const ListDrop drop = DropOnList(probe, bag, "##pieces");
    CHECK_FALSE(drop.accepted);
    CHECK_FALSE(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
  }
  SECTION("l'armurerie non tenue : la grille") {
    ArmoryProbe probe(kSmallSample, ArmoryTab::kSets);
    probe.sample.view.blocked = true;
    const ListDrop drop = DropOnList(probe, bag, "##grille");
    CHECK_FALSE(drop.accepted);
    CHECK_FALSE(drop.painted_around);
    CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
  }
}

namespace {

// CE QU'UN OBJET DU SAC LÂCHÉ EN HAUT DE LA FENÊTRE, sur le champ de recherche
// — hors de toute liste —, produit, et si la cible posée sous lui était la
// fenêtre entière, éclairage compris.
struct WindowDrop {
  bool accepted = false;
  bool whole_window = false;
  bool lit = false;
  // Le liseré dessiné sur la fenêtre en fait tout le tour.
  bool painted_around = false;
  ArmoryWindowAction dropped;
};

[[nodiscard]] WindowDrop DropOnWindow(ArmoryProbe& probe, ArmoryBagSource& bag) {
  GrabFromBag(probe, bag);
  const ImGuiWindow& window = ArmoryProbe::Window();
  const ImRect inner = window.InnerRect;
  const ImVec2 over_search(inner.Min.x + kEdgeInsetPixels, inner.Min.y + kEdgeInsetPixels);
  const ImRect inside(ImVec2(window.Pos.x + kEdgeInsetPixels, window.Pos.y + kEdgeInsetPixels),
                      ImVec2(window.Pos.x + window.Size.x - kEdgeInsetPixels,
                             window.Pos.y + window.Size.y - kEdgeInsetPixels));

  WindowDrop result;
  // Deux images au-dessus : la cible prend l'objet à la première, et ne
  // s'éclaire qu'à partir de la seconde.
  static_cast<void>(probe.MoveTo(over_search));
  static_cast<void>(probe.MoveTo(over_search));
  const ImGuiContext& imgui = *GImGui;
  result.accepted = imgui.DragDropAcceptIdCurr != 0;
  result.whole_window =
      result.accepted && imgui.DragDropAcceptIdCurrRectSurface >= window.Rect().GetArea();
  result.lit = result.accepted && imgui.DragDropPayload.Preview;
  result.painted_around = PaintedAround(window, inside);
  result.dropped = DropHere(probe);
  return result;
}

// L'ONGLET DEMANDÉ, avec une collection de costumes vide pour que l'onglet
// Costumes existe.
struct TabProbe : ArmoryProbe {
  explicit TabProbe(ArmoryTab tab) : ArmoryProbe(kSmallSample, tab) { sample.view.looks = &looks; }
  ro::ui::ArmoryLooksView looks;
};

}  // namespace

TEST_CASE("Armurerie : toute la fenêtre prend ce que l'Inventory y lâche, quel que soit l'onglet",
          "[ui][armory]") {
  ArmoryBagSource bag{.slot = kBagSlot};
  ArmoryTab tab = ArmoryTab::kLooks;
  bool sheet_open = false;
  SECTION("Costumes") { tab = ArmoryTab::kLooks; }
  SECTION("Pièces") { tab = ArmoryTab::kPieces; }
  SECTION("Sur moi") { tab = ArmoryTab::kOnMe; }
  SECTION("Sets") { tab = ArmoryTab::kSets; }
  SECTION("Sets, une fiche ouverte") {
    tab = ArmoryTab::kSets;
    sheet_open = true;
  }
  TabProbe probe(tab);
  if (sheet_open) {
    REQUIRE_FALSE(probe.sample.view.sets.empty());
    probe.state.open_set = probe.sample.view.sets.front().set_no;
  }
  const WindowDrop drop = DropOnWindow(probe, bag);
  CHECK(probe.state.tab == tab);
  CHECK(drop.accepted);
  CHECK(drop.whole_window);
  CHECK(drop.lit);
  CHECK(drop.painted_around);
  CHECK(drop.dropped.verb == ArmoryVerb::kDeposit);
  CHECK(drop.dropped.bag_slot == kBagSlot);
}

TEST_CASE("Armurerie : la fenêtre ne prend pas ce que la zone refuserait", "[ui][armory]") {
  ArmoryBagSource bag{.slot = kBagSlot};
  TabProbe probe(ArmoryTab::kLooks);
  const std::array<std::uint16_t, 1> full = {kBagSlot};
  SECTION("ce que l'armurerie refuserait") { bag.armory_takes = false; }
  SECTION("une pièce du Storage") { bag.from = ro::ui::ItemHolder::kStorage; }
  SECTION("ce que son étagère, pleine, refuserait") { probe.sample.view.shelf_full_slots = full; }
  SECTION("l'armurerie non tenue") { probe.sample.view.blocked = true; }
  const WindowDrop drop = DropOnWindow(probe, bag);
  CHECK_FALSE(drop.accepted);
  CHECK_FALSE(drop.painted_around);
  CHECK(drop.dropped.verb == ArmoryVerb::kNothing);
}
