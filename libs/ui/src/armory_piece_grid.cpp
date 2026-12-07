// LA GRILLE DE L'ONGLET PIÈCES : les lignes de la table, en cases d'icônes.
// Voir `DrawArmoryPieceGrid`.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/ui/armory_window.h"
#include "ro/ui/favorite_star.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "item_grid.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// L'ÉTOILE D'UNE FAVORITE EN HAUT À GAUCHE, LA PASTILLE D'ÉTAT EN HAUT À
// DROITE : le badge du raffinement ou du nombre tient le bas, comme dans
// l'Inventory.
constexpr float kCornerMarkRadiusPixels = 4.0F;
constexpr float kCornerInsetPixels = 2.0F;

// UNE CASE : l'icône, son badge, l'étoile et la pastille, et les gestes de la
// ligne. `count` : les pièces que la case groupe.
void DrawCell(const ArmoryPieceView& piece, std::span<const int> members, ArmoryWindowState& state,
              const ArmoryView& view, float side, ArmoryWindowAction& action) {
  ImGui::PushID(static_cast<int>(ArmoryRowKey(piece)));
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  // ⚠ SANS LE DEMI-ESPACEMENT qu'un `Selectable` prend autour de lui : il
  // déborderait sur la case voisine, qui le recouvre, et son bord viserait
  // l'autre pièce.
  const bool clicked =
      ImGui::Selectable("##case", false,
                        ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap |
                            ImGuiSelectableFlags_NoPadWithHalfSpacing,
                        ImVec2(side, side));
  HandleArmoryPieceGestures(piece, members, state, view, clicked, action);

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const ImVec2 bottom_right(top_left.x + side, top_left.y + side);
  InventoryCellView cell;
  cell.icon = piece.icon;
  cell.refine_level = piece.refine_level;
  cell.amount = members.empty() ? 1 : static_cast<int>(members.size());
  DrawIcon(into, cell, top_left, side);
  DrawBadge(into, cell, top_left, bottom_right);
  // L'objet du sac a déjà son icône.
  if (!piece.bag_item) {
    state.pieces_drawn.push_back(piece.piece_no);
  }
  const float inset = Px(kCornerInsetPixels);
  if (piece.favorite) {
    const float star = Px(kFavoriteStarRadius);
    DrawFavoriteStar(into, ImVec2(top_left.x + inset + star, top_left.y + inset + star), star);
  }
  const float mark = Px(kCornerMarkRadiusPixels);
  DrawArmoryMark(into, ImVec2(bottom_right.x - inset - mark, top_left.y + inset + mark), mark,
                 ArmoryMarkOf(piece.place));
  ImGui::PopID();
}

}  // namespace

void DrawArmoryPieceGrid(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         const ArmoryPieceTable& table, ArmoryWindowAction& action) {
  // ⚠ SA PROPRE IDENTITÉ, et non celle de la table : la table défile dans une
  // fenêtre-enfant du même nom.
  ImGui::PushID(table.id);
  ImGui::BeginChild("##grille", ImVec2(0.0F, table.height), ImGuiChildFlags_Borders);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  // LES CASES SONT JOINTIVES ET À LA TAILLE DE CELLES DE L'INVENTORY, à toute
  // échelle de l'interface : le fond pavé avance d'une tuile de l'art, sans
  // échelle, et chaque case tient sur la sienne. Chacune se pose à sa place,
  // rangée comprise : le curseur qu'une case laisse porte l'espacement du
  // style. ⚠ CET ESPACEMENT RESTE : l'infobulle et le menu d'une case
  // l'héritent.
  const float side = kItemCellPixels;
  const float row_step = side + kCellGapPixels;
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const int columns = std::max(1, static_cast<int>(room.x / side));
  const auto cells = static_cast<int>(table.order.size());
  const int rows = (cells + columns - 1) / columns;
  // LE FOND COUVRE LES CASES ET RIEN D'AUTRE : les rangées des pièces, puis
  // les rangées vides qui tiennent ENTIÈRES dans la vue. Posé sur toute la
  // fenêtre-enfant, il montrerait une tranche de tuile dans ses marges, avant
  // la première case et après la dernière.
  const int rows_shown = std::max(rows, static_cast<int>(room.y / row_step));
  DrawTiledBackground(
      ImGui::GetWindowDrawList(), art.Get(render::SkinPiece::kItemTile), origin, origin,
      ImVec2(origin.x + static_cast<float>(columns) * (side + kCellGapPixels) - kCellGapPixels,
             origin.y + static_cast<float>(rows_shown) * row_step - kCellGapPixels),
      art.look());
  if (const char* empty = ArmoryEmptyPiecesText(view, table); empty != nullptr) {
    ImGui::TextDisabled("%s", empty);
  }

  // LA CASE TENUE — un glisser, un menu ouvert — reste dessinée hors de vue :
  // ImGui perdrait sinon sa source ou son menu.
  const std::optional<std::uint32_t> held = state.held_piece;
  state.held_piece.reset();
  const float rows_top = ImGui::GetCursorScreenPos().y;
  ImGuiListClipper clipper;
  clipper.Begin(rows, row_step);
  if (held.has_value()) {
    for (int at = 0; at < cells; ++at) {
      if (ArmoryRowKey(ArmoryRowPiece(view, table.order[static_cast<std::size_t>(at)])) == *held) {
        clipper.IncludeItemByIndex(at / columns);
        break;
      }
    }
  }
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      const float row_top = rows_top + static_cast<float>(row) * row_step;
      for (int column = 0; column < columns; ++column) {
        const int at = row * columns + column;
        if (at >= cells) {
          break;
        }
        ImGui::SetCursorScreenPos(
            ImVec2(origin.x + static_cast<float>(column) * (side + kCellGapPixels), row_top));
        const auto rank = static_cast<std::size_t>(at);
        DrawCell(ArmoryRowPiece(view, table.order[rank]),
                 table.members.empty() ? std::span<const int>() : table.members[rank], state, view,
                 side, action);
      }
    }
  }
  PaintWindowScrollbar(art);
  ImGui::EndChild();
  AcceptArmoryDepositOver(view, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                          ImGui::GetWindowDrawList(), "depot", action);
  ImGui::PopID();
}

}  // namespace ro::ui
