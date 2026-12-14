// L'onglet Pièces de l'armurerie : filtres, tri, table, zone de dépôt.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/i18n.h"
#include "ro/ui/favorite_star.h"
#include "ro/ui/shortcut_bar.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// Les tris, dans l'ordre de `ArmorySort`.
constexpr std::array<const char*, kArmorySortCount> kSortLabels = {
    core::TrText("Nom"), core::TrText("Emplacement"), core::TrText("Endroit"), core::TrText("Sets"),
    core::TrText("Favoris d'abord")};

// LA CLÉ QUE CHAQUE COLONNE TRIE ; celle des gestes ne trie pas.
[[nodiscard]] std::optional<ArmorySort> SortOfColumn(int column) noexcept {
  switch (static_cast<ArmoryColumn>(column)) {
    case ArmoryColumn::kFavorite:
      return ArmorySort::kFavorite;
    case ArmoryColumn::kPiece:
      return ArmorySort::kName;
    case ArmoryColumn::kSets:
      return ArmorySort::kSets;
    case ArmoryColumn::kPlace:
      return ArmorySort::kPlace;
    case ArmoryColumn::kGesture:
      break;
  }
  return std::nullopt;
}

// LA COLONNE D'UNE CLÉ ; « Par famille » n'en a pas.
[[nodiscard]] std::optional<int> ColumnOfSort(ArmorySort sort) noexcept {
  switch (sort) {
    case ArmorySort::kName:
      return ArmoryColumnRank(ArmoryColumn::kPiece);
    case ArmorySort::kSets:
      return ArmoryColumnRank(ArmoryColumn::kSets);
    case ArmorySort::kPlace:
      return ArmoryColumnRank(ArmoryColumn::kPlace);
    case ArmorySort::kFavorite:
      return ArmoryColumnRank(ArmoryColumn::kFavorite);
    case ArmorySort::kFamily:
      break;
  }
  return std::nullopt;
}

// LE PREMIER DES SETS D'UNE PIÈCE dans l'ordre des noms ; vide hors set.
[[nodiscard]] std::string_view FirstSetName(const ArmoryPieceView& piece,
                                            std::span<const ArmorySetView> sets) {
  std::optional<std::string_view> first;
  for (const std::uint16_t set_no : piece.set_nos) {
    if (const ArmorySetView* set = FindArmorySet(sets, set_no); set != nullptr) {
      if (!first.has_value() || set->name < *first) {
        first = set->name;
      }
    }
  }
  return first.value_or(std::string_view());
}

// La largeur du choix du tri, en pixels d'art.
constexpr float kSortComboPixels = 120.0F;
// La largeur de départ de la colonne des sets, en pixels d'art. La colonne de
// la pièce prend ce qui reste.
constexpr float kSetsColumnPixels = 130.0F;
// Ce que la colonne de la pièce garde au moins quand la fenêtre se rétrécit.
constexpr float kLeastPieceColumnPixels = 120.0F;
// Les lignes qu'une table garde au moins, quelle que soit la fenêtre.
constexpr float kArmoryLeastTableRows = 2.0F;

// Une liste entière qu'on survole avec un objet qu'elle prendrait : un voile
// de la couleur du liseré.
constexpr ImU32 kDepositListLitFill = IM_COL32(74, 136, 220, 28);

}  // namespace

int CompareArmoryPieces(const ArmoryPieceView& left, const ArmoryPieceView& right, ArmorySort sort,
                        bool descending, std::span<const ArmorySetView> sets) {
  const auto by = [](auto a, auto b) { return a < b ? -1 : (a > b ? 1 : 0); };
  int order = 0;
  switch (sort) {
    case ArmorySort::kFamily:
      order = by(static_cast<int>(left.family), static_cast<int>(right.family));
      break;
    case ArmorySort::kPlace:
      order = by(static_cast<int>(left.place), static_cast<int>(right.place));
      if (order == 0) {
        order = left.holder.compare(right.holder);
      }
      break;
    case ArmorySort::kSets:
      order = by(!left.set_nos.empty(), !right.set_nos.empty());
      if (order == 0) {
        order = FirstSetName(left, sets).compare(FirstSetName(right, sets));
      }
      break;
    case ArmorySort::kName:
      order = left.name.compare(right.name);
      break;
    case ArmorySort::kFavorite:
      order = by(!left.favorite, !right.favorite);
      break;
  }
  if (descending) {
    order = -order;
  }
  if (order == 0) {
    order = left.name.compare(right.name);
  }
  return order != 0 ? order : by(left.piece_no, right.piece_no);
}

namespace {

// La pièce passe-t-elle la recherche et les trois cases ? La famille est à part :
// les comptes des filtres en dépendent, pas elle d'eux.
[[nodiscard]] bool PassesCommonFilters(const ArmoryWindowState& state, const ArmoryView& view,
                                       const ArmoryPieceView& piece, std::string_view needle) {
  if (state.wearable_only && !piece.wearable_here) {
    return false;
  }
  if (state.outside_sets_only && !piece.set_nos.empty()) {
    return false;
  }
  if (state.favorites_only && !piece.favorite) {
    return false;
  }
  return ArmoryPieceMatches(piece, view.sets, needle);
}

// UN FILTRE PAR FAMILLE, avec son compte : « Tout », « Équipements » (tout
// sauf les costumes), puis chaque famille. Les boutons passent à la ligne
// plutôt que de sortir de la fenêtre.
void DrawFamilyFilters(ArmoryWindowState& state, const SkinArt& art) {
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  std::array<char, 96> label = {};
  float next_x = 0.0F;
  bool first = true;
  // Vrai quand le bouton est cliqué.
  const auto chip = [&](const char* title, int count, const char* id, bool active) {
    std::snprintf(label.data(), label.size(), "%s (%d)###%s", title, count, id);
    const float width = SkinSmallButtonWidth(label.data(), art);
    if (!first && next_x + width <= right) {
      ImGui::SameLine();
    }
    first = false;
    const bool clicked = SkinSmallToggleButton(label.data(), active, art);
    next_x = ImGui::GetItemRectMax().x + gap;
    return clicked;
  };
  const bool every = !state.family.has_value() && !state.equipment_only;
  if (chip(core::Tr("Tout"), state.filtered_total, "famille_tout", every)) {
    state.family.reset();
    state.equipment_only = false;
  }
  if (chip(core::Tr("Équipements"), ArmoryEquipmentCount(state), "famille_equipements",
           state.equipment_only)) {
    state.family.reset();
    state.equipment_only = true;
  }
  std::array<char, 16> id = {};
  for (std::size_t rank = 0; rank < kArmoryFamilyCount; ++rank) {
    const auto family = static_cast<ArmoryFamily>(rank);
    std::snprintf(id.data(), id.size(), "famille%zu", rank);
    if (chip(ArmoryFamilyLabel(family), state.family_counts[rank], id.data(),
             state.family == family)) {
      state.family = family;
      state.equipment_only = false;
    }
  }
}

// Les trois cases et le tri, sur une ligne quand elle tient.
void DrawFilterLine(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art) {
  static_cast<void>(DrawArmoryWearableBox("portables", &state.wearable_only, view, art));
  ImGui::SameLine();
  std::array<char, 64> outside = {};
  std::snprintf(outside.data(), outside.size(), "%s###hors_set", core::Tr("Hors set"));
  static_cast<void>(SkinCheckBox(outside.data(), &state.outside_sets_only, art));
  ImGui::SameLine();
  std::array<char, 64> favorites = {};
  std::snprintf(favorites.data(), favorites.size(), "%s###favoris", core::Tr("Favoris"));
  static_cast<void>(SkinCheckBox(favorites.data(), &state.favorites_only, art));

  const char* const sort_title = core::Tr("Tri");
  const float sort_width =
      ImGui::CalcTextSize(sort_title).x + ImGui::GetStyle().ItemSpacing.x + Px(kSortComboPixels);
  ImGui::SameLine();
  // Le tri se cale à droite s'il tient, sinon il passe à la ligne.
  if (ImGui::GetContentRegionAvail().x >= sort_width) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sort_width);
  } else {
    ImGui::NewLine();
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(sort_title);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(Px(kSortComboPixels));
  int chosen = static_cast<int>(state.sort);
  if (SkinCombo("##tri", &chosen, kSortLabels, art)) {
    state.sort = static_cast<ArmorySort>(chosen);
    state.sort_descending = false;
  }
}

// LES LIGNES VISIBLES, ET ELLES SEULES. Une armurerie compte jusqu'à des
// milliers de pièces : le découpeur d'ImGui saute les autres en gardant leur
// hauteur, et l'ascenseur reste celui de la table entière. Toutes les lignes ont
// la même hauteur, ce qui permet de mesurer la première pour placer les autres.
void DrawVisibleRows(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                     std::span<const int> order, std::span<const std::vector<int>> members,
                     float row_height, ArmoryWindowAction& action) {
  const std::optional<std::uint32_t> held = state.held_piece;
  state.held_piece.reset();
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(order.size()));
  if (held.has_value()) {
    for (std::size_t line = 0; line < order.size(); ++line) {
      if (ArmoryRowKey(ArmoryRowPiece(view, order[line])) == *held) {
        clipper.IncludeItemByIndex(static_cast<int>(line));
        break;
      }
    }
  }
  while (clipper.Step()) {
    for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; ++line) {
      const auto at = static_cast<std::size_t>(line);
      DrawArmoryPieceRow(ArmoryRowPiece(view, order[at]), state, view, art, row_height,
                         members.empty() ? std::span<const int>() : members[at], action);
    }
  }
}

}  // namespace

const ArmoryPieceView& ArmoryRowPiece(const ArmoryView& view, int rank) {
  const auto at = static_cast<std::size_t>(rank);
  return at < view.pieces.size() ? view.pieces[at] : view.bag_items[at - view.pieces.size()];
}

float ArmoryPieceRowHeight(bool detailed) {
  // Les étages se touchent : l'espacement d'ImGui ne vient qu'en marge.
  const float lines = detailed ? kArmoryDetailedRowLines : kArmoryCompactRowLines;
  return std::max(Px(kArmoryRowIconPixels),
                  lines * ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y);
}

float ArmoryStarSortRoom() {
  // La largeur qu'ImGui donne à sa flèche de tri : une fraction de la police,
  // plus la marge d'un cadre, tronquée au pixel.
  constexpr float kSortArrowScale = 0.65F;
  return std::trunc(ImGui::GetFontSize() * kSortArrowScale + ImGui::GetStyle().FramePadding.x);
}

float ArmoryStarColumnWidth() { return ImGui::GetFrameHeight() + ArmoryStarSortRoom(); }

float ArmoryStarCenterX(float cell_min_x, float cell_max_x) {
  return cell_min_x + std::max(cell_max_x - cell_min_x - ArmoryStarSortRoom(), 0.0F) * 0.5F;
}

float ArmoryPieceTableLeastHeight(bool detailed) {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float header = ImGui::GetTextLineHeight() + 2.0F * style.CellPadding.y;
  const float row = ArmoryPieceRowHeight(detailed) + 2.0F * style.CellPadding.y;
  return header + kArmoryLeastTableRows * row;
}

void NoteArmoryLeastHeight(ArmoryWindowState& state, float table, float below) {
  const float above = ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y;
  state.least_height = above + table + below + ImGui::GetStyle().WindowPadding.y;
}

namespace {

// LES EN-TÊTES, comme `TableHeadersRow` les pose, et une étoile creuse sur
// celui des favoris, qui n'a pas de mot.
void DrawHeaders() {
  ImGui::TableNextRow(ImGuiTableRowFlags_Headers, ImGui::TableGetHeaderRowHeight());
  for (int column = 0; column < kArmoryColumnCount; ++column) {
    if (!ImGui::TableSetColumnIndex(column)) {
      continue;
    }
    ImGui::PushID(column);
    ImGui::TableHeader(ImGui::TableGetColumnName(column));
    ImGui::PopID();
    if (column != ArmoryColumnRank(ArmoryColumn::kFavorite)) {
      continue;
    }
    const ImVec2 least = ImGui::GetItemRectMin();
    const ImVec2 most = ImGui::GetItemRectMax();
    DrawFavoriteStar(ImGui::GetWindowDrawList(),
                     ImVec2(ArmoryStarCenterX(least.x, most.x), (least.y + most.y) * 0.5F),
                     Px(kFavoriteStarRadius), false, ImGui::GetColorU32(ImGuiCol_Text));
    if (ImGui::IsItemHovered()) {
      SkinTooltipFormat("%s", core::Tr("Favoris"));
    }
  }
}

// LES EN-TÊTES ET LE TRI RESTENT D'ACCORD. Un clic sur un en-tête change le
// tri ; un tri changé ailleurs — le combo — pose sa flèche. À la première
// image, l'en-tête reçoit le tri, quoi que la table se rappelle.
void SyncHeaderSort(ArmoryHeaderSort& sort) {
  ImGuiTableSortSpecs* const specs = ImGui::TableGetSortSpecs();
  if (specs == nullptr) {
    return;
  }
  std::optional<ArmorySort> shown_key;
  bool shown_descending = false;
  if (specs->SpecsCount > 0) {
    shown_key = SortOfColumn(specs->Specs[0].ColumnIndex);
    shown_descending = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
  }
  if (sort.shown && specs->SpecsDirty) {
    sort.key = shown_key;
    sort.descending = shown_key.has_value() && shown_descending;
    specs->SpecsDirty = false;
    return;
  }
  specs->SpecsDirty = false;
  sort.shown = true;
  if (shown_key == sort.key && (!sort.key.has_value() || shown_descending == sort.descending)) {
    return;
  }
  const std::optional<int> column = sort.key.has_value() ? ColumnOfSort(*sort.key) : std::nullopt;
  if (column.has_value()) {
    ImGui::TableSetColumnSortDirection(
        *column, sort.descending ? ImGuiSortDirection_Descending : ImGuiSortDirection_Ascending,
        false);
  } else {
    ImGui::TableSetColumnSortDirection(ArmoryColumnRank(ArmoryColumn::kPiece),
                                       ImGuiSortDirection_None, false);
  }
}

}  // namespace

const char* ArmoryEmptyPiecesText(const ArmoryView& view, const ArmoryPieceTable& table) {
  if (!table.order.empty()) {
    return nullptr;
  }
  if (view.loading) {
    return core::Tr("Réception de la liste...");
  }
  if (view.pieces.empty()) {
    // NON TENUE, ELLE N'EST PAS VIDE pour autant : la ligne d'état dit
    // pourquoi rien ne se montre.
    return ArmoryGesturesShut(view) ? nullptr : core::Tr("L'armurerie est vide.");
  }
  return table.empty_text;
}

void DrawArmoryPieceTable(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                          const ArmoryPieceTable& table, ArmoryWindowAction& action) {
  // TRIABLE À TROIS ÉTATS : sans flèche, la table garde l'ordre que son onglet
  // donne — « Par famille » à l'onglet Pièces, les pièces portées d'abord à
  // l'onglet Sur moi.
  const auto flags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter |
                     ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                     ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable |
                     ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate;
  // LA COLONNE DES GESTES A LA LARGEUR DE CE QUE LA TABLE MONTRE : « Prendre »
  // et « Équiper » dès qu'une pièce rangée s'y trouve — l'un sous l'autre si
  // la ligne les tient, côte à côte sinon —, « Ranger » seul ailleurs —
  // l'onglet Sur moi n'a que lui.
  const float row_height = ArmoryPieceRowHeight(state.pieces_detailed);
  const bool takes = std::ranges::any_of(table.order, [&view](int rank) {
    return ArmoryRowPiece(view, rank).place == ArmoryPlace::kStored;
  });
  const float store_width = SkinSmallButtonWidth(core::Tr("Ranger"), art);
  const float take_width = SkinSmallButtonWidth(core::Tr("Prendre"), art);
  const float wear_width = SkinSmallButtonWidth(core::Tr("Équiper"), art);
  const float take_pair_width = ArmoryGesturesStacked(row_height, art)
                                    ? std::max(take_width, wear_width)
                                    : take_width + ImGui::GetStyle().ItemSpacing.x + wear_width;
  const float gesture_width = takes ? std::max(take_pair_width, store_width) : store_width;
  const float place_width = ArmoryPlaceColumnWidth();
  NoteArmoryLeastWidth(state, ImGui::GetCursorScreenPos().x +
                                  ArmoryTableMargins(kArmoryColumnCount) + ArmoryStarColumnWidth() +
                                  Px(kLeastPieceColumnPixels) + Px(kSetsColumnPixels) +
                                  place_width + gesture_width);
  if (!ImGui::BeginTable(table.id, kArmoryColumnCount, flags, ImVec2(0.0F, table.height))) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  // L'ÉTOILE : une colonne étroite, triable — les favorites d'abord.
  ImGui::TableSetupColumn("###etoile",
                          ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize,
                          ArmoryStarColumnWidth());
  ImGui::TableSetupColumn(core::Tr("Équipement"), ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(core::Tr("Sets"), ImGuiTableColumnFlags_WidthFixed,
                          Px(kSetsColumnPixels));
  // 🔴 « OÙ » NE SE TIRE PAS PAR SON BORD DROIT. La colonne des gestes, qui le
  // suit, garde sa largeur à chaque image : ce qu'« Où » y gagnerait serait
  // pris à la pièce, la seule élastique, dont le rétrécissement recule le bord
  // gauche d'« Où » — et la colonne grandirait encore, souris immobile. Elle
  // se règle par la poignée des sets.
  ImGui::TableSetupColumn(core::Tr("Où"),
                          ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoDirectResize_,
                          place_width);
  ImGui::TableSetupColumn("##geste",
                          ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize |
                              ImGuiTableColumnFlags_NoSort,
                          gesture_width);
  if (table.sort != nullptr) {
    SyncHeaderSort(*table.sort);
  }
  DrawHeaders();

  if (table.order.empty()) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(ArmoryColumnRank(ArmoryColumn::kPiece));
    if (const char* empty = ArmoryEmptyPiecesText(view, table); empty != nullptr) {
      ImGui::TextDisabled("%s", empty);
    }
  } else {
    DrawVisibleRows(state, view, art, table.order, table.members, row_height, action);
  }
  PaintWindowScrollbar(art);
  ImDrawList* const rows_paint = ImGui::GetWindowDrawList();
  const ImRect outer = ImGui::GetCurrentTable()->OuterRect;
  ImGui::EndTable();

  ImGui::PushID(table.id);
  AcceptArmoryDepositOver(view, outer.Min, outer.Max, rows_paint, "depot", action);
  ImGui::PopID();
}

namespace {

// LA ZONE DE DÉPÔT : un objet de l'Inventory lâché ici entre dans l'armurerie.
// CE QUE LA ZONE PREND : l'Inventory et l'équipement porté déposent — une
// pièce du coffre ou de la charrette passe d'abord par le sac —, et seulement
// ce que l'armurerie prendrait, comme `app` l'a dit, et qui ne buterait pas
// sur le plafond de son étagère. Une pièce portée part telle quelle : le
// serveur l'ôte avant de la ranger.
[[nodiscard]] bool Depositable(const ArmoryView& view, const ItemDrag& item) noexcept {
  return (item.from == ItemHolder::kInventory || item.from == ItemHolder::kEquipment) &&
         item.client_slot != 0 && item.armory_takes &&
         !std::ranges::binary_search(view.shelf_full_slots, item.client_slot);
}

// L'OBJET DU SAC QUE L'ARMURERIE PRENDRAIT, s'il est porté et qu'elle est
// tenue ; nul sinon. Bloquée, elle n'accepte rien, ni ce qu'elle refuserait.
[[nodiscard]] const ItemDrag* DepositableCarried(const ArmoryView& view) {
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  if (ArmoryGesturesShut(view) || carried == nullptr || !carried->IsDataType(kItemDragPayload) ||
      carried->DataSize != static_cast<int>(sizeof(ItemDrag))) {
    return nullptr;
  }
  const auto* const item = static_cast<const ItemDrag*>(carried->Data);
  return Depositable(view, *item) ? item : nullptr;
}

void DrawDropZone(const ArmoryView& view, float zone_height, ArmoryWindowAction& action) {
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  ImGui::InvisibleButton("##depot", ImVec2(width, zone_height));
  const ImVec2 bottom_right(top_left.x + width, top_left.y + zone_height);

  // LA ZONE NE S'ALLUME QUE POUR CE QUE L'ARMURERIE PRENDRAIT, venu du sac.
  const ItemDrag* const item = DepositableCarried(view);
  const bool lit = item != nullptr;
  ImDrawList* const into = ImGui::GetWindowDrawList();
  into->AddRectFilled(top_left, bottom_right, kArmoryDropZoneFill,
                      Px(kArmoryDropZoneRoundingPixels));
  into->AddRect(top_left, bottom_right, lit ? kArmoryDropLitColor : kArmoryDropZoneEdge,
                Px(kArmoryDropZoneRoundingPixels), 0, lit ? Px(kArmoryDropLitPixels) : 1.0F);

  const char* const first = core::Tr("Glisser ici une pièce de l'Inventory");
  const char* const second = core::Tr("ou clic droit dans l'Inventory, puis « Vers l'armurerie »");
  const float line = ImGui::GetTextLineHeight();
  const float middle_x = (top_left.x + bottom_right.x) * 0.5F;
  const float first_top = (top_left.y + bottom_right.y) * 0.5F - line;
  into->PushClipRect(top_left, bottom_right, true);
  into->AddText(ImVec2(middle_x - ImGui::CalcTextSize(first).x * 0.5F, first_top),
                ImGui::GetColorU32(ImGuiCol_Text), first);
  into->AddText(ImVec2(middle_x - ImGui::CalcTextSize(second).x * 0.5F, first_top + line),
                ImGui::GetColorU32(ImGuiCol_TextDisabled), second);
  into->PopClipRect();

  if (!lit || !ImGui::BeginDragDropTarget()) {
    return;
  }
  if (const ImGuiPayload* dropped = ImGui::AcceptDragDropPayload(kItemDragPayload);
      dropped != nullptr) {
    action.verb = ArmoryVerb::kDeposit;
    action.bag_slot = item->client_slot;
  }
  ImGui::EndDragDropTarget();
}

}  // namespace

void AcceptArmoryDepositOver(const ArmoryView& view, ImVec2 least, ImVec2 most,
                             ImDrawList* paint_into, const char* id, ArmoryWindowAction& action) {
  const ItemDrag* const item = DepositableCarried(view);
  if (item == nullptr || !ImGui::BeginDragDropTargetCustom(ImRect(least, most), ImGui::GetID(id))) {
    return;
  }
  const ImGuiPayload* const accepted = ImGui::AcceptDragDropPayload(
      kItemDragPayload,
      ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
  // `Preview` : la zone a reçu l'objet à l'image d'avant, aucune cible plus
  // petite ne le lui a pris.
  if (accepted != nullptr && accepted->Preview) {
    // Le liseré rentre dans la zone de sa demi-épaisseur : la fenêtre-enfant
    // rogne ce qui la déborde.
    const float inset = Px(kArmoryDropLitPixels) * 0.5F;
    paint_into->PushClipRect(least, most, false);
    paint_into->AddRectFilled(least, most, kDepositListLitFill);
    paint_into->AddRect(ImVec2(least.x + inset, least.y + inset),
                        ImVec2(most.x - inset, most.y - inset), kArmoryDropLitColor, 0.0F, 0,
                        Px(kArmoryDropLitPixels));
    paint_into->PopClipRect();
  }
  if (accepted != nullptr && accepted->IsDelivery()) {
    action.verb = ArmoryVerb::kDeposit;
    action.bag_slot = item->client_slot;
  }
  ImGui::EndDragDropTarget();
}

namespace {

// LE COMPTE FILTRÉ, en pièces et non en lignes, le groupement, et le rangement
// de tout l'équipement non porté.
void DrawCountLine(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                   ArmoryWindowAction& action) {
  const int shown = state.order_counts.empty()
                        ? static_cast<int>(state.order.size())
                        : std::reduce(state.order_counts.begin(), state.order_counts.end());
  std::array<char, 64> count = {};
  std::snprintf(count.data(), count.size(), core::Tr("%d pièces sur %d"), shown,
                static_cast<int>(view.pieces.size()));
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(count.data());

  DrawArmoryGroupButton(state, art);
  // La grille n'a pas d'étages.
  if (!state.pieces_grid) {
    DrawArmoryDetailButton(state, art);
  }
  // LA GRILLE OU LA TABLE : le libellé dit ce que le clic montrera.
  std::array<char, 64> layout = {};
  std::snprintf(layout.data(), layout.size(), "%s###grille",
                state.pieces_grid ? core::Tr("Liste") : core::Tr("Grille"));
  ImGui::SameLine();
  if (SkinSmallButton(layout.data(), art)) {
    state.pieces_grid = !state.pieces_grid;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", state.pieces_grid ? core::Tr("Montrer les pièces en liste")
                                              : core::Tr("Montrer les pièces en grille d'icônes"));
  }
  DrawArmoryStoreUnwornButton(state, view, art, action);
}

// CE QUI SÉPARE DEUX LIGNES DE MÊME SORTE : l'endroit et qui la tient, portée
// ou non, pièce ou objet du sac, inscrite au jeu de rechange ou non.
using AlikeRowKey = std::tuple<std::uint32_t, int, std::string_view, bool, bool, bool>;

// UNE LIGNE QUI SE GROUPE : d'une sorte connue, ni favorite, ni citée par un
// set, ni en attente d'un verdict, ni perdue.
[[nodiscard]] bool Foldable(const ArmoryPieceView& piece) noexcept {
  return piece.alike != 0 && !piece.favorite && piece.set_nos.empty() && !piece.pending &&
         !piece.favorite_pending && !piece.lost;
}

}  // namespace

void FoldArmoryAlike(const ArmoryView& view, std::vector<int>& order, std::vector<int>& counts,
                     std::vector<std::vector<int>>& members) {
  counts.clear();
  members.clear();
  std::vector<int> kept;
  kept.reserve(order.size());
  std::map<AlikeRowKey, std::size_t> line_of;
  for (const int rank : order) {
    const ArmoryPieceView& piece = ArmoryRowPiece(view, rank);
    if (Foldable(piece)) {
      const AlikeRowKey key{piece.alike,    static_cast<int>(piece.place), piece.holder, piece.worn,
                            piece.bag_item, piece.in_equip_switch};
      const auto [line, fresh] = line_of.try_emplace(key, kept.size());
      if (!fresh) {
        ++counts[line->second];
        members[line->second].push_back(rank);
        continue;
      }
    }
    kept.push_back(rank);
    counts.push_back(1);
    members.push_back({rank});
  }
  order = std::move(kept);
}

bool DrawArmoryWearableBox(const char* id, bool* value, const ArmoryView& view,
                           const SkinArt& art) {
  std::array<char, 96> wearable = {};
  if (view.character_name.empty()) {
    std::snprintf(wearable.data(), wearable.size(), "%s###%s",
                  core::Tr("Portables par ce personnage"), id);
  } else {
    const std::string name(view.character_name);
    std::array<char, 64> by_name = {};
    std::snprintf(by_name.data(), by_name.size(), core::Tr("Portables par %s"), name.c_str());
    std::snprintf(wearable.data(), wearable.size(), "%s###%s", by_name.data(), id);
  }
  return SkinCheckBox(wearable.data(), value, art);
}

void DrawArmoryGroupButton(ArmoryWindowState& state, const SkinArt& art) {
  // LE LIBELLÉ DIT CE QUE LE CLIC FERA, comme au Storage ; l'identité ne
  // change pas avec lui.
  std::array<char, 64> label = {};
  std::snprintf(label.data(), label.size(), "%s###grouper",
                state.group_alike ? core::Tr("Dégrouper") : core::Tr("Grouper"));
  ImGui::SameLine();
  if (SkinSmallButton(label.data(), art)) {
    state.group_alike = !state.group_alike;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat(
        "%s", state.group_alike
                  ? core::Tr("Les pièces identiques sont groupées. Cliquer pour les séparer.")
                  : core::Tr("Cliquer pour grouper les pièces identiques. Une favorite, ou une "
                             "pièce qu'un set cite, reste seule ; un geste sur une ligne groupée "
                             "vise une seule de ses pièces."));
  }
}

void DrawArmoryStoreUnwornButton(ArmoryWindowState& state, const ArmoryView& view,
                                 const SkinArt& art, ArmoryWindowAction& action) {
  std::array<char, 128> store = {};
  std::snprintf(store.data(), store.size(), "%s (%d)###ranger_non_porte",
                core::Tr("Ranger l'équipement non porté"), view.unworn_count);
  const float width = SkinSmallButtonWidth(store.data(), art);
  ImGui::SameLine();
  NoteArmoryLeastWidth(state, ImGui::GetCursorScreenPos().x + width);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                       std::max(0.0F, ImGui::GetContentRegionAvail().x - width));
  ImGui::BeginDisabled(ArmoryGesturesShut(view) || view.unworn_count <= 0);
  if (SkinSmallButton(store.data(), art)) {
    action.verb = ArmoryVerb::kStoreUnworn;
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s",
                      core::Tr("Range dans l'armurerie tout l'équipement de l'Inventory que "
                               "ce personnage ne porte pas. Les pièces favorites restent dans "
                               "l'Inventory."));
  }
}

int ArmoryEquipmentCount(const ArmoryWindowState& state) noexcept {
  return state.filtered_total -
         state.family_counts[static_cast<std::size_t>(ArmoryFamily::kCostume)];
}

void RefreshArmoryOrder(ArmoryWindowState& state, const ArmoryView& view) {
  // ImGui termine toujours le tampon de saisie.
  const std::string_view needle(state.search);
  if (state.order_ready && state.order_revision == view.revision && state.order_search == needle &&
      state.order_family == state.family && state.order_equipment_only == state.equipment_only &&
      state.order_wearable_only == state.wearable_only &&
      state.order_outside_sets_only == state.outside_sets_only &&
      state.order_favorites_only == state.favorites_only &&
      state.order_group_alike == state.group_alike && state.order_sort == state.sort &&
      state.order_sort_descending == state.sort_descending) {
    return;
  }
  state.order_ready = true;
  state.order_revision = view.revision;
  state.order_search.assign(needle);
  state.order_family = state.family;
  state.order_equipment_only = state.equipment_only;
  state.order_wearable_only = state.wearable_only;
  state.order_outside_sets_only = state.outside_sets_only;
  state.order_favorites_only = state.favorites_only;
  state.order_group_alike = state.group_alike;
  state.order_sort = state.sort;
  state.order_sort_descending = state.sort_descending;

  state.family_counts.fill(0);
  state.filtered_total = 0;
  state.order.clear();
  for (std::size_t rank = 0; rank < view.pieces.size(); ++rank) {
    const ArmoryPieceView& piece = view.pieces[rank];
    if (!PassesCommonFilters(state, view, piece, needle)) {
      continue;
    }
    ++state.family_counts[static_cast<std::size_t>(piece.family)];
    ++state.filtered_total;
    const bool family_shown = state.family.has_value()
                                  ? *state.family == piece.family
                                  : !state.equipment_only || piece.family != ArmoryFamily::kCostume;
    if (family_shown) {
      state.order.push_back(static_cast<int>(rank));
    }
  }
  std::ranges::stable_sort(state.order, [&](int left, int right) {
    return CompareArmoryPieces(view.pieces[static_cast<std::size_t>(left)],
                               view.pieces[static_cast<std::size_t>(right)], state.sort,
                               state.sort_descending, view.sets) < 0;
  });
  state.order_counts.clear();
  state.order_members.clear();
  if (state.group_alike) {
    FoldArmoryAlike(view, state.order, state.order_counts, state.order_members);
  }
}

void DrawArmoryPiecesTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         float bottom_room, ArmoryWindowAction& action) {
  RefreshArmoryOrder(state, view);
  DrawFamilyFilters(state, art);
  DrawFilterLine(state, view, art);
  // LE COMBO ET LES EN-TÊTES DISENT LE MÊME TRI : « Par famille » ne pose
  // aucune flèche, et un en-tête sans flèche y revient.
  ArmoryHeaderSort& header = state.pieces_header;
  header.key =
      state.sort == ArmorySort::kFamily ? std::nullopt : std::optional<ArmorySort>(state.sort);
  header.descending = state.sort_descending;
  // Un filtre ou un tri qui vient de changer vaut dès cette image.
  RefreshArmoryOrder(state, view);

  const ImGuiStyle& style = ImGui::GetStyle();
  const float zone_height =
      2.0F * ImGui::GetTextLineHeight() + 2.0F * style.FramePadding.y + style.ItemSpacing.y;
  const float count_height = std::max(ImGui::GetFrameHeight(), SkinSmallButtonHeight(art));
  const float below = bottom_room + zone_height + count_height + 3.0F * style.ItemSpacing.y;
  const float table_height = -below;
  NoteArmoryLeastHeight(state, ArmoryPieceTableLeastHeight(state.pieces_detailed), below);
  const ArmoryPieceTable table{.sort = &state.pieces_header,
                               .id = "##pieces",
                               .order = state.order,
                               .counts = state.order_counts,
                               .members = state.order_members,
                               .empty_text = core::Tr("Aucune pièce ne répond à ces filtres."),
                               .height = table_height};
  if (state.pieces_grid) {
    DrawArmoryPieceGrid(state, view, art, table, action);
  } else {
    DrawArmoryPieceTable(state, view, art, table, action);
  }
  state.sort = header.key.value_or(ArmorySort::kFamily);
  state.sort_descending = header.key.has_value() && header.descending;
  DrawDropZone(view, zone_height, action);
  DrawCountLine(state, view, art, action);
}

}  // namespace ro::ui
