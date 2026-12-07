// L'ARMURERIE À TOUTE ÉCHELLE D'INTERFACE, de la plus petite à la plus grande,
// par `SetInterfaceScale` : chaque onglet et chaque surface qu'il ouvre —
// fiche d'un set, menus, sélecteur d'une place, boîtes de question.
//
// Ce qui se vérifie, à la taille d'usine comme à la taille minimale : rien ne
// descend sous le pied de la fenêtre ; rien ne dépasse le bord droit de ce qui
// le contient, ni dans la fenêtre, ni dans une table, ni dans un menu ; un
// menu reste dans l'écran. Sur les grilles, à la taille d'usine : la grille
// ne laisse pas la place d'une colonne vide, et chaque zone de clic tient sur
// sa case, d'un joint à l'autre.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/i18n.h"
#include "ro/ui/armory_journal.h"
#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/ui_context.h"

#include "armory_probe.h"
#include "armory_samples.h"
#include "armory_scale_samples.h"

using ro::test_support::ArmoryProbe;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr std::array<float, 5> kScales = {ro::ui::kSmallestInterfaceScale, 1.0F, 1.25F, 1.5F,
                                          ro::ui::kLargestInterfaceScale};
constexpr int kPieceCount = 24;
// La grille d'icônes en remplit plus d'une rangée, même à la plus grande échelle.
constexpr int kGridPieceCount = 120;
// Ce que l'arrondi d'ImGui laisse passer : il pose au pixel près.
constexpr float kEdgeSlackPixels = 1.0F;
// Le pas d'un balayage de grille, et l'incertitude qu'il laisse sur un bord.
constexpr float kLineStepPixels = 1.0F;
constexpr float kSpanSlackPixels = 1.5F;
// Le pas d'un balayage qui cherche un clic.
constexpr float kClickStepPixels = 8.0F;
// La carte d'un set et son interstice, en pixels de l'art d'origine.
constexpr float kCardWidthPixels = 132.0F;
constexpr float kCardGapPixels = 8.0F;
// L'interstice entre deux vignettes de costume.
constexpr float kTileGapPixels = 6.0F;
// La case d'une icône : celle de l'Inventory, jointive, sans échelle.
constexpr float kIconCellPixels = ro::ui::kItemCellPixels;

// LES SURFACES ÉPROUVÉES.
enum class Surface : std::uint8_t {
  kSetsGrid,
  kSetSheet,
  kSetSheetCostume,
  // La fiche d'un set verrouillé, et le motif du verrou.
  kSetLocked,
  kSetRenaming,
  kSetDelete,
  kPlacePicker,
  kHueMenu,
  kSetCardMenu,
  kSheetPlaceMenu,
  kPieceRows,
  kPieceRowMenu,
  kPieceGrid,
  kGroupPrompt,
  kOnMe,
  kLooks,
  kLookMenu,
  // La collection qui n'est pas arrivée, et son avis.
  kLooksFailed,
  // Tous les looks acquis : chaque palier est atteint.
  kLooksAllTiers,
  kJournal,
};

constexpr std::array<Surface, 20> kSurfaces = {
    Surface::kSetsGrid,       Surface::kSetSheet,    Surface::kSetSheetCostume,
    Surface::kSetLocked,      Surface::kSetRenaming, Surface::kSetDelete,
    Surface::kPlacePicker,    Surface::kHueMenu,     Surface::kSetCardMenu,
    Surface::kSheetPlaceMenu, Surface::kPieceRows,   Surface::kPieceRowMenu,
    Surface::kPieceGrid,      Surface::kGroupPrompt, Surface::kOnMe,
    Surface::kLooks,          Surface::kLookMenu,    Surface::kLooksFailed,
    Surface::kLooksAllTiers,  Surface::kJournal};

// CE QUE LA LANGUE ÉLARGIT : les lignes calées à droite et les aides, dans
// chaque onglet qui en porte.
constexpr std::array<Surface, 6> kWordySurfaces = {Surface::kSetSheet,    Surface::kSetLocked,
                                                   Surface::kSetRenaming, Surface::kPieceRows,
                                                   Surface::kLooks,       Surface::kLooksAllTiers};

[[nodiscard]] ArmoryTab TabOf(Surface surface) {
  switch (surface) {
    case Surface::kPieceRows:
    case Surface::kPieceRowMenu:
    case Surface::kPieceGrid:
    case Surface::kGroupPrompt:
      return ArmoryTab::kPieces;
    case Surface::kOnMe:
      return ArmoryTab::kOnMe;
    case Surface::kLooks:
    case Surface::kLookMenu:
    case Surface::kLooksFailed:
    case Surface::kLooksAllTiers:
      return ArmoryTab::kLooks;
    case Surface::kJournal:
      return ArmoryTab::kJournal;
    default:
      return ArmoryTab::kSets;
  }
}

struct ScaleProbe : ArmoryProbe {
  ro::test_support::ArmoryLookSample collection;
  ro::ui::ArmoryJournalView journal = ro::test_support::ArmorySampleJournal();
  float scale = 1.0F;

  ScaleProbe(float wanted_scale, Surface surface)
      : ArmoryProbe(surface == Surface::kPieceGrid ? kGridPieceCount : kPieceCount, TabOf(surface)),
        scale(wanted_scale) {
    // L'ÉCRAN GRANDIT AVEC L'ÉCHELLE : on ne double l'interface que sur un
    // écran qui la tient.
    const float screen = std::max(1.0F, scale);
    viewport = ro::ui::Viewport{.width_px = ro::test_support::kArmoryViewport.width_px * screen,
                                .height_px = ro::test_support::kArmoryViewport.height_px * screen};
    ui.SetInterfaceScale(scale);
    sample.view.organize = true;
    sample.view.looks = &collection.view;
    sample.view.journal = &journal;
  }

  [[nodiscard]] std::uint16_t FirstSet() const { return sample.sets.front().set_no; }
};

[[nodiscard]] const ImGuiWindow& ArmoryWindow() { return ArmoryProbe::Window(); }

// LES FENÊTRES QUE L'ARMURERIE A POSÉES À CETTE IMAGE : la sienne, ses
// enfants, et les menus ouverts.
[[nodiscard]] std::vector<const ImGuiWindow*> ArmoryWindows() {
  const ImGuiWindow* root = &ArmoryWindow();
  std::vector<const ImGuiWindow*> windows;
  for (const ImGuiWindow* window : GImGui->Windows) {
    if (window->WasActive && !window->Hidden && window->RootWindow == root) {
      windows.push_back(window);
    }
  }
  for (const ImGuiPopupData& popup : GImGui->OpenPopupStack) {
    if (popup.Window != nullptr && popup.Window->WasActive) {
      windows.push_back(popup.Window);
    }
  }
  return windows;
}

[[nodiscard]] const ImGuiWindow* ChildNamed(const char* part) {
  const ImGuiWindow* found = nullptr;
  for (const ImGuiWindow* window : ArmoryWindows()) {
    if (window->ParentWindow != nullptr &&
        std::string(window->Name).find(part) != std::string::npos) {
      found = window;
    }
  }
  return found;
}

[[nodiscard]] bool PopupShown() {
  return std::ranges::any_of(GImGui->OpenPopupStack, [](const ImGuiPopupData& popup) {
    return popup.Window != nullptr && popup.Window->WasActive;
  });
}

// CLIQUE EN BALAYANT LA ZONE jusqu'à ce qu'un menu s'ouvre ; `undo` défait ce
// qu'un clic manqué a changé.
bool ClickUntilPopup(ScaleProbe& probe, ImGuiMouseButton button, ImVec2 least, ImVec2 most,
                     const std::function<void()>& undo) {
  for (float y = least.y; y < most.y; y += kClickStepPixels * probe.scale) {
    for (float x = least.x; x < most.x; x += kClickStepPixels * probe.scale) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      if (GImGui->HoveredId == 0 && button == ImGuiMouseButton_Left) {
        continue;
      }
      static_cast<void>(probe.Click(button));
      static_cast<void>(probe.Frame());
      if (PopupShown()) {
        return true;
      }
      undo();
      probe.Settle();
    }
  }
  return false;
}

// LE BAS DE LA BARRE DES ONGLETS : ce qui s'ouvre se cherche dessous.
[[nodiscard]] ImVec2 BelowTabs() {
  const ImGuiWindow& window = ArmoryWindow();
  return ImVec2(window.Pos.x + ro::test_support::kEdgeInsetPixels,
                window.DC.CursorStartPos.y + 2.0F * ImGui::GetFrameHeightWithSpacing());
}

[[nodiscard]] ImVec2 WindowFar() {
  const ImGuiWindow& window = ArmoryWindow();
  return ImVec2(window.Pos.x + window.Size.x - ro::test_support::kEdgeInsetPixels,
                window.Pos.y + window.Size.y);
}

// OUVRE LA SURFACE ; faux si elle n'a pas pu s'ouvrir.
bool Open(ScaleProbe& probe, Surface surface) {
  ro::ui::ArmoryWindowState& state = probe.state;
  const std::uint16_t set_no = probe.FirstSet();
  switch (surface) {
    case Surface::kSetSheet:
    case Surface::kSetRenaming:
    case Surface::kSetDelete:
    case Surface::kPlacePicker:
    case Surface::kHueMenu:
    case Surface::kSheetPlaceMenu:
      state.open_set = set_no;
      break;
    case Surface::kSetSheetCostume:
      state.open_set = set_no;
      state.sheet_layer = ro::ui::ArmoryLayer::kCostume;
      break;
    case Surface::kPieceGrid:
      state.pieces_grid = true;
      break;
    case Surface::kSetLocked:
      probe.sample.sets.front().locked = true;
      ++probe.sample.view.revision;
      state.open_set = set_no;
      break;
    case Surface::kLooksFailed:
      probe.collection.view.looks = {};
      probe.collection.view.failed = true;
      break;
    case Surface::kLooksAllTiers:
      for (ro::ui::ArmoryLookView& look : probe.collection.looks) {
        look.acquired = true;
      }
      ++probe.collection.view.revision;
      break;
    default:
      break;
  }
  probe.Settle();
  const auto reset_sheet = [&state, set_no] {
    state.open_set = set_no;
    state.renaming = false;
    state.copying = false;
    state.delete_asked = false;
    state.picker.place.reset();
    state.tab_request = ArmoryTab::kSets;
  };
  switch (surface) {
    case Surface::kSetRenaming:
      state.renaming = true;
      break;
    case Surface::kSetDelete:
      state.delete_asked = true;
      break;
    case Surface::kPlacePicker:
      state.picker.set_no = set_no;
      state.picker.layer = ro::ui::ArmoryLayer::kGeneral;
      state.picker.place = std::uint8_t{0};
      state.picker.asked = true;
      break;
    case Surface::kGroupPrompt: {
      const ImVec2 far = WindowFar();
      const ImGuiWindow& window = ArmoryWindow();
      static_cast<void>(
          probe.MoveTo(ImVec2((window.Pos.x + far.x) * 0.5F, (window.Pos.y + far.y) * 0.5F)));
      REQUIRE(ro::ui::AskArmoryGroup(state, true, {1, 2, 3}));
      break;
    }
    case Surface::kHueMenu: {
      // L'EN-TÊTE DE LA FICHE : ses boutons, sur ses deux premières lignes.
      const ImVec2 from = BelowTabs();
      const ImVec2 to(WindowFar().x, from.y + 2.0F * ImGui::GetFrameHeightWithSpacing());
      return ClickUntilPopup(probe, ImGuiMouseButton_Left,
                             ImVec2(from.x, from.y - ImGui::GetFrameHeightWithSpacing()), to,
                             reset_sheet);
    }
    case Surface::kSetCardMenu:
    case Surface::kSheetPlaceMenu:
    case Surface::kPieceRowMenu:
    case Surface::kLookMenu:
      return ClickUntilPopup(probe, ImGuiMouseButton_Right, BelowTabs(), WindowFar(), reset_sheet);
    default:
      break;
  }
  probe.Settle();
  return true;
}

// ── Les invariants ────────────────────────────────────────────────────────

void CheckFooter(const ScaleProbe& probe) {
  const ImGuiWindow& window = ArmoryWindow();
  const float footer_top = window.Pos.y + window.Size.y - ro::ui::SkinFooterHeight(probe.art);
  CHECK(window.DC.CursorMaxPos.y <= footer_top + kEdgeSlackPixels);
}

// RIEN AU-DELÀ DU BORD DROIT de la fenêtre qui le pose ; un menu reste dans
// l'écran.
void CheckRightEdges(const ScaleProbe& probe) {
  for (const ImGuiWindow* window : ArmoryWindows()) {
    CAPTURE(window->Name);
    CHECK(window->DC.CursorMaxPos.x <= window->WorkRect.Max.x + kEdgeSlackPixels);
    if ((window->Flags & ImGuiWindowFlags_Popup) != 0) {
      CHECK(window->Pos.x >= -kEdgeSlackPixels);
      CHECK(window->Pos.y >= -kEdgeSlackPixels);
      CHECK(window->Pos.x + window->Size.x <= probe.viewport.width_px + kEdgeSlackPixels);
      CHECK(window->Pos.y + window->Size.y <= probe.viewport.height_px + kEdgeSlackPixels);
    }
  }
}

// LES COLONNES D'UNE TABLE À LARGEUR FIXE tiennent leur contenu : une heure,
// les boutons d'une pièce n'y sont pas rognés. Celles qui s'étirent — un nom,
// un geste, de toute longueur, que leur colonne coupe — gardent une largeur
// où il se lit : les colonnes fixes ne les écrasent pas.
void CheckTableColumns(float scale) {
  constexpr float kLeastStretchPixels = 60.0F;
  const ImGuiWindow* root = &ArmoryWindow();
  ImGuiContext& g = *GImGui;
  for (int rank = 0; rank < g.Tables.GetMapSize(); ++rank) {
    const ImGuiTable* table = g.Tables.TryGetMapData(rank);
    if (table == nullptr || table->OuterWindow == nullptr ||
        table->OuterWindow->RootWindow != root || table->LastFrameActive < g.FrameCount - 1) {
      continue;
    }
    for (int column = 0; column < table->ColumnsCount; ++column) {
      const ImGuiTableColumn& at = table->Columns[column];
      if (!at.IsEnabled) {
        continue;
      }
      CAPTURE(table->OuterWindow->Name, column);
      if ((at.Flags & ImGuiTableColumnFlags_WidthFixed) != 0) {
        CHECK(std::max(at.ContentMaxXUnfrozen, at.ContentMaxXFrozen) <=
              at.WorkMaxX + kEdgeSlackPixels);
      } else {
        CHECK(at.WidthGiven >= kLeastStretchPixels * scale - kEdgeSlackPixels);
      }
    }
  }
}

void CheckLayout(const ScaleProbe& probe) {
  CheckFooter(probe);
  CheckRightEdges(probe);
  CheckTableColumns(probe.scale);
}

// ── Les grilles ───────────────────────────────────────────────────────────

struct Span {
  std::uint32_t key = 0;
  float from = 0.0F;
  float to = 0.0F;
};

// LES ZONES DE CLIC sur une ligne de la grille, de gauche à droite.
[[nodiscard]] std::vector<Span> SweepLine(
    ScaleProbe& probe, const ImGuiWindow& grid, float y,
    const std::function<std::uint32_t(const ArmoryWindowAction&)>& key_of) {
  std::vector<Span> spans;
  for (float x = grid.InnerClipRect.Min.x; x < grid.InnerClipRect.Max.x; x += kLineStepPixels) {
    const std::uint32_t key = key_of(probe.MoveTo(ImVec2(x, y)));
    if (key == 0) {
      continue;
    }
    if (spans.empty() || spans.back().key != key) {
      spans.push_back(Span{.key = key, .from = x, .to = x});
    } else {
      spans.back().to = x;
    }
  }
  return spans;
}

// LA GRILLE REMPLIT SA LARGEUR, et ses zones de clic tiennent sur leurs cases.
// `cell` : la largeur attendue d'une case, ou zéro pour la lire sur la
// première.
void CheckGrid(ScaleProbe& probe, const char* grid_name, float row_inset, float cell, float gap,
               const std::function<std::uint32_t(const ArmoryWindowAction&)>& key_of) {
  const ImGuiWindow* grid = ChildNamed(grid_name);
  REQUIRE(grid != nullptr);
  const ImGuiWindow& at = *grid;
  const std::vector<Span> spans = SweepLine(probe, at, at.InnerClipRect.Min.y + row_inset, key_of);
  REQUIRE(spans.size() >= 2);
  const float width = cell > 0.0F ? cell : spans.front().to - spans.front().from + kLineStepPixels;
  const float step = width + gap;
  const float left = spans.front().from;
  for (std::size_t rank = 0; rank < spans.size(); ++rank) {
    CAPTURE(grid_name, rank, spans[rank].from, spans[rank].to, width, step);
    CHECK(std::abs(spans[rank].from - (left + static_cast<float>(rank) * step)) <=
          kSpanSlackPixels);
    CHECK(std::abs(spans[rank].to + kLineStepPixels - spans[rank].from - width) <=
          kSpanSlackPixels);
  }
  // LA PLACE QUI RESTE À DROITE ne tient pas une case de plus.
  const float free = at.WorkRect.Max.x - (spans.back().to + kLineStepPixels);
  CAPTURE(grid_name, at.WorkRect.Max.x, free, step, spans.size());
  CHECK(free < step);
  CHECK(free >= -kSpanSlackPixels);
}

void CheckGrids(ScaleProbe& probe, Surface surface) {
  const float scale = probe.scale;
  switch (surface) {
    case Surface::kSetsGrid:
      CheckGrid(probe, "##grille", ro::test_support::kEdgeInsetPixels * scale,
                kCardWidthPixels * scale, kCardGapPixels * scale,
                [](const ArmoryWindowAction& action) {
                  return std::uint32_t{action.hovered_set.value_or(std::uint16_t{0})};
                });
      break;
    case Surface::kPieceGrid:
      CheckGrid(probe, "##grille", kIconCellPixels * 0.5F, kIconCellPixels, 0.0F,
                [](const ArmoryWindowAction& action) {
                  return action.hovered_piece.value_or(std::uint32_t{0});
                });
      break;
    case Surface::kLooks:
      CheckGrid(probe, "##grille_looks", ro::test_support::kEdgeInsetPixels * scale, 0.0F,
                kTileGapPixels * scale, [](const ArmoryWindowAction& action) {
                  return action.hovered_look.value_or(std::uint32_t{0});
                });
      break;
    default:
      break;
  }
}

void Resize(ScaleProbe& probe, ImVec2 size) {
  probe.also = [size] { ImGui::SetWindowSize("###armory", size); };
  probe.Settle();
  probe.also = nullptr;
  probe.Settle();
}

}  // namespace

TEST_CASE("Armurerie : à toute échelle, chaque surface tient dans sa fenêtre", "[ui][armory]") {
  for (const float scale : kScales) {
    for (const Surface surface : kSurfaces) {
      CAPTURE(scale, static_cast<int>(surface));
      ScaleProbe probe(scale, surface);
      REQUIRE(Open(probe, surface));
      CheckLayout(probe);
      // LA TAILLE MINIMALE : la fenêtre ne descend pas sous ce que l'onglet
      // demande.
      Resize(probe, ImVec2(1.0F, 1.0F));
      CheckLayout(probe);
    }
  }
}

TEST_CASE("Armurerie : en anglais et en espagnol, les lignes longues tiennent aussi",
          "[ui][armory]") {
  const ro::test_support::FrenchAfter french_after;
  const std::filesystem::path folder =
      std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "lang";
  for (const char* const code : {"en", "es"}) {
    REQUIRE(ro::core::LoadLanguage(folder / (std::string(code) + ".txt"), code).has_value());
    for (const float scale : kScales) {
      for (const Surface surface : kWordySurfaces) {
        CAPTURE(code, scale, static_cast<int>(surface));
        ScaleProbe probe(scale, surface);
        REQUIRE(Open(probe, surface));
        Resize(probe, ImVec2(1.0F, 1.0F));
        CheckLayout(probe);
      }
    }
  }
}

// L'ÉCHELLE CHANGÉE FENÊTRE OUVERTE : le joueur la règle sans refermer
// l'armurerie, et ses tables gardent leurs colonnes d'une image à l'autre.
TEST_CASE("Armurerie : une échelle changée fenêtre ouverte tient aussi", "[ui][armory]") {
  for (const float scale : kScales) {
    for (const Surface surface : {Surface::kPieceRows, Surface::kOnMe, Surface::kJournal}) {
      CAPTURE(scale, static_cast<int>(surface));
      ScaleProbe probe(1.0F, surface);
      REQUIRE(Open(probe, surface));
      const float screen = std::max(1.0F, scale);
      probe.viewport =
          ro::ui::Viewport{.width_px = ro::test_support::kArmoryViewport.width_px * screen,
                           .height_px = ro::test_support::kArmoryViewport.height_px * screen};
      probe.ui.SetInterfaceScale(scale);
      probe.scale = scale;
      probe.Settle();
      CheckLayout(probe);
      Resize(probe, ImVec2(1.0F, 1.0F));
      CheckLayout(probe);
    }
  }
}

namespace {

// L'ARRONDI DESSINÉ AU COIN DE LA PREMIÈRE CARTE : la distance du coin au
// sommet le plus proche du dessin de la carte. Un coin arrondi de rayon `r`
// la porte à `r (√2 − 1)`, moins la frange de l'anticrénelage.
[[nodiscard]] float CardCornerInset(float scale) {
  ScaleProbe probe(scale, Surface::kSetsGrid);
  probe.Settle();
  const ImGuiWindow* grid = ChildNamed("##grille");
  REQUIRE(grid != nullptr);
  const ImVec2 corner = grid->DC.CursorStartPos;
  const float reach = kCardWidthPixels * scale * 0.5F;
  float nearest = reach;
  for (const ImDrawVert& vertex : grid->DrawList->VtxBuffer) {
    const float dx = vertex.pos.x - corner.x;
    const float dy = vertex.pos.y - corner.y;
    if (dx >= -kEdgeSlackPixels && dy >= -kEdgeSlackPixels && dx < reach && dy < reach) {
      nearest = std::min(nearest, std::sqrt(dx * dx + dy * dy));
    }
  }
  return nearest;
}

}  // namespace

// 🔴 LES ARRONDIS SUIVENT L'ÉCHELLE, comme ceux qu'ImGui pose lui-même : à
// deux fois la taille, un coin resté à six pixels d'écran se lit presque droit.
TEST_CASE("Armurerie : l'arrondi d'une carte suit l'échelle", "[ui][armory]") {
  constexpr float kDouble = 2.0F;
  // Ce que la frange garde d'un pixel, à toute échelle : le rapport n'est pas
  // tout à fait double.
  constexpr float kLeastGrowth = 1.5F;
  const float at_one = CardCornerInset(1.0F);
  const float at_double = CardCornerInset(kDouble);
  CAPTURE(at_one, at_double);
  CHECK(at_one > 0.0F);
  CHECK(at_double >= kLeastGrowth * at_one);
}

TEST_CASE("Armurerie : à toute échelle, chaque grille remplit sa largeur", "[ui][armory]") {
  for (const float scale : kScales) {
    for (const Surface surface : {Surface::kSetsGrid, Surface::kPieceGrid, Surface::kLooks}) {
      CAPTURE(scale, static_cast<int>(surface));
      ScaleProbe probe(scale, surface);
      REQUIRE(Open(probe, surface));
      CheckGrids(probe, surface);
    }
  }
}
