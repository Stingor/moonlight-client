// L'onglet Sur moi de l'armurerie : l'équipement que le personnage connecté
// tient, pièces et objets du sac, porté d'abord. Voir `armory_parts.h`.

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"

namespace ro::ui {
namespace {

// L'ORDRE DES LIGNES : ce qui est porté, puis ce qui est dans l'Inventory ;
// dans chacun, par famille d'emplacement, puis par nom. La clé de la ligne
// départage.
[[nodiscard]] bool ComesBefore(const ArmoryPieceView& left, const ArmoryPieceView& right) {
  if (left.worn != right.worn) {
    return left.worn;
  }
  if (left.family != right.family) {
    return static_cast<int>(left.family) < static_cast<int>(right.family);
  }
  if (const int by_name = left.name.compare(right.name); by_name != 0) {
    return by_name < 0;
  }
  return ArmoryRowKey(left) < ArmoryRowKey(right);
}

// LE COMPTE DES LIGNES, et le rangement de l'équipement non porté.
void DrawCountLine(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                   ArmoryWindowAction& action) {
  std::array<char, 96> count = {};
  std::snprintf(count.data(), count.size(), core::Tr("%d pièce(s) sur moi, dont %d portée(s)"),
                state.on_me_total, state.on_me_worn);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(count.data());
  DrawArmoryGroupButton(state, art);
  DrawArmoryDetailButton(state, art);
  DrawArmoryStoreUnwornButton(state, view, art, action);
}

}  // namespace

void RefreshArmoryOnMeOrder(ArmoryWindowState& state, const ArmoryView& view) {
  // ImGui termine toujours le tampon de saisie.
  const std::string_view needle(state.search);
  const ArmoryHeaderSort& header = state.on_me_header;
  if (state.on_me_ready && state.on_me_revision == view.revision && state.on_me_search == needle &&
      state.on_me_order_key == header.key && state.on_me_order_descending == header.descending &&
      state.on_me_group_alike == state.group_alike) {
    return;
  }
  state.on_me_ready = true;
  state.on_me_revision = view.revision;
  state.on_me_search.assign(needle);
  state.on_me_order_key = header.key;
  state.on_me_order_descending = header.descending;
  state.on_me_group_alike = state.group_alike;

  state.on_me_order.clear();
  state.on_me_total = 0;
  state.on_me_worn = 0;
  // LES PIÈCES SUR MOI, PUIS L'ÉQUIPEMENT DU SAC QUI N'EN EST PAS ENCORE : une
  // pièce hors set reprise perd sa ligne au serveur, et ne s'y voit plus que
  // par le sac.
  const std::size_t rows = view.pieces.size() + view.bag_items.size();
  for (std::size_t rank = 0; rank < rows; ++rank) {
    const ArmoryPieceView& piece = ArmoryRowPiece(view, static_cast<int>(rank));
    if (piece.place != ArmoryPlace::kOnMe) {
      continue;
    }
    ++state.on_me_total;
    if (piece.worn) {
      ++state.on_me_worn;
    }
    if (ArmoryPieceMatches(piece, view.sets, needle)) {
      state.on_me_order.push_back(static_cast<int>(rank));
    }
  }
  std::ranges::sort(state.on_me_order, [&view, &header](int left, int right) {
    const ArmoryPieceView& first = ArmoryRowPiece(view, left);
    const ArmoryPieceView& second = ArmoryRowPiece(view, right);
    if (!header.key.has_value()) {
      return ComesBefore(first, second);
    }
    const int order = CompareArmoryPieces(first, second, *header.key, header.descending, view.sets);
    return order != 0 ? order < 0 : ArmoryRowKey(first) < ArmoryRowKey(second);
  });
  state.on_me_counts.clear();
  state.on_me_members.clear();
  if (state.group_alike) {
    FoldArmoryAlike(view, state.on_me_order, state.on_me_counts, state.on_me_members);
  }
}

void DrawArmoryOnMeTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                       float bottom_room, ArmoryWindowAction& action) {
  RefreshArmoryOnMeOrder(state, view);
  const ImGuiStyle& style = ImGui::GetStyle();
  const float count_height = std::max(ImGui::GetFrameHeight(), SkinSmallButtonHeight(art));
  const float below = bottom_room + count_height + 2.0F * style.ItemSpacing.y;
  const float table_height = -below;
  NoteArmoryLeastHeight(state, ArmoryPieceTableLeastHeight(state.pieces_detailed), below);
  // Sans équipement sur moi, la table le dit ; avec, c'est la recherche qui
  // le cache tout.
  const char* const empty_text = state.on_me_total == 0
                                     ? core::Tr("Ce personnage ne tient aucun équipement.")
                                     : core::Tr("Aucune pièce ne répond à ces filtres.");
  DrawArmoryPieceTable(state, view, art,
                       ArmoryPieceTable{.sort = &state.on_me_header,
                                        .id = "##sur_moi",
                                        .order = state.on_me_order,
                                        .counts = state.on_me_counts,
                                        .members = state.on_me_members,
                                        .empty_text = empty_text,
                                        .height = table_height},
                       action);
  DrawCountLine(state, view, art, action);
}

}  // namespace ro::ui
