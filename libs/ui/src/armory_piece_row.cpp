// Une ligne de la table des pièces. Voir `armory_parts.h`.

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/favorite_star.h"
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
constexpr float kSetTagRoundingPixels = 3.0F;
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

// L'ÉTOILE SE CHANGE-T-ELLE D'ICI ? Pas d'une pièce sortie par un autre
// personnage, ni d'une pièce que l'Inventory n'a plus, ni pendant que la
// précédente attend son verdict.
[[nodiscard]] bool StarOpen(const ArmoryPieceView& piece, const ArmoryView& view) noexcept {
  return !ArmoryGesturesShut(view) && !piece.favorite_pending &&
         piece.place != ArmoryPlace::kElsewhere && !piece.lost;
}

// UN OBJET DU SAC change son étoile par le geste de l'Inventory : il n'a pas
// de ligne à l'armurerie.
void ToggleStar(const ArmoryPieceView& piece, ArmoryWindowAction& action) {
  action.verb = piece.bag_item ? ArmoryVerb::kBagFavorite : ArmoryVerb::kFavorite;
  action.piece_no = piece.piece_no;
  action.bag_slot = piece.bag_item ? piece.bag_slot : std::uint16_t{0};
  action.favorite = !piece.favorite;
}

// Joue le geste de la ligne. UN OBJET DU SAC SE RANGE COMME UN DÉPÔT : depuis
// sa place. UNE LIGNE GROUPÉE, le serveur servant l'organisation, demande
// combien de ses pièces.
void Perform(RowGesture gesture, const ArmoryPieceView& piece, std::span<const int> members,
             const ArmoryView& view, ArmoryWindowState& state, ArmoryWindowAction& action) {
  const bool take = gesture == RowGesture::kTake;
  if (members.size() > 1 && view.organize && gesture != RowGesture::kNone &&
      AskArmoryGroup(state, take, ArmoryGroupEntries(view, members, take))) {
    return;
  }
  if (gesture == RowGesture::kTake) {
    action.verb = ArmoryVerb::kWithdraw;
    action.piece_no = piece.piece_no;
  } else if (gesture == RowGesture::kStore && piece.bag_item) {
    action.verb = ArmoryVerb::kDeposit;
    action.bag_slot = piece.bag_slot;
  } else if (gesture == RowGesture::kStore) {
    action.verb = ArmoryVerb::kStore;
    action.piece_no = piece.piece_no;
  }
}

// « RANGER » SE GRISE pour une pièce que l'Inventory n'a plus, et pour un
// objet du sac que le dépôt refuserait.
[[nodiscard]] bool StoreShut(const ArmoryPieceView& piece) noexcept {
  return piece.lost || ArmoryBagItemBar(piece) != ArmoryPlaceBar::kNone;
}

// LA LIGNE SOUS LA SOURIS : la pièce, que la description relie ; un objet du
// sac n'en est pas une.
void NoteHovered(const ArmoryPieceView& piece, ArmoryWindowAction& action) {
  if (!piece.bag_item) {
    action.hovered_piece = piece.piece_no;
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
    if (piece.parked == ArmoryParkedAt::kStorage) {
      return core::Tr("Dans le storage");
    }
    if (piece.parked == ArmoryParkedAt::kCart) {
      return core::Tr("Dans le cart");
    }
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

// LA FICHE D'UNE PIÈCE : tout ce que la ligne abrège.
void DrawPieceCard(const ArmoryPieceView& piece, const ArmoryView& view) {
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
  if (piece.bound) {
    ImGui::TextDisabled("%s", core::Tr("Liée au compte : elle ne s'échange ni ne se vend."));
  }
  ImGui::TextDisabled("%s", ArmoryPiecePlaceText(piece).c_str());
}

// L'INFOBULLE : la fiche de la pièce, à côté de celle des pièces portées au
// même emplacement quand le réglage le veut, puis la note de l'appelant.
// ⚠ DEUX FICHES, SANS CALCUL : la fenêtre ne connaît pas les statistiques.
void DrawPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view,
                      const ArmoryWindowState& state, std::string_view note = {}) {
  if (!BeginSkinTooltip()) {
    return;
  }
  const std::array<const ArmoryPieceView*, 2> worn = state.compare_worn
                                                         ? ArmoryWornAlongside(view, piece)
                                                         : std::array<const ArmoryPieceView*, 2>{};
  if (worn[0] == nullptr) {
    DrawPieceCard(piece, view);
  } else if (ImGui::BeginTable("##comparer", 2,
                               ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV)) {
    ImGui::TableNextColumn();
    DrawPieceCard(piece, view);
    ImGui::TableNextColumn();
    FaintText(core::Tr("Portée en ce moment"));
    for (const ArmoryPieceView* other : worn) {
      if (other != nullptr) {
        DrawPieceCard(*other, view);
      }
    }
    ImGui::EndTable();
  }
  if (!note.empty()) {
    ImGui::Separator();
    Unformatted(note);
  }
  EndSkinTooltip();
}

// LE MENU DE LA LIGNE : son geste, l'étoile, et la description.
void DrawRowMenu(const ArmoryPieceView& piece, std::span<const int> members, bool gestures_open,
                 bool star_open, const ArmoryView& view, ArmoryWindowState& state,
                 ArmoryWindowAction& action) {
  if (!BeginSkinPopupContextItem("menu")) {
    return;
  }
  ImGui::TextDisabled("%s", std::string(piece.name).c_str());
  ImGui::Separator();
  const RowGesture gesture = GestureOf(piece);
  if (gesture == RowGesture::kTake &&
      ImGui::MenuItem(core::Tr("Prendre"), nullptr, false, gestures_open)) {
    Perform(gesture, piece, members, view, state, action);
  }
  if (gesture == RowGesture::kTake &&
      ImGui::MenuItem(core::Tr("Équiper"), nullptr, false, gestures_open && piece.wearable_here)) {
    action.verb = ArmoryVerb::kWithdrawWear;
    action.piece_no = piece.piece_no;
  }
  if (gesture == RowGesture::kStore &&
      ImGui::MenuItem(core::Tr("Ranger"), nullptr, false, gestures_open && !StoreShut(piece))) {
    Perform(gesture, piece, members, view, state, action);
  }
  if (gesture != RowGesture::kNone) {
    ImGui::Separator();
  }
  // ⚠ À LA MÊME PLACE QUE DANS LE SAC ET LE STORAGE : séparée des gestes, ce
  // n'est pas un déplacement.
  if (ImGui::MenuItem(
          piece.favorite ? core::Tr("Retirer des favoris") : core::Tr("Ajouter aux favoris"),
          nullptr, false, star_open)) {
    ToggleStar(piece, action);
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
                        Px(kSetTagRoundingPixels));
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

// LA CASE DE L'ÉTOILE : pleine pour une favorite, creuse sinon, et un clic la
// change. Grisée, elle dit pourquoi.
void DrawStarCell(const ArmoryPieceView& piece, bool star_open, float row_height,
                  ArmoryWindowAction& action) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float side = ImGui::GetContentRegionAvail().x;
  ImGui::BeginDisabled(!star_open);
  if (ImGui::InvisibleButton("##etoile", ImVec2(std::max(side, 1.0F), row_height))) {
    ToggleStar(piece, action);
  }
  ImGui::EndDisabled();
  const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
  const ImU32 hollow =
      ImGui::GetColorU32(hovered && star_open ? ImGuiCol_Text : ImGuiCol_TextDisabled);
  DrawFavoriteStar(ImGui::GetWindowDrawList(),
                   ImVec2(ArmoryStarCenterX(at.x, at.x + side), at.y + row_height * 0.5F),
                   Px(kFavoriteStarRadius), piece.favorite, hollow);
  if (!hovered) {
    return;
  }
  NoteHovered(piece, action);
  if (piece.place == ArmoryPlace::kElsewhere && piece.parked != ArmoryParkedAt::kNowhere) {
    SkinTooltipFormat("%s", piece.parked == ArmoryParkedAt::kStorage
                                ? core::Tr("Dans le storage : reprenez-la dans l'Inventory pour la "
                                           "ranger ou changer son étoile.")
                                : core::Tr("Dans le cart : reprenez-la dans l'Inventory pour la "
                                           "ranger ou changer son étoile."));
  } else if (piece.place == ArmoryPlace::kElsewhere) {
    const std::string holder(piece.holder);
    SkinTooltipFormat(core::Tr("Sortie par %s : son étoile se change depuis ce personnage."),
                      holder.c_str());
  } else if (piece.lost) {
    SkinTooltipFormat("%s", core::Tr("L'Inventory n'a plus cette pièce."));
  } else if (star_open) {
    SkinTooltipFormat(
        "%s", piece.favorite ? core::Tr("Retirer des favoris") : core::Tr("Ajouter aux favoris"));
  }
}

}  // namespace

bool DragArmoryPiece(const ArmoryPieceView& piece, ArmoryPieceDrag carried) {
  if (!ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
    return false;
  }
  carried.piece_no = piece.piece_no;
  carried.item_id = piece.item_id;
  carried.stored = piece.place == ArmoryPlace::kStored;
  carried.wearable_here = piece.wearable_here;
  carried.unworn_bag_slot =
      piece.place == ArmoryPlace::kOnMe && !piece.worn && !piece.lost ? piece.bag_slot : 0;
  carried.wear_places = static_cast<std::uint16_t>(piece.general_places | piece.costume_places);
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
  return true;
}

void DrawArmoryPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view,
                            const ArmoryWindowState& state, std::string_view note) {
  DrawPieceTooltip(piece, view, state, note);
}

void HandleArmoryPieceGestures(const ArmoryPieceView& piece, std::span<const int> members,
                               ArmoryWindowState& state, const ArmoryView& view, bool clicked,
                               ArmoryWindowAction& action) {
  const bool gestures_open = !ArmoryGesturesShut(view) && !piece.pending;
  const bool star_open = StarOpen(piece, view);
  const RowGesture gesture = GestureOf(piece);
  const bool held = ImGui::IsItemActive();
  const ImGuiIO& keys = ImGui::GetIO();
  if (clicked && keys.KeyCtrl) {
    // CTRL + CLIC : l'étoile, comme sur une ligne du storage.
    if (star_open) {
      ToggleStar(piece, action);
    }
  } else if (clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
             gesture == RowGesture::kTake && gestures_open) {
    // Le double-clic reprend une pièce rangée.
    Perform(gesture, piece, members, view, state, action);
  }
  // AVANT L'INFOBULLE ET LE MENU : ImGui rattache la source au dernier objet
  // posé. ⚠ UN OBJET DU SAC NE SE TIRE PAS d'ici : tiré comme de l'Inventory,
  // lâché sur le monde, il tomberait au sol.
  // UNE LIGNE GROUPÉE DE PIÈCES RANGÉES se tire entière : l'Inventory qui la
  // reçoit demande combien.
  if (gestures_open && !piece.bag_item && DragArmoryPiece(piece) && members.size() > 1 &&
      view.organize && gesture == RowGesture::kTake) {
    state.group_drag = ArmoryGroupEntries(view, members, true);
  }
  if (ImGui::IsItemHovered()) {
    NoteHovered(piece, action);
    action.hovered_id = piece.item_id;
    DrawPieceTooltip(piece, view, state);
  }
  // MAJ + CLIC DROIT : l'étoile, comme dans le sac, à la place du menu ; ALT +
  // CLIC DROIT reprend une pièce rangée, comme le double-clic. Au relâchement,
  // comme le menu qui s'ouvre sur le même bouton.
  const bool right_released =
      ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
  if (keys.KeyShift && right_released) {
    if (star_open) {
      ToggleStar(piece, action);
    }
  } else if (keys.KeyAlt && right_released) {
    if (gesture == RowGesture::kTake && gestures_open) {
      Perform(gesture, piece, members, view, state, action);
    }
  } else {
    DrawRowMenu(piece, members, gestures_open, star_open, view, state, action);
  }
  if (held || ImGui::IsPopupOpen("menu")) {
    state.held_piece = ArmoryRowKey(piece);
  }
}

void DrawArmoryPieceRow(const ArmoryPieceView& piece, ArmoryWindowState& state,
                        const ArmoryView& view, const SkinArt& art, float row_height,
                        std::span<const int> members, ArmoryWindowAction& action) {
  const auto count = static_cast<int>(members.size());
  ImGui::TableNextRow(ImGuiTableRowFlags_None, row_height);
  ImGui::PushID(static_cast<int>(ArmoryRowKey(piece)));
  const bool gestures_open = !ArmoryGesturesShut(view) && !piece.pending;
  const bool star_open = StarOpen(piece, view);
  const RowGesture gesture = GestureOf(piece);

  // ── Son étoile ────────────────────────────────────────────────────────────
  if (ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kFavorite))) {
    DrawStarCell(piece, star_open, row_height, action);
  }

  // ── La pièce : l'icône, le nom, et dessous ses cards ───────────────────────
  ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kPiece));
  const ImVec2 cell_at = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::Selectable(
      "##piece", false, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap,
      ImVec2(0.0F, row_height));
  HandleArmoryPieceGestures(piece, members, state, view, clicked, action);

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const float icon_side = Px(kArmoryRowIconPixels);
  InventoryCellView cell;
  cell.icon = piece.icon;
  DrawIcon(into, cell, ImVec2(cell_at.x, cell_at.y + (row_height - icon_side) * 0.5F), icon_side);
  // L'objet du sac a déjà son icône.
  if (!piece.bag_item) {
    state.pieces_drawn.push_back(piece.piece_no);
  }
  const float line = ImGui::GetTextLineHeight();
  const float text_x = cell_at.x + icon_side + ImGui::GetStyle().ItemSpacing.x;
  const float name_top = cell_at.y + (row_height - 2.0F * line) * 0.5F;
  // UNE LIGNE GROUPÉE DIT SON NOMBRE, comme au Storage : « Knife x4 ».
  std::string name(piece.name);
  if (count > 1) {
    name += " x" + std::to_string(count);
  }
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
    const bool store_shut = gesture == RowGesture::kStore && StoreShut(piece);
    ImGui::BeginDisabled(!gestures_open || store_shut);
    if (SkinSmallButton(label.data(), art)) {
      Perform(gesture, piece, members, view, state, action);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      NoteHovered(piece, action);
      if (const ArmoryPlaceBar refused = ArmoryBagItemBar(piece);
          refused != ArmoryPlaceBar::kNone) {
        SkinTooltipFormat("%s", ArmoryPlaceBarReason(refused));
      }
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
        NoteHovered(piece, action);
        if (!piece.wearable_here) {
          SkinTooltipFormat("%s", core::Tr("Ce personnage ne peut pas porter cette pièce."));
        }
      }
    }
  }
  ImGui::PopID();
}

}  // namespace ro::ui
