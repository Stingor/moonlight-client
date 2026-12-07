// La fiche d'un set : son nom, son job, ses deux étages de dix places autour
// du mannequin, ses gestes. Voir `armory_parts.h`.

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/shortcut_bar.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "item_grid.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// LES PLACES DE CHAQUE COLONNE, de haut en bas, comme la fenêtre
// d'équipement les dessine.
constexpr std::array<std::uint8_t, 5> kLeftPlaces = {8, 0, 1, 2, 3};
constexpr std::array<std::uint8_t, 5> kRightPlaces = {9, 4, 5, 6, 7};

// L'écart entre une colonne et le mannequin, et entre deux places, en pixels
// d'art ; la largeur sous laquelle une colonne ne descend pas.
constexpr float kColumnGapPixels = 8.0F;
constexpr float kPlaceGapPixels = 4.0F;
constexpr float kLeastColumnPixels = 90.0F;
// La marge autour de l'icône d'une place.
constexpr float kCellPaddingPixels = 2.0F;
constexpr float kCellRounding = 4.0F;
constexpr ImU32 kCellFill = IM_COL32(0, 0, 0, 22);
constexpr ImU32 kCellEdge = IM_COL32(0, 0, 0, 60);
// La saisie du nom, en pixels d'art.
constexpr float kRenameFieldPixels = 170.0F;
// L'étiquette du job.
constexpr ImU32 kChipFill = IM_COL32(110, 96, 70, 60);
constexpr float kChipPaddingPixels = 5.0F;
constexpr float kChipRounding = 4.0F;
// L'avertissement d'une pièce absente.
constexpr ImU32 kWarningColor = IM_COL32(170, 110, 20, 255);
// Au-delà, les pièces absentes se comptent au lieu de se nommer.
constexpr std::size_t kWarningLinesMost = 3;
// Le sélecteur d'une place : sa largeur, la hauteur que sa liste ne dépasse
// pas, et l'air entre deux de ses lignes, en pixels d'art.
constexpr const char* kPickerId = "##choix_place";
constexpr float kPickerWidthPixels = 400.0F;
constexpr float kPickerListPixels = 300.0F;
constexpr float kPickerRowAirPixels = 4.0F;

// Où se trouve la pièce d'une place, en mots qui suivent le nom de la place.
[[nodiscard]] std::string PlaceStateWords(const ArmoryPieceView& piece) {
  switch (piece.place) {
    case ArmoryPlace::kStored:
      return core::Tr("rangée");
    case ArmoryPlace::kOnMe:
      return piece.lost ? core::Tr("plus dans l'Inventory") : core::Tr("sur moi");
    case ArmoryPlace::kElsewhere: {
      const std::string holder(piece.holder);
      std::array<char, 96> text = {};
      std::snprintf(text.data(), text.size(), core::Tr("sur %s"), holder.c_str());
      return text.data();
    }
  }
  return {};
}

// LA LIGNE DU HAUT : le retour, le nom et son renommage, le job, les comptes.
void DrawHeader(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                const ArmorySetTally& tally, const SkinArt& art, ArmoryWindowAction& action) {
  std::array<char, 64> back = {};
  std::snprintf(back.data(), back.size(), "< %s###retour", core::Tr("Sets"));
  if (SkinSmallButton(back.data(), art)) {
    state.open_set.reset();
    state.renaming = false;
    state.copying = false;
    state.picker.place.reset();
    return;
  }
  ImGui::SameLine();
  const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
  // AU PLAFOND DES SETS, une copie n'a plus de place.
  const bool sets_full =
      view.set_capacity > 0 && static_cast<int>(view.sets.size()) >= view.set_capacity;
  // LA SAISIE DU NOM sert au renommage comme à la copie.
  if (state.renaming || state.copying) {
    const bool may_send = gestures_open && !(state.copying && sets_full);
    ImGui::SetNextItemWidth(Px(kRenameFieldPixels));
    const bool entered = ImGui::InputText("##nom", state.rename, sizeof(state.rename),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const std::string clamped = ClampArmorySetName(state.rename);
    ImGui::BeginDisabled(clamped.empty() || !may_send);
    const bool confirmed = SkinSmallButton(core::Tr("Valider"), art);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (SkinSmallButton(core::Tr("Annuler"), art)) {
      state.renaming = false;
      state.copying = false;
    } else if ((entered || confirmed) && !clamped.empty() && may_send) {
      action.verb = state.copying ? ArmoryVerb::kCopySet : ArmoryVerb::kRenameSet;
      action.set_no = set.set_no;
      action.set_name = clamped;
      state.renaming = false;
      state.copying = false;
    }
  } else {
    ImGui::AlignTextToFramePadding();
    Unformatted(set.name);
    ImGui::SameLine();
    ImGui::BeginDisabled(!gestures_open);
    if (SkinSmallButton(core::Tr("Renommer"), art)) {
      state.renaming = true;
      const std::string clamped = ClampArmorySetName(set.name);
      std::snprintf(state.rename, sizeof(state.rename), "%s", clamped.c_str());
    }
    ImGui::EndDisabled();
    // « DUPLIQUER » propose « <nom> (copie) », que le joueur change avant
    // d'envoyer.
    ImGui::SameLine();
    ImGui::BeginDisabled(!gestures_open || sets_full);
    if (SkinSmallButton(core::Tr("Dupliquer"), art)) {
      state.copying = true;
      const std::string proposed = ArmorySetCopyName(set.name);
      std::snprintf(state.rename, sizeof(state.rename), "%s", proposed.c_str());
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SkinTooltipFormat(
          "%s", sets_full
                    ? core::Tr("Le nombre maximal de sets est atteint : supprimez-en un d'abord.")
                    : core::Tr("Crée un set aux mêmes places, à la fin de la grille."));
    }
  }
  if (!set.job.empty()) {
    ImGui::SameLine();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float padding = Px(kChipPaddingPixels);
    const float width = TextWidth(set.job) + 2.0F * padding;
    const float height = ImGui::GetFrameHeight();
    ImGui::Dummy(ImVec2(width, height));
    ImDrawList* const into = ImGui::GetWindowDrawList();
    into->AddRectFilled(at, ImVec2(at.x + width, at.y + height), kChipFill, kChipRounding);
    DrawArmoryClippedText(
        into, ImVec2(at.x + padding, at.y + (height - ImGui::GetTextLineHeight()) * 0.5F), width,
        ImGui::GetColorU32(ImGuiCol_Text), set.job);
  }
  // Les comptes se calent à droite s'ils tiennent, sinon à la ligne.
  const std::string counts = ArmorySetCounts(tally);
  const float width = TextWidth(counts);
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x >= width) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
  } else {
    ImGui::NewLine();
  }
  ImGui::AlignTextToFramePadding();
  FaintText(counts);
}

// UN AVERTISSEMENT PAR PIÈCE ABSENTE : le set se portera sans elle.
void DrawWarnings(const ArmoryWindowState& state, const ArmoryView& view,
                  const ArmorySetView& set) {
  std::size_t absent = 0;
  std::array<char, 192> line = {};
  for (const ArmorySetPlaceView& place : set.places) {
    const ArmoryPieceView* piece = ArmoryPlacePiece(state, view, place);
    if (piece == nullptr || piece->place != ArmoryPlace::kElsewhere) {
      continue;
    }
    ++absent;
    if (absent > kWarningLinesMost) {
      continue;
    }
    const std::string name(piece->name);
    const std::string holder(piece->holder);
    std::snprintf(line.data(), line.size(),
                  core::Tr("%s est sur %s : le set se portera sans elle."), name.c_str(),
                  holder.c_str());
    ColoredWrapped(kWarningColor, line.data());
  }
  if (absent > kWarningLinesMost) {
    std::snprintf(line.data(), line.size(), core::Tr("Et %d autres pièces absentes."),
                  static_cast<int>(absent - kWarningLinesMost));
    ColoredWrapped(kWarningColor, line.data());
  }
}

// LES ÉTAGES DU SET, chacun avec le compte de ses pièces. Un set Costume n'a
// que le sien.
void DrawLayerSwitch(ArmoryWindowState& state, const ArmorySetView& set,
                     const ArmorySetTally& tally, const SkinArt& art) {
  if (!ArmorySetOffersLayer(set.kind, state.sheet_layer)) {
    state.sheet_layer = set.kind;
  }
  std::array<char, 64> label = {};
  bool first = true;
  for (std::size_t rank = 0; rank < kArmoryLayerCount; ++rank) {
    const auto layer = static_cast<ArmoryLayer>(rank);
    if (!ArmorySetOffersLayer(set.kind, layer)) {
      continue;
    }
    // UN GABARIT PAR ÉTAGE, et non le mot « Costume » que d'autres fenêtres
    // traduisent à leur façon : l'étage se dit comme le filtre des pièces.
    const int written = layer == ArmoryLayer::kCostume
                            ? std::snprintf(label.data(), label.size(), core::Tr("Costume · %d"),
                                            tally.layer_pieces[rank])
                            : std::snprintf(label.data(), label.size(), core::Tr("Général · %d"),
                                            tally.layer_pieces[rank]);
    const std::size_t used =
        std::min(static_cast<std::size_t>(std::max(written, 0)), label.size() - 1);
    std::snprintf(label.data() + used, label.size() - used, "###etage%zu", rank);
    if (!first) {
      ImGui::SameLine();
    }
    first = false;
    if (SkinSmallToggleButton(label.data(), state.sheet_layer == layer, art)) {
      state.sheet_layer = layer;
    }
  }
}

// CE QUE DÉSIGNE LE GLISSER EN COURS : une pièce tirée de l'onglet Pièces, ou
// un objet tiré de l'Inventory ou de l'équipement porté — la pièce sur moi
// qu'il est, sinon l'objet du sac, qui se range puis se pose. Nul pour tout
// autre glisser.
struct CarriedPiece {
  const ArmoryPieceView* piece = nullptr;
  // La charge que la cible accepte.
  const char* payload = nullptr;
};

[[nodiscard]] CarriedPiece Carried(const ArmoryWindowState& state, const ArmoryView& view) {
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  if (carried == nullptr) {
    return {};
  }
  if (carried->IsDataType(kArmoryPieceDragPayload) &&
      carried->DataSize == static_cast<int>(sizeof(ArmoryPieceDrag))) {
    const auto& dragged = *static_cast<const ArmoryPieceDrag*>(carried->Data);
    // TIRÉE D'UNE PLACE, elle ne va qu'à « Ôter du set » : rien ne s'échange.
    if (dragged.from_place) {
      return {};
    }
    return CarriedPiece{.piece = FindArmoryPiece(state, view, dragged.piece_no),
                        .payload = kArmoryPieceDragPayload};
  }
  if (carried->IsDataType(kItemDragPayload) &&
      carried->DataSize == static_cast<int>(sizeof(ItemDrag))) {
    const auto& dragged = *static_cast<const ItemDrag*>(carried->Data);
    if ((dragged.from != ItemHolder::kInventory && dragged.from != ItemHolder::kEquipment) ||
        dragged.card) {
      return {};
    }
    return CarriedPiece{.piece = ArmoryPieceAtBagSlot(view, dragged.client_slot),
                        .payload = kItemDragPayload};
  }
  return {};
}

// LE GLISSER, s'il peut tenir cette place et que rien ne l'en empêche : la
// règle du sélecteur.
[[nodiscard]] CarriedPiece FittingDrag(const ArmoryWindowState& state, const ArmoryView& view,
                                       const ArmorySetView& set, ArmoryLayer layer,
                                       std::uint8_t place) {
  const CarriedPiece carried = Carried(state, view);
  return carried.piece != nullptr && ArmoryPieceFits(*carried.piece, layer, place) &&
                 ArmoryPlaceBarOf(state, view, set, *carried.piece, layer, place) ==
                     ArmoryPlaceBar::kNone
             ? carried
             : CarriedPiece{};
}

// POURQUOI CETTE PLACE NE PREND PAS L'OBJET DE L'INVENTORY LÂCHÉ SUR ELLE, à
// l'image où il s'y lâche ; vide pour tout autre glisser, ou si elle le prend.
// La fenêtre entière range l'objet quand même : l'avis dira qu'il n'est pas
// posé.
[[nodiscard]] const char* UnplacedReason(const ArmoryWindowState& state, const ArmoryView& view,
                                         const ArmorySetView& set, ArmoryLayer layer,
                                         std::uint8_t place, ImVec2 at, ImVec2 size) {
  if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left) ||
      !ImGui::IsMouseHoveringRect(at, ImVec2(at.x + size.x, at.y + size.y)) ||
      !ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
    return "";
  }
  const CarriedPiece carried = Carried(state, view);
  if (carried.piece == nullptr || carried.payload != std::string_view(kItemDragPayload)) {
    return "";
  }
  if (!ArmoryPieceFits(*carried.piece, layer, place)) {
    return core::Tr("Elle ne va pas à cette place.");
  }
  return ArmoryPlaceBarReason(ArmoryPlaceBarOf(state, view, set, *carried.piece, layer, place));
}

// LE MENU D'UNE PLACE TENUE : l'ôter du set, décrire sa pièce.
void DrawPlaceMenu(const ArmorySetView& set, const ArmorySetPlaceView& declared,
                   const ArmoryPieceView* piece, bool gestures_open, ArmoryWindowAction& action) {
  if (!BeginSkinPopupContextItem("menu")) {
    return;
  }
  if (piece != nullptr) {
    FaintText(piece->name);
    ImGui::Separator();
  }
  if (ImGui::MenuItem(core::Tr("Ôter du set"), nullptr, false, gestures_open)) {
    action.verb = ArmoryVerb::kClearPlace;
    action.set_no = set.set_no;
    action.layer = declared.layer;
    action.place = declared.place;
  }
  if (piece != nullptr && ImGui::MenuItem(core::Tr("Décrire"))) {
    action.describe_id = piece->item_id;
  }
  EndSkinPopup();
}

// UNE PLACE : son icône, sa pièce et son état. Un clic ouvre son sélecteur ;
// elle reçoit aussi une pièce glissée de l'onglet Pièces ou un objet tiré de
// l'Inventory, et son menu l'ôte.
void DrawPlace(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
               ArmoryLayer layer, std::uint8_t place, ImVec2 at, ImVec2 size,
               ArmoryWindowAction& action) {
  ImGui::PushID(static_cast<int>(static_cast<std::size_t>(layer) * kArmoryPlaceCount + place));
  ImGui::SetCursorScreenPos(at);
  const bool clicked = ImGui::InvisibleButton("##place", size);
  const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
  if (clicked && gestures_open) {
    state.picker.set_no = set.set_no;
    state.picker.layer = layer;
    state.picker.place = place;
    state.picker.asked = true;
    state.picker.search[0] = '\0';
  }
  const ArmorySetPlaceView* declared = FindArmorySetPlace(set, layer, place);
  const ArmoryPieceView* piece =
      declared != nullptr ? ArmoryPlacePiece(state, view, *declared) : nullptr;
  const bool held = piece == nullptr && layer == ArmoryLayer::kGeneral &&
                    place == kArmoryShieldPlace && ArmoryShieldHeld(state, view, set);
  if (piece != nullptr && ImGui::IsItemHovered()) {
    action.hovered_piece = piece->piece_no;
    action.hovered_id = piece->item_id;
    DrawArmoryPieceTooltip(*piece, view, state, ArmoryPlaceShortcutsText());
  }
  // LA CIBLE AVANT LE MENU : elle se rattache au dernier objet posé, la place.
  ImDrawList* const into = ImGui::GetWindowDrawList();
  const CarriedPiece fitting =
      gestures_open ? FittingDrag(state, view, set, layer, place) : CarriedPiece{};
  if (gestures_open && fitting.piece == nullptr) {
    if (const std::string_view reason = UnplacedReason(state, view, set, layer, place, at, size);
        !reason.empty()) {
      action.set_no = set.set_no;
      action.unplaced_reason = reason;
    }
  }
  if (fitting.piece != nullptr) {
    into->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), kArmoryDropLitColor, kCellRounding, 0,
                  kArmoryDropLitThickness);
    if (ImGui::BeginDragDropTarget()) {
      // UNE PIÈCE SE POSE ; un objet du sac se range d'abord.
      if (ImGui::AcceptDragDropPayload(fitting.payload) != nullptr) {
        action.verb = fitting.piece->bag_item ? ArmoryVerb::kDepositToPlace : ArmoryVerb::kSetPlace;
        action.set_no = set.set_no;
        action.layer = layer;
        action.place = place;
        action.piece_no = fitting.piece->piece_no;
        action.bag_slot = fitting.piece->bag_slot;
      }
      ImGui::EndDragDropTarget();
    }
  }
  const bool occupied = declared != nullptr && declared->piece_no.has_value();
  // LA PIÈCE TIRÉE DE SA PLACE, vers « Ôter du set » ou hors de l'armurerie.
  if (piece != nullptr && occupied && gestures_open) {
    DragArmoryPiece(
        *piece,
        ArmoryPieceDrag{.from_place = true, .set_no = set.set_no, .layer = layer, .place = place});
  }
  // LES DEUX GESTES QUI COURT-CIRCUITENT LE MENU, ceux de l'Inventory : Ctrl
  // décrit, Alt ôte du set. Au relâchement, comme le menu qui s'ouvre sur le
  // même bouton : la description naîtrait sinon derrière la fenêtre.
  const ImGuiIO& keys = ImGui::GetIO();
  const bool right_clicked =
      occupied && ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
  if (right_clicked && keys.KeyCtrl) {
    if (piece != nullptr) {
      action.describe_id = piece->item_id;
    }
  } else if (right_clicked && keys.KeyAlt) {
    if (gestures_open) {
      action.verb = ArmoryVerb::kClearPlace;
      action.set_no = set.set_no;
      action.layer = layer;
      action.place = place;
    }
  } else if (occupied) {
    DrawPlaceMenu(set, *declared, piece, gestures_open, action);
  }

  const float icon = Px(kArmoryRowIconPixels);
  const float padding = Px(kCellPaddingPixels);
  const ImVec2 cell(at.x + padding, at.y + (size.y - icon) * 0.5F);
  const ImVec2 cell_far(cell.x + icon, cell.y + icon);
  if (piece != nullptr) {
    into->AddRectFilled(cell, cell_far, kCellFill, kCellRounding);
    InventoryCellView shown;
    shown.icon = piece->icon;
    DrawIcon(into, shown, cell, icon);
    state.pieces_drawn.push_back(piece->piece_no);
  } else {
    into->AddRect(cell, cell_far, kCellEdge, kCellRounding);
  }

  const float line = ImGui::GetTextLineHeight();
  const float text_x = cell_far.x + ImGui::GetStyle().ItemSpacing.x;
  const float room = at.x + size.x - text_x;
  const float top = at.y + (size.y - 2.0F * line) * 0.5F;
  const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const char* const label = ArmoryPlaceLabel(place);
  if (piece != nullptr) {
    DrawArmoryClippedText(into, ImVec2(text_x, top), room, ImGui::GetColorU32(ImGuiCol_Text),
                          piece->name);
  } else if (held) {
    DrawArmoryClippedText(into, ImVec2(text_x, top), room, faint,
                          core::Tr("Tenue par l'arme à deux mains"));
  } else if (declared != nullptr && declared->piece_no.has_value()) {
    DrawArmoryClippedText(into, ImVec2(text_x, top), room, faint, core::Tr("Pièce introuvable"));
  } else {
    DrawArmoryClippedText(into, ImVec2(text_x, top), room, faint, core::Tr("Place libre"));
  }
  if (held) {
    DrawArmoryClippedText(into, ImVec2(text_x, top + line), room, faint, label);
  } else {
    const float radius = Px(kArmoryMarkRadiusPixels) * 0.75F;
    DrawArmoryMark(into, ImVec2(text_x + radius, top + line * 1.5F), radius,
                   ArmoryPlaceMark(piece));
    std::string state_line = label;
    if (piece != nullptr) {
      state_line += kArmoryListSeparator;
      state_line += PlaceStateWords(*piece);
    }
    const float after_mark = 3.0F * radius;
    DrawArmoryClippedText(into, ImVec2(text_x + after_mark, top + line), room - after_mark, faint,
                          state_line);
  }
  ImGui::PopID();
}

// UNE PIÈCE DU SÉLECTEUR : son icône, son nom et ses cards, où elle se
// trouve. Une pièce empêchée se grise, et son infobulle dit pourquoi.
// CE QUE L'INFOBULLE D'UNE LIGNE AJOUTE : l'empêchement, sinon ce que le choix
// fera de plus que poser la pièce.
[[nodiscard]] std::string PickerNote(const ArmoryPieceView& piece,
                                     const ArmoryPlaceChoice& choice) {
  if (choice.bar != ArmoryPlaceBar::kNone) {
    return ArmoryPlaceBarReason(choice.bar);
  }
  if (piece.bag_item) {
    std::string note = core::Tr("Elle sera rangée dans l'armurerie, puis mise à cette place.");
    if (piece.worn) {
      note = std::string(core::Tr("Elle est équipée : le serveur l'ôtera pour la ranger.")) + " " +
             note;
    }
    return note;
  }
  if (!choice.leaves_place.has_value()) {
    return {};
  }
  std::array<char, 160> leaves = {};
  std::snprintf(leaves.data(), leaves.size(), core::Tr("Elle quittera la place « %s » de ce set."),
                ArmoryPlaceLabel(*choice.leaves_place));
  return leaves.data();
}

// UNE LIGNE DU SÉLECTEUR : une pièce de l'armurerie, que le choix pose, ou un
// objet du sac, que le choix range d'abord.
void DrawPickerRow(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                   const ArmoryPieceView& piece, const ArmoryPlaceChoice& choice,
                   bool gestures_open, float row_height, ArmoryWindowAction& action) {
  const ArmoryWindowState::PlacePicker& picker = state.picker;
  ImGui::PushID(piece.bag_item ? "sac" : "armurerie");
  ImGui::PushID(static_cast<int>(piece.bag_item ? piece.bag_slot : piece.piece_no));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const bool barred = choice.bar != ArmoryPlaceBar::kNone;
  ImGui::BeginDisabled(!gestures_open || barred);
  // LA PIÈCE QUI TIENT DÉJÀ LA PLACE se marque comme choisie.
  const bool chosen = ImGui::Selectable("##piece", choice.bar == ArmoryPlaceBar::kAlreadyHere,
                                        ImGuiSelectableFlags_None, ImVec2(0.0F, row_height));
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    if (!piece.bag_item) {
      action.hovered_piece = piece.piece_no;
    }
    action.hovered_id = piece.item_id;
    DrawArmoryPieceTooltip(piece, view, state, PickerNote(piece, choice));
  }
  if (chosen && picker.place.has_value()) {
    action.verb = piece.bag_item ? ArmoryVerb::kDepositToPlace : ArmoryVerb::kSetPlace;
    action.set_no = set.set_no;
    action.layer = picker.layer;
    action.place = *picker.place;
    action.piece_no = piece.piece_no;
    action.bag_slot = piece.bag_slot;
    ImGui::CloseCurrentPopup();
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const float icon = Px(kArmoryRowIconPixels);
  InventoryCellView shown;
  shown.icon = piece.icon;
  DrawIcon(into, shown, ImVec2(at.x, at.y + (row_height - icon) * 0.5F), icon);
  if (!piece.bag_item) {
    state.pieces_drawn.push_back(piece.piece_no);
  }
  const float line = ImGui::GetTextLineHeight();
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const ImU32 ink = ImGui::GetColorU32(barred ? ImGuiCol_TextDisabled : ImGuiCol_Text);
  const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  // OÙ ELLE SE TROUVE, calé à droite : sa pastille, puis ses mots.
  const std::string where = ArmoryPiecePlaceText(piece);
  const float radius = Px(kArmoryMarkRadiusPixels) * 0.75F;
  const float where_width = TextWidth(where) + 3.0F * radius;
  const float where_x = at.x + width - where_width;
  DrawArmoryMark(into, ImVec2(where_x + radius, at.y + row_height * 0.5F), radius,
                 ArmoryMarkOf(piece.place));
  DrawArmoryClippedText(into, ImVec2(where_x + 3.0F * radius, at.y + (row_height - line) * 0.5F),
                        where_width, faint, where);
  const float text_x = at.x + icon + gap;
  const float room = std::max(0.0F, where_x - gap - text_x);
  const float top = at.y + (row_height - 2.0F * line) * 0.5F;
  DrawArmoryClippedText(into, ImVec2(text_x, top), room, ink, piece.name);
  DrawArmoryClippedText(into, ImVec2(text_x, top + line), room, faint, ArmoryPieceCardsLine(piece));
  ImGui::PopID();
  ImGui::PopID();
}

// LES LIGNES DE LA LISTE : les pièces de l'armurerie, puis, sous leur titre,
// les objets du sac. `choice` est nul pour le titre.
struct PickerLine {
  const ArmoryPieceView* piece = nullptr;
  const ArmoryPlaceChoice* choice = nullptr;
};

[[nodiscard]] std::vector<PickerLine> PickerLinesOf(const ArmoryView& view,
                                                    const ArmoryPlaceChoices& found) {
  std::vector<PickerLine> lines;
  lines.reserve(found.choices.size() + found.bag_choices.size() + 1);
  for (const ArmoryPlaceChoice& choice : found.choices) {
    lines.push_back(PickerLine{.piece = &view.pieces[static_cast<std::size_t>(choice.rank)],
                               .choice = &choice});
  }
  if (!found.bag_choices.empty()) {
    lines.push_back(PickerLine{});
  }
  for (const ArmoryPlaceChoice& choice : found.bag_choices) {
    lines.push_back(PickerLine{.piece = &view.bag_items[static_cast<std::size_t>(choice.rank)],
                               .choice = &choice});
  }
  return lines;
}

// LE SÉLECTEUR DE LA PLACE CLIQUÉE : une recherche, « Ôter du set » si elle
// est tenue, puis les pièces de l'armurerie qui y vont. Choisir l'une la pose.
void DrawPlacePicker(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                     const SkinArt& art, ArmoryWindowAction& action) {
  ArmoryWindowState::PlacePicker& picker = state.picker;
  if (picker.set_no != set.set_no) {
    picker.place.reset();
  }
  if (!picker.place.has_value()) {
    return;
  }
  if (std::exchange(picker.asked, false)) {
    ImGui::OpenPopup(kPickerId);
  }
  ImGui::SetNextWindowSize(ImVec2(Px(kPickerWidthPixels), 0.0F));
  if (!BeginSkinPopup(kPickerId)) {
    picker.place.reset();
    return;
  }
  const ArmoryLayer layer = picker.layer;
  const std::uint8_t place = *picker.place;
  const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
  std::array<char, 128> title = {};
  std::snprintf(title.data(), title.size(), core::Tr("%s : choisir une pièce"),
                ArmoryPlaceLabel(place));
  FaintText(title.data());
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##recherche_place", core::Tr("Set, pièce, card, enchantement, option"),
                           picker.search, sizeof(picker.search));
  const ArmorySetPlaceView* const declared = FindArmorySetPlace(set, layer, place);
  if (declared != nullptr && declared->piece_no.has_value()) {
    ImGui::BeginDisabled(!gestures_open);
    if (ImGui::Selectable(core::Tr("Ôter du set"))) {
      action.verb = ArmoryVerb::kClearPlace;
      action.set_no = set.set_no;
      action.layer = layer;
      action.place = place;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
  }
  ImGui::Separator();

  const ArmoryPlaceChoices found =
      ArmoryPlaceChoicesOf(state, view, set, layer, place, std::string_view(picker.search));
  const std::vector<PickerLine> lines = PickerLinesOf(view, found);
  if (found.fitting == 0) {
    FaintText(core::Tr("Rien dans l'armurerie ni dans l'Inventory ne va à cette place."));
  } else if (lines.empty()) {
    FaintText(core::Tr("Aucune pièce ne répond à la recherche."));
  } else {
    const float row_height = std::max(Px(kArmoryRowIconPixels), 2.0F * ImGui::GetTextLineHeight()) +
                             Px(kPickerRowAirPixels);
    const float pitch = row_height + ImGui::GetStyle().ItemSpacing.y;
    const float height = std::min(static_cast<float>(lines.size()) * pitch, Px(kPickerListPixels));
    if (ImGui::BeginChild("##choix", ImVec2(0.0F, height))) {
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(lines.size()), pitch);
      while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const PickerLine& line = lines[static_cast<std::size_t>(row)];
          if (line.choice == nullptr) {
            // LE TITRE DU GROUPE DU SAC, à la hauteur d'une ligne pour que la
            // liste garde son pas.
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + row_height - ImGui::GetTextLineHeight()));
            FaintText(core::Tr("Dans l'Inventory, pas encore rangé"));
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy(ImVec2(0.0F, row_height));
            continue;
          }
          DrawPickerRow(state, view, set, *line.piece, *line.choice, gestures_open, row_height,
                        action);
        }
      }
      PaintWindowScrollbar(art);
    }
    ImGui::EndChild();
  }
  EndSkinPopup();
}

// LES PLACES DE L'ÉTAGE MONTRÉ, autour du mannequin, chacune où la fenêtre
// d'équipement la met. Une place que l'étage n'a pas reste un vide : elle
// n'est pas une cible.
void DrawPlaces(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                ArmoryWindowAction& action) {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float line = ImGui::GetTextLineHeight();
  const ImVec2 mannequin(Px(kArmoryMannequinWidthPixels), Px(kArmoryMannequinHeightPixels));
  const float gap = Px(kColumnGapPixels);
  const float avail = ImGui::GetContentRegionAvail().x;
  const float column = std::max(Px(kLeastColumnPixels), (avail - mannequin.x - 2.0F * gap) * 0.5F);
  const float row = std::max(Px(kArmoryRowIconPixels) + 2.0F * Px(kCellPaddingPixels),
                             2.0F * line + style.ItemSpacing.y);
  const float pitch = row + Px(kPlaceGapPixels);
  const float rows_height =
      std::max(static_cast<float>(kLeftPlaces.size()) * pitch - Px(kPlaceGapPixels), mannequin.y);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float right = origin.x + column + gap + mannequin.x + gap;
  for (std::size_t rank = 0; rank < kLeftPlaces.size(); ++rank) {
    const float top = origin.y + static_cast<float>(rank) * pitch;
    if (ArmoryLayerHasPlace(state.sheet_layer, kLeftPlaces[rank])) {
      DrawPlace(state, view, set, state.sheet_layer, kLeftPlaces[rank], ImVec2(origin.x, top),
                ImVec2(column, row), action);
    }
    if (ArmoryLayerHasPlace(state.sheet_layer, kRightPlaces[rank])) {
      DrawPlace(state, view, set, state.sheet_layer, kRightPlaces[rank], ImVec2(right, top),
                ImVec2(column, row), action);
    }
  }
  DrawArmoryMannequin(
      state, set, ImVec2(origin.x + column + gap, origin.y + (rows_height - mannequin.y) * 0.5F),
      mannequin);
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(std::max(avail, 2.0F * column + mannequin.x + 2.0F * gap), rows_height));
}

// LES GESTES DU SET, la case D9 et la suppression. Les boutons passent à la
// ligne plutôt que de sortir de la fenêtre.
void DrawGestures(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                  const ArmorySetTally& tally, const SkinArt& art, ArmoryWindowAction& action) {
  const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  struct Gesture {
    ArmorySetGesture gesture;
    const char* label;
    bool useful;
  };
  const std::string wear = ArmorySetWearLabel(tally, core::Tr("Prendre et porter"));
  const std::array<Gesture, 3> gestures = {
      Gesture{ArmorySetGesture::kWear, wear.c_str(),
              set.wearable_here && !tally.WornWhole() &&
                  ArmorySetGestureUseful(ArmorySetGesture::kWear, tally)},
      Gesture{ArmorySetGesture::kTake, core::Tr("Prendre dans l'Inventory"),
              ArmorySetGestureUseful(ArmorySetGesture::kTake, tally)},
      Gesture{ArmorySetGesture::kStore, core::Tr("Ranger ce que j'en ai"),
              ArmorySetGestureUseful(ArmorySetGesture::kStore, tally)},
  };
  std::array<char, 96> label = {};
  float next_x = ImGui::GetCursorScreenPos().x;
  for (std::size_t rank = 0; rank < gestures.size(); ++rank) {
    const Gesture& shown = gestures[rank];
    std::snprintf(label.data(), label.size(), "%s###geste%zu", shown.label, rank);
    const float width = SkinSmallButtonWidth(label.data(), art);
    if (rank > 0 && next_x + width <= right) {
      ImGui::SameLine();
    }
    ImGui::BeginDisabled(!gestures_open || !shown.useful);
    if (SkinSmallButton(label.data(), art)) {
      PerformArmorySetGesture(shown.gesture, set, state, action);
    }
    ImGui::EndDisabled();
    if (shown.gesture == ArmorySetGesture::kWear &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      if (!set.wearable_here) {
        SkinTooltipFormat("%s", core::Tr("Ce personnage ne peut pas porter ce set."));
      } else if (const std::string detail = ArmorySetReadinessDetail(tally); !detail.empty()) {
        SkinTooltipFormat("%s", detail.c_str());
      }
    }
    next_x = ImGui::GetItemRectMax().x + gap;
  }

  std::array<char, 96> keep = {};
  std::snprintf(keep.data(), keep.size(), "%s###ranger_retire",
                core::Tr("Ranger ce que je retire"));
  static_cast<void>(SkinCheckBox(keep.data(), &state.store_replaced, art));
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", core::Tr("Les pièces que le set remplace repartent à l'armurerie au "
                                     "lieu de rester dans l'Inventory."));
  }
  const char* const remove = core::Tr("Supprimer le set");
  const float remove_width = SkinSmallButtonWidth(remove, art);
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                       std::max(0.0F, ImGui::GetContentRegionAvail().x - remove_width));
  ImGui::BeginDisabled(!gestures_open);
  if (SkinSmallButton(remove, art)) {
    state.delete_asked = true;
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s", core::Tr("Ses pièces restent dans l'armurerie."));
  }
}

}  // namespace

void DrawArmorySetSheet(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                        const SkinArt& art, float bottom_room, ArmoryWindowAction& action) {
  const float height = -(bottom_room + ImGui::GetStyle().ItemSpacing.y);
  if (!ImGui::BeginChild("##fiche", ImVec2(0.0F, height))) {
    ImGui::EndChild();
    return;
  }
  const ArmorySetTally tally = TallyArmorySet(state, view, set);
  DrawHeader(state, view, set, tally, art, action);
  if (state.open_set.has_value()) {
    if (set.wearable_here && !tally.WornWhole() && !tally.AllReady()) {
      FaintText(ArmorySetReadiness(tally));
    }
    DrawWarnings(state, view, set);
    DrawLayerSwitch(state, set, tally, art);
    // L'AIDE, tant qu'une place attend sa pièce et qu'un clic peut la donner.
    if (!ArmoryGesturesShut(view) && !set.pending && ArmorySetHasFreePlace(state, view, set)) {
      FaintText(core::Tr("Cliquez sur une place pour y mettre une pièce de l'armurerie."));
    }
    DrawPlaces(state, view, set, action);
    DrawArmoryClearPlaceZone(view, set, action);
    DrawPlacePicker(state, view, set, art, action);
    DrawGestures(state, view, set, tally, art, action);
  }
  PaintWindowScrollbar(art);
  ImGui::EndChild();
}

}  // namespace ro::ui
