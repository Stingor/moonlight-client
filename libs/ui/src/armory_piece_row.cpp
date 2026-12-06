// Une ligne de la table des pièces. Voir `armory_parts.h`.

#include <array>
#include <cstdio>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "item_grid.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// L'étiquette d'un set : un fond discret sous son nom.
constexpr ImU32 kSetTagFill = IM_COL32(110, 96, 70, 70);
constexpr float kSetTagRounding = 3.0F;
constexpr float kSetTagPaddingPixels = 4.0F;
constexpr float kSetTagGapPixels = 3.0F;

// Le geste qu'une ligne propose, selon l'endroit de la pièce : prendre une
// pièce rangée, ranger une pièce sur moi. Une pièce ailleurs n'en a aucun.
enum class RowGesture : std::uint8_t { kNone, kTake, kStore };

[[nodiscard]] RowGesture GestureOf(const ArmoryPieceView& piece) noexcept {
  switch (piece.place) {
    case ArmoryPlace::kStored:
      return RowGesture::kTake;
    case ArmoryPlace::kOnMe:
      return RowGesture::kStore;
    case ArmoryPlace::kElsewhere:
      return RowGesture::kNone;
  }
  return RowGesture::kNone;
}

// Joue le geste de la ligne.
void Perform(RowGesture gesture, const ArmoryPieceView& piece, ArmoryWindowAction& action) {
  if (gesture == RowGesture::kTake) {
    action.verb = ArmoryVerb::kWithdraw;
    action.piece_no = piece.piece_no;
  } else if (gesture == RowGesture::kStore) {
    action.verb = ArmoryVerb::kStore;
    action.piece_no = piece.piece_no;
  }
}

}  // namespace

std::string ArmoryPieceCardsLine(const ArmoryPieceView& piece) {
  std::string line;
  for (const std::string_view card : piece.cards) {
    if (!line.empty()) {
      line += kArmoryListSeparator;
    }
    line += card;
  }
  if (piece.free_card_slots > 0) {
    if (!line.empty()) {
      line += kArmoryListSeparator;
    }
    std::array<char, 64> free = {};
    if (piece.free_card_slots == 1) {
      std::snprintf(free.data(), free.size(), "%s", core::Tr("1 emplacement libre"));
    } else {
      std::snprintf(free.data(), free.size(), core::Tr("%d emplacements libres"),
                    piece.free_card_slots);
    }
    line += free.data();
  }
  return line;
}

std::string ArmoryPiecePlaceText(const ArmoryPieceView& piece) {
  if (piece.place == ArmoryPlace::kElsewhere) {
    const std::string holder(piece.holder);
    std::array<char, 96> text = {};
    std::snprintf(text.data(), text.size(), core::Tr("Sur %s"), holder.c_str());
    return text.data();
  }
  if (piece.place == ArmoryPlace::kOnMe) {
    if (piece.lost) {
      return core::Tr("Plus dans l'Inventory");
    }
    return piece.worn ? core::Tr("Équipée") : core::Tr("Dans l'Inventory");
  }
  return ArmoryMarkLabel(ArmoryMarkOf(piece.place));
}

namespace {

// L'INFOBULLE : tout ce que la ligne abrège, puis la note de l'appelant.
void DrawPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view,
                      std::string_view note = {}) {
  if (!BeginSkinTooltip()) {
    return;
  }
  Unformatted(piece.name);
  for (const std::string_view card : piece.cards) {
    ImGui::BulletText("%s", std::string(card).c_str());
  }
  if (piece.free_card_slots > 0) {
    ImGui::TextDisabled(core::Tr("%d emplacements libres"), piece.free_card_slots);
  }
  for (const std::string_view option : piece.options) {
    ImGui::TextUnformatted(std::string(option).c_str());
  }
  for (const std::uint16_t set_no : piece.set_nos) {
    if (const ArmorySetView* set = FindArmorySet(view.sets, set_no); set != nullptr) {
      ImGui::TextDisabled(core::Tr("Set : %s"), std::string(set->name).c_str());
    }
  }
  ImGui::TextDisabled("%s", ArmoryPiecePlaceText(piece).c_str());
  if (!note.empty()) {
    ImGui::Separator();
    Unformatted(note);
  }
  EndSkinTooltip();
}

// LE MENU DE LA LIGNE : son geste, et la description.
void DrawRowMenu(const ArmoryPieceView& piece, bool gestures_open, ArmoryWindowAction& action) {
  if (!BeginSkinPopupContextItem("menu")) {
    return;
  }
  ImGui::TextDisabled("%s", std::string(piece.name).c_str());
  ImGui::Separator();
  const RowGesture gesture = GestureOf(piece);
  if (gesture == RowGesture::kTake &&
      ImGui::MenuItem(core::Tr("Prendre"), nullptr, false, gestures_open)) {
    Perform(gesture, piece, action);
  }
  if (gesture == RowGesture::kTake &&
      ImGui::MenuItem(core::Tr("Équiper"), nullptr, false, gestures_open && piece.wearable_here)) {
    action.verb = ArmoryVerb::kWithdrawWear;
    action.piece_no = piece.piece_no;
  }
  if (gesture == RowGesture::kStore &&
      ImGui::MenuItem(core::Tr("Ranger"), nullptr, false, gestures_open && !piece.lost)) {
    Perform(gesture, piece, action);
  }
  if (gesture != RowGesture::kNone) {
    ImGui::Separator();
  }
  if (ImGui::MenuItem(core::Tr("Décrire"))) {
    action.describe_id = piece.item_id;
  }
  EndSkinPopup();
}

// LES ÉTIQUETTES DES SETS, tant qu'elles tiennent ; le reste se compte.
void DrawSetTags(const ArmoryPieceView& piece, const ArmoryView& view, const SkinArt& art,
                 float row_top, float row_height) {
  if (piece.set_nos.empty()) {
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x,
                                     RowTextTop(row_top, row_height, ImGui::GetTextLineHeight())));
    ImGui::TextDisabled("%s", core::Tr("Hors set"));
    return;
  }
  ImDrawList* const into = ImGui::GetWindowDrawList();
  const float padding = Px(kSetTagPaddingPixels);
  const float gap = Px(kSetTagGapPixels);
  const float line = ImGui::GetTextLineHeight();
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  const float top = RowTextTop(row_top, row_height, line);
  float x = ImGui::GetCursorScreenPos().x;
  std::size_t drawn = 0;
  for (const std::uint16_t set_no : piece.set_nos) {
    const ArmorySetView* set = FindArmorySet(view.sets, set_no);
    if (set == nullptr) {
      continue;
    }
    const std::string name(set->name);
    const float width = ImGui::CalcTextSize(name.c_str()).x + 2.0F * padding;
    // La première étiquette se pose toujours, quitte à être coupée.
    if (drawn > 0 && x + width > right) {
      break;
    }
    into->AddRectFilled(ImVec2(x, top), ImVec2(x + width, top + line), kSetTagFill,
                        kSetTagRounding);
    into->AddText(ImVec2(x + padding, top), art.look().text, name.c_str());
    x += width + gap;
    ++drawn;
  }
  if (drawn < piece.set_nos.size()) {
    std::array<char, 16> more = {};
    std::snprintf(more.data(), more.size(), "+%zu", piece.set_nos.size() - drawn);
    into->AddText(ImVec2(x, top), ImGui::GetColorU32(ImGuiCol_TextDisabled), more.data());
  }
}

}  // namespace

void DragArmoryPiece(const ArmoryPieceView& piece, ArmoryPieceDrag carried) {
  if (!ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
    return;
  }
  carried.piece_no = piece.piece_no;
  carried.item_id = piece.item_id;
  carried.stored = piece.place == ArmoryPlace::kStored;
  carried.wearable_here = piece.wearable_here;
  ImGui::SetDragDropPayload(kArmoryPieceDragPayload, &carried, sizeof(carried));
  InventoryCellView cell;
  cell.icon = piece.icon;
  const ImVec2 icon_at = ImGui::GetCursorScreenPos();
  const float side = Px(kArmoryRowIconPixels);
  ImGui::Dummy(ImVec2(side, side));
  DrawIcon(ImGui::GetWindowDrawList(), cell, icon_at, side);
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  Unformatted(piece.name);
  ImGui::EndDragDropSource();
}

void DrawArmoryPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view,
                            std::string_view note) {
  DrawPieceTooltip(piece, view, note);
}

void DrawArmoryPieceRow(const ArmoryPieceView& piece, ArmoryWindowState& state,
                        const ArmoryView& view, const SkinArt& art, float row_height,
                        ArmoryWindowAction& action) {
  ImGui::TableNextRow(ImGuiTableRowFlags_None, row_height);
  ImGui::PushID(static_cast<int>(piece.piece_no));
  const bool gestures_open = !ArmoryGesturesShut(view) && !piece.pending;
  const RowGesture gesture = GestureOf(piece);

  // ── La pièce : l'icône, le nom, et dessous ses cards ───────────────────────
  ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kPiece));
  const ImVec2 cell_at = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::Selectable(
      "##piece", false, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap,
      ImVec2(0.0F, row_height));
  const bool held = ImGui::IsItemActive();
  // Le double-clic reprend une pièce rangée.
  if (clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
      gesture == RowGesture::kTake && gestures_open) {
    Perform(gesture, piece, action);
  }
  // AVANT L'INFOBULLE ET LE MENU : ImGui rattache la source au dernier objet
  // posé.
  if (gestures_open) {
    DragArmoryPiece(piece);
  }
  if (ImGui::IsItemHovered()) {
    action.hovered_piece = piece.piece_no;
    action.hovered_id = piece.item_id;
    DrawPieceTooltip(piece, view);
  }
  DrawRowMenu(piece, gestures_open, action);
  if (held || ImGui::IsPopupOpen("menu")) {
    state.held_piece = piece.piece_no;
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const float icon_side = Px(kArmoryRowIconPixels);
  InventoryCellView cell;
  cell.icon = piece.icon;
  DrawIcon(into, cell, ImVec2(cell_at.x, cell_at.y + (row_height - icon_side) * 0.5F), icon_side);
  state.pieces_drawn.push_back(piece.piece_no);
  const float line = ImGui::GetTextLineHeight();
  const float text_x = cell_at.x + icon_side + ImGui::GetStyle().ItemSpacing.x;
  const float name_top = cell_at.y + (row_height - 2.0F * line) * 0.5F;
  const std::string name(piece.name);
  into->AddText(ImVec2(text_x, name_top), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
  if (const std::string cards = ArmoryPieceCardsLine(piece); !cards.empty()) {
    into->AddText(ImVec2(text_x, name_top + line), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                  cards.c_str());
  }

  // ── Ses sets ──────────────────────────────────────────────────────────────
  if (ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kSets))) {
    DrawSetTags(piece, view, art, cell_at.y, row_height);
  }

  // ── Où elle se trouve ─────────────────────────────────────────────────────
  if (ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kPlace))) {
    const float radius = Px(kArmoryMarkRadiusPixels);
    const ImVec2 place_at = ImGui::GetCursorScreenPos();
    DrawArmoryMark(into, ImVec2(place_at.x + radius, cell_at.y + row_height * 0.5F), radius,
                   ArmoryMarkOf(piece.place));
    const std::string place = ArmoryPiecePlaceText(piece);
    into->AddText(ImVec2(place_at.x + 3.0F * radius, RowTextTop(cell_at.y, row_height, line)),
                  ImGui::GetColorU32(ImGuiCol_Text), place.c_str());
  }

  // ── Son geste ─────────────────────────────────────────────────────────────
  if (ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kGesture)) &&
      gesture != RowGesture::kNone) {
    const float button_height = SkinSmallButtonHeight(art);
    ImGui::SetCursorScreenPos(
        ImVec2(ImGui::GetCursorScreenPos().x, cell_at.y + (row_height - button_height) * 0.5F));
    std::array<char, 64> label = {};
    std::snprintf(label.data(), label.size(), "%s###geste",
                  gesture == RowGesture::kTake ? core::Tr("Prendre") : core::Tr("Ranger"));
    ImGui::BeginDisabled(!gestures_open || piece.lost);
    if (SkinSmallButton(label.data(), art)) {
      Perform(gesture, piece, action);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      action.hovered_piece = piece.piece_no;
    }
    // « ÉQUIPER », À CÔTÉ DE « PRENDRE » : la pièce sort, puis se porte. À
    // côté et non dessous : deux boutons empilés ne tiennent pas dans la
    // hauteur d'une ligne, commune à toute la table.
    if (gesture == RowGesture::kTake) {
      ImGui::SameLine();
      std::snprintf(label.data(), label.size(), "%s###equiper", core::Tr("Équiper"));
      ImGui::BeginDisabled(!gestures_open || !piece.wearable_here);
      if (SkinSmallButton(label.data(), art)) {
        action.verb = ArmoryVerb::kWithdrawWear;
        action.piece_no = piece.piece_no;
      }
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        action.hovered_piece = piece.piece_no;
        if (!piece.wearable_here) {
          SkinTooltipFormat("%s", core::Tr("Ce personnage ne peut pas porter cette pièce."));
        }
      }
    }
  }
  ImGui::PopID();
}

}  // namespace ro::ui
