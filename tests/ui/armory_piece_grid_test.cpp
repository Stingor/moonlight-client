// LA GRILLE D'ICÔNES DE L'ONGLET PIÈCES, dessinée hors jeu sur une armurerie
// d'essai.
//
// Ce qui se vérifie : le bouton du pied la montre, puis rend la table ; ses
// cases suivent l'ordre de la table, filtre et groupement compris ; une case a
// les gestes d'une ligne — double-clic, Ctrl + clic, clic droit, glisser ; la
// grille prend ce que l'Inventory y lâche ; ses cases sont jointives, à la
// taille de celles de l'Inventory et sans déborder sur leurs voisines ; leur fond
// pavé commence et finit sur elles, sans tranche de tuile dans les marges.

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/inventory_window.h"

#include "armory_probe.h"
#include "armory_samples.h"

using ro::test_support::ArmoryBagSource;
using ro::test_support::ArmoryProbe;
using ro::test_support::DropHere;
using ro::test_support::GrabFromBag;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;

namespace {

constexpr int kSmallSample = 14;
// Le pas d'un balayage de la grille : bien moins qu'une case.
constexpr float kGridStepPixels = 8.0F;
// La bande du bas de la fenêtre où se trouve le bouton de la grille, et le pas
// d'un balayage qui clique.
constexpr float kFooterBandPixels = 160.0F;
constexpr float kClickStepPixels = 6.0F;
constexpr std::uint16_t kBagSlot = 21;

// LA FENÊTRE-ENFANT DE LA GRILLE, ou nulle quand l'onglet montre sa table.
[[nodiscard]] const ImGuiWindow* Grid() {
  for (const ImGuiWindow* window : GImGui->Windows) {
    if (window->WasActive && (window->Flags & ImGuiWindowFlags_ChildWindow) != 0 &&
        std::string_view(window->Name).find("/##grille_") != std::string_view::npos &&
        window->RootWindow == &ArmoryProbe::Window()) {
      return window;
    }
  }
  return nullptr;
}

// LES PIÈCES DES CASES, dans l'ordre de lecture : la grille balayée rangée
// par rangée, chaque pièce notée à sa première rencontre.
[[nodiscard]] std::vector<std::uint32_t> ReadCells(ArmoryProbe& probe) {
  const ImGuiWindow* grid = Grid();
  REQUIRE(grid != nullptr);
  const ImRect inner = grid->InnerRect;
  std::vector<std::uint32_t> seen;
  for (float y = inner.Min.y + 1.0F; y < inner.Max.y; y += kGridStepPixels) {
    for (float x = inner.Min.x + 1.0F; x < inner.Max.x; x += kGridStepPixels) {
      const ArmoryWindowAction hovered = probe.MoveTo(ImVec2(x, y));
      if (hovered.hovered_piece.has_value() &&
          std::ranges::find(seen, *hovered.hovered_piece) == seen.end()) {
        seen.push_back(*hovered.hovered_piece);
      }
    }
  }
  return seen;
}

// CE QUE LA TABLE MONTRERAIT, dans son ordre. L'échantillon n'a que des
// pièces : un rang de ligne y est un rang de pièce.
[[nodiscard]] std::vector<std::uint32_t> TableOrder(const ArmoryProbe& probe) {
  std::vector<std::uint32_t> expected;
  for (const int rank : probe.state.order) {
    expected.push_back(probe.sample.view.pieces[static_cast<std::size_t>(rank)].piece_no);
  }
  return expected;
}

// LA CASE DE CETTE PIÈCE : la souris s'y pose et y reste.
[[nodiscard]] std::optional<ImVec2> FindCell(ArmoryProbe& probe, std::uint32_t piece_no) {
  const ImGuiWindow* grid = Grid();
  REQUIRE(grid != nullptr);
  const ImRect inner = grid->InnerRect;
  for (float y = inner.Min.y + 1.0F; y < inner.Max.y; y += kGridStepPixels) {
    for (float x = inner.Min.x + 1.0F; x < inner.Max.x; x += kGridStepPixels) {
      if (probe.MoveTo(ImVec2(x, y)).hovered_piece == piece_no) {
        return ImVec2(x, y);
      }
    }
  }
  return std::nullopt;
}

// CLIQUE LE BAS DE LA FENÊTRE, de bas en haut, jusqu'à ce que la grille se
// montre ou se cache.
[[nodiscard]] bool ClickLayoutButton(ArmoryProbe& probe) {
  const ImGuiWindow& window = ArmoryProbe::Window();
  const bool before = probe.state.pieces_grid;
  const float bottom = window.Pos.y + window.Size.y;
  for (float y = bottom - 1.0F; y > bottom - kFooterBandPixels; y -= kClickStepPixels) {
    for (float x = window.Pos.x; x < window.Pos.x + window.Size.x; x += kClickStepPixels) {
      static_cast<void>(probe.MoveTo(ImVec2(x, y)));
      if (GImGui->HoveredId == 0) {
        continue;
      }
      static_cast<void>(probe.Click());
      if (probe.state.pieces_grid != before) {
        return true;
      }
    }
  }
  return false;
}

// UNE PIÈCE RANGÉE de l'échantillon.
[[nodiscard]] const ro::ui::ArmoryPieceView& FirstStored(const ArmoryProbe& probe) {
  const auto stored = std::ranges::find_if(
      probe.sample.pieces, [](const auto& piece) { return piece.place == ArmoryPlace::kStored; });
  REQUIRE(stored != probe.sample.pieces.end());
  return *stored;
}

}  // namespace

TEST_CASE("Armurerie : le bouton du pied montre la grille, puis rend la table", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.Settle();
  REQUIRE_FALSE(probe.state.pieces_grid);
  CHECK(Grid() == nullptr);
  REQUIRE(ClickLayoutButton(probe));
  CHECK(probe.state.pieces_grid);
  probe.Settle();
  CHECK(Grid() != nullptr);
  REQUIRE(ClickLayoutButton(probe));
  CHECK_FALSE(probe.state.pieces_grid);
  probe.Settle();
  CHECK(Grid() == nullptr);
}

TEST_CASE("Armurerie : les cases de la grille suivent l'ordre de la table", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.state.pieces_grid = true;
  probe.Settle();
  REQUIRE_FALSE(probe.state.order.empty());
  CHECK(ReadCells(probe) == TableOrder(probe));

  SECTION("le filtre de la recherche") {
    probe.Search("Helm");
    REQUIRE(probe.state.order.size() < static_cast<std::size_t>(kSmallSample));
    CHECK(ReadCells(probe) == TableOrder(probe));
  }
  SECTION("le tri") {
    probe.state.sort = ro::ui::ArmorySort::kFavorite;
    probe.state.sort_descending = true;
    probe.Settle();
    CHECK(ReadCells(probe) == TableOrder(probe));
  }
  SECTION("le groupement : une case par ligne groupée") {
    // Toutes les pièces de même sorte : celles qu'un set cite, ou favorites,
    // restent seules ; les rangées libres se groupent.
    for (ro::ui::ArmoryPieceView& piece : probe.sample.pieces) {
      piece.alike = 1;
      piece.set_nos = {};
      piece.favorite = false;
    }
    ++probe.sample.view.revision;
    probe.state.group_alike = true;
    probe.Settle();
    REQUIRE(probe.state.order.size() < probe.sample.pieces.size());
    CHECK(ReadCells(probe) == TableOrder(probe));
  }
}

TEST_CASE("Armurerie : une case a les gestes d'une ligne", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.state.pieces_grid = true;
  probe.Settle();
  const ro::ui::ArmoryPieceView& stored = FirstStored(probe);
  REQUIRE(FindCell(probe, stored.piece_no).has_value());

  SECTION("le double-clic reprend une pièce rangée") {
    static_cast<void>(probe.Click());
    const ArmoryWindowAction taken = probe.Click();
    CHECK(taken.verb == ArmoryVerb::kWithdraw);
    CHECK(taken.piece_no == stored.piece_no);
  }
  SECTION("Ctrl + clic change son étoile") {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    const ArmoryWindowAction starred = probe.Click();
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    CHECK(starred.verb == ArmoryVerb::kFavorite);
    CHECK(starred.piece_no == stored.piece_no);
  }
  SECTION("le clic droit ouvre son menu") {
    static_cast<void>(probe.Click(ImGuiMouseButton_Right));
    CHECK(GImGui->OpenPopupStack.Size == 1);
  }
  SECTION("elle se tire") {
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    static_cast<void>(probe.Frame());
    const ImVec2 from = ImGui::GetIO().MousePos;
    static_cast<void>(probe.MoveTo(ImVec2(from.x + ro::test_support::kDragTravelPixels, from.y)));
    const ImGuiPayload* carried = ImGui::GetDragDropPayload();
    REQUIRE(carried != nullptr);
    CHECK(carried->IsDataType(ro::ui::kArmoryPieceDragPayload));
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    static_cast<void>(probe.Frame());
  }
}

TEST_CASE("Armurerie : la grille prend ce que l'Inventory y lâche", "[ui][armory]") {
  ArmoryProbe probe(kSmallSample, ArmoryTab::kPieces);
  probe.state.pieces_grid = true;
  probe.Settle();
  const ImGuiWindow* grid = Grid();
  REQUIRE(grid != nullptr);
  const ImVec2 middle = grid->InnerRect.GetCenter();
  ArmoryBagSource bag{.slot = kBagSlot};
  GrabFromBag(probe, bag);
  static_cast<void>(probe.MoveTo(middle));
  static_cast<void>(probe.MoveTo(middle));
  // C'EST LA GRILLE QUI LE PREND, et non la fenêtre entière derrière elle.
  CHECK(GImGui->DragDropAcceptIdCurr != 0);
  CHECK(GImGui->DragDropAcceptIdCurrRectSurface < ArmoryProbe::Window().Rect().GetArea());
  const ArmoryWindowAction dropped = DropHere(probe);
  CHECK(dropped.verb == ArmoryVerb::kDeposit);
  CHECK(dropped.bag_slot == kBagSlot);
}

TEST_CASE("Armurerie : les cases de la grille sont jointives, à la taille de l'Inventory",
          "[ui][armory]") {
  // UN DEMI-PIXEL DE PART ET D'AUTRE D'UN JOINT.
  constexpr float kHalfPixel = 0.5F;
  constexpr float kLargeInterface = 1.5F;
  // ASSEZ DE PIÈCES POUR DEUX RANGÉES au moins.
  constexpr int kManyPieces = 80;
  ArmoryProbe probe(kManyPieces, ArmoryTab::kPieces);
  SECTION("à l'échelle d'usine") {}
  SECTION("à une grande échelle d'interface") { probe.ui.SetInterfaceScale(kLargeInterface); }
  probe.state.pieces_grid = true;
  probe.Settle();
  const std::vector<std::uint32_t> order = TableOrder(probe);
  const ImGuiWindow* grid = Grid();
  REQUIRE(grid != nullptr);
  const ImVec2 origin = grid->DC.CursorStartPos;
  const float side = ro::ui::kItemCellPixels;
  REQUIRE(static_cast<float>(order.size()) * side > grid->InnerRect.GetWidth());
  const auto at = [&probe, origin](float x, float y) {
    return probe.MoveTo(ImVec2(origin.x + x, origin.y + y)).hovered_piece;
  };
  // LA PREMIÈRE CASE COMMENCE à la première tuile, et pas avant.
  CHECK(at(kHalfPixel, kHalfPixel) == order[0]);
  CHECK_FALSE(at(-kHalfPixel, kHalfPixel).has_value());
  CHECK_FALSE(at(kHalfPixel, -kHalfPixel).has_value());
  // SON BORD DROIT NE VISE PAS LA VOISINE, qui commence pile une case plus
  // loin.
  CHECK(at(side - kHalfPixel, kHalfPixel) == order[0]);
  CHECK(at(side + kHalfPixel, kHalfPixel) == order[1]);
  // LA RANGÉE SUIVANTE commence pile une case plus bas.
  CHECK(at(kHalfPixel, side - kHalfPixel) == order[0]);
  const std::optional<std::uint32_t> below = at(kHalfPixel, side + kHalfPixel);
  REQUIRE(below.has_value());
  CHECK(*below != order[0]);
}

namespace {

// LA TUILE DU FOND, seule à porter cette texture dans l'armurerie d'essai.
constexpr ImTextureID kTileTexture = 77;
// Ce qu'un calcul en flottants laisse d'écart à un pixel près.
constexpr float kPixelSlack = 0.01F;

struct TiledArea {
  // Le rectangle peint, rognage compris, et les coins des tuiles avant lui.
  ImRect painted{FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
  std::vector<ImVec2> corners;
};

// LE FOND PAVÉ DE LA GRILLE, lu dans la liste de dessin de sa fenêtre-enfant.
[[nodiscard]] TiledArea TiledAreaOf(const ImGuiWindow& grid) {
  TiledArea area;
  const ImDrawList& list = *grid.DrawList;
  for (const ImDrawCmd& command : list.CmdBuffer) {
    if (command.ElemCount == 0 || command.TexRef._TexData != nullptr ||
        command.TexRef._TexID != kTileTexture) {
      continue;
    }
    const ImRect clip(command.ClipRect.x, command.ClipRect.y, command.ClipRect.z,
                      command.ClipRect.w);
    for (unsigned int at = 0; at < command.ElemCount; ++at) {
      const ImDrawVert& vertex = list.VtxBuffer[static_cast<int>(
          command.VtxOffset + list.IdxBuffer[static_cast<int>(command.IdxOffset + at)])];
      area.corners.push_back(vertex.pos);
      area.painted.Add(ImClamp(vertex.pos, clip.Min, clip.Max));
    }
  }
  return area;
}

[[nodiscard]] bool OnStep(float from, float at, float step) {
  const float steps = (at - from) / step;
  return std::abs(steps - std::round(steps)) * step < kPixelSlack;
}

}  // namespace

TEST_CASE("Armurerie : le fond de la grille commence et finit sur ses cases", "[ui][armory]") {
  constexpr float kLargeInterface = 1.5F;
  constexpr int kManyPieces = 400;
  // Un défilement qui laisse une rangée coupée en haut de la vue.
  constexpr float kScrolledRows = 2.5F;
  const float side = ro::ui::kItemCellPixels;
  bool scrolled = false;
  int pieces = kSmallSample;
  float scale = 1.0F;
  SECTION("peu de pièces, à l'échelle d'usine") {}
  SECTION("peu de pièces, à une grande échelle") { scale = kLargeInterface; }
  SECTION("une grille qui défile") {
    pieces = kManyPieces;
    scrolled = true;
  }
  ArmoryProbe probe(pieces, ArmoryTab::kPieces);
  probe.art.Set(ro::render::SkinPiece::kItemTile,
                ro::ui::SkinImage{.id = kTileTexture, .width = side, .height = side});
  probe.ui.SetInterfaceScale(scale);
  probe.state.pieces_grid = true;
  probe.Settle();
  if (scrolled) {
    ImGui::SetScrollY(const_cast<ImGuiWindow*>(Grid()), kScrolledRows * side);
    probe.Settle();
  }
  const ImGuiWindow* grid = Grid();
  REQUIRE(grid != nullptr);
  CAPTURE(pieces, scale, scrolled);
  if (scrolled) {
    REQUIRE(grid->Scroll.y > side);
  }
  // LA PREMIÈRE CASE, défilement compris.
  const ImVec2 origin = grid->DC.CursorStartPos;
  const TiledArea area = TiledAreaOf(*grid);
  REQUIRE_FALSE(area.corners.empty());

  // CHAQUE TUILE EST POSÉE SUR UNE CASE : à partir de la première, au pas
  // d'une case, et jamais avant.
  for (const ImVec2 corner : area.corners) {
    CHECK(corner.x >= origin.x - kPixelSlack);
    CHECK(corner.y >= origin.y - kPixelSlack);
    CHECK(OnStep(origin.x, corner.x, side));
    CHECK(OnStep(origin.y, corner.y, side));
  }
  // NI À GAUCHE NI EN HAUT, aucune tranche dans la marge : le fond commence au
  // coin de la première case, ou au bord de la vue qui la coupe.
  CHECK(area.painted.Min.x == Catch::Approx(origin.x));
  CHECK(area.painted.Min.y == Catch::Approx(std::max(origin.y, grid->InnerClipRect.Min.y)));
  // NI À DROITE : il finit au bord d'une case, dans la zone des cases.
  CHECK(OnStep(origin.x, area.painted.Max.x, side));
  CHECK(area.painted.Max.x <= grid->WorkRect.Max.x + kPixelSlack);
  if (!scrolled) {
    // NI EN BAS : des rangées entières, autant que la vue en tient.
    const float view_bottom = grid->InnerRect.Max.y - grid->WindowPadding.y;
    CHECK(OnStep(origin.y, area.painted.Max.y, side));
    CHECK(area.painted.Max.y <= view_bottom + kPixelSlack);
    CHECK(area.painted.Max.y + side > view_bottom);
  }
}
