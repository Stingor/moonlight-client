#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

#include "armory_parts.h"
#include "item_grid.h"

namespace ro::ui {

std::vector<std::uint32_t> ArmoryGroupEntries(const ArmoryView& view, std::span<const int> members,
                                              bool take) {
  std::vector<std::uint32_t> entries;
  entries.reserve(members.size());
  for (const int rank : members) {
    const ArmoryPieceView& piece = ArmoryRowPiece(view, rank);
    if (piece.pending || piece.lost) {
      continue;
    }
    if (take && piece.place == ArmoryPlace::kStored && piece.piece_no != 0) {
      entries.push_back(piece.piece_no);
    } else if (!take && piece.place == ArmoryPlace::kOnMe && piece.bag_slot != 0 &&
               ArmoryBagItemBar(piece) == ArmoryPlaceBar::kNone) {
      entries.push_back(piece.bag_slot);
    }
  }
  return entries;
}

bool AskArmoryGroup(ArmoryWindowState& state, bool take, std::vector<std::uint32_t> entries) {
  if (entries.size() < 2) {
    return false;
  }
  state.group_entries = std::move(entries);
  state.group_take = take;
  state.group_amount = static_cast<int>(state.group_entries.size());
  return true;
}

ArmoryWindowAction ArmoryGroupAnswer(const ArmoryWindowState& state, int amount) {
  ArmoryWindowAction action;
  if (state.group_entries.empty()) {
    return action;
  }
  const auto chosen =
      static_cast<std::size_t>(std::clamp(amount, 1, static_cast<int>(state.group_entries.size())));
  action.verb = state.group_take ? ArmoryVerb::kWithdrawMany : ArmoryVerb::kDepositMany;
  action.entries.assign(state.group_entries.begin(),
                        state.group_entries.begin() + static_cast<std::ptrdiff_t>(chosen));
  return action;
}

void DrawArmoryGroupPrompt(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                           ArmoryWindowAction& action) {
  if (state.group_entries.empty()) {
    return;
  }
  // LES GESTES SE FERMENT pendant la question : elle se retire, rien ne part.
  if (ArmoryGesturesShut(view)) {
    state.group_entries.clear();
    return;
  }
  const AmountAnswer given =
      DrawCountPrompt(state.group_amount, static_cast<int>(state.group_entries.size()),
                      state.group_take ? core::Tr("Prendre") : core::Tr("Ranger"), art);
  if (given.chosen) {
    ArmoryWindowAction answer = ArmoryGroupAnswer(state, given.amount);
    action.verb = answer.verb;
    action.entries = std::move(answer.entries);
  }
  if (given.closed) {
    state.group_entries.clear();
  }
}

}  // namespace ro::ui
