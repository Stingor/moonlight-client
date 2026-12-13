// Le modèle de l'onglet Looks : bilan, paliers, recherche, ordre. Voir
// `ro/ui/armory_look_model.h`.

#include "ro/ui/armory_look_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"

namespace ro::ui {
namespace {

// La place d'une ligne de palier, nom compris.
constexpr std::size_t kTierLabelBytes = 192;

[[nodiscard]] std::size_t SlotRank(ArmoryLookSlot slot) noexcept {
  return static_cast<std::size_t>(slot);
}

// Ce qui sépare deux looks pour le tri : négatif, nul ou positif. Le nom
// départage, comparé tel quel, dans l'ordre des octets, puis l'objet.
[[nodiscard]] int CompareLooks(const ArmoryLookView& left, const ArmoryLookView& right,
                               ArmoryLookSort sort) {
  const auto by = [](auto a, auto b) { return a < b ? -1 : (a > b ? 1 : 0); };
  int order = 0;
  switch (sort) {
    case ArmoryLookSort::kName:
      break;
    case ArmoryLookSort::kSlot:
      order = by(SlotRank(left.slot), SlotRank(right.slot));
      break;
    case ArmoryLookSort::kAcquiredFirst:
      order = by(!left.acquired, !right.acquired);
      break;
  }
  if (order == 0) {
    order = left.name.compare(right.name);
  }
  return order != 0 ? order : by(left.item_id, right.item_id);
}

[[nodiscard]] bool PassesOwnership(const ArmoryLookView& look, ArmoryLookOwnership ownership) {
  switch (ownership) {
    case ArmoryLookOwnership::kAll:
      return true;
    case ArmoryLookOwnership::kAcquired:
      return look.acquired;
    case ArmoryLookOwnership::kMissing:
      return !look.acquired;
  }
  return true;
}

}  // namespace

const char* ArmoryLookSlotLabel(ArmoryLookSlot slot) {
  switch (slot) {
    case ArmoryLookSlot::kHead:
      return core::Tr("Headgear");
    case ArmoryLookSlot::kGarment:
      return core::Tr("Cape");
  }
  return "";
}

const char* ArmoryLookSlotFilterLabel(ArmoryLookSlot slot) {
  switch (slot) {
    case ArmoryLookSlot::kHead:
      return core::Tr("Headgears");
    case ArmoryLookSlot::kGarment:
      return core::Tr("Capes");
  }
  return "";
}

ImU32 ArmoryLookFadeTint(float colour) noexcept {
  constexpr float kChannelFull = 255.0F;
  constexpr ImU32 kChannelMask = 0xFFU;
  const float part = std::clamp(colour, 0.0F, 1.0F);
  const auto mixed = [part](int shift) {
    const auto from = static_cast<float>((kArmoryLookSilhouetteTint >> shift) & kChannelMask);
    return static_cast<ImU32>(std::lround(from + (kChannelFull - from) * part)) << shift;
  };
  return mixed(IM_COL32_R_SHIFT) | mixed(IM_COL32_G_SHIFT) | mixed(IM_COL32_B_SHIFT) |
         mixed(IM_COL32_A_SHIFT);
}

ArmoryLookTally TallyArmoryLooks(std::span<const ArmoryLookView> looks) {
  ArmoryLookTally tally;
  for (const ArmoryLookView& look : looks) {
    const std::size_t rank = SlotRank(look.slot);
    ++tally.total;
    ++tally.slot_total[rank];
    if (look.acquired) {
      ++tally.acquired;
      ++tally.slot_acquired[rank];
    }
  }
  return tally;
}

std::string ArmoryLookTierCountLabel(const ArmoryLookTierView& tier) {
  if (tier.threshold == 1) {
    return core::Tr("1 costume");
  }
  std::array<char, kTierLabelBytes> line = {};
  std::snprintf(line.data(), line.size(), core::Tr("%d costumes"), tier.threshold);
  return line.data();
}

ArmoryTierColumns ArmoryTierColumnsWithin(const ArmoryTierColumns& natural, float gap,
                                          float widest) {
  ArmoryTierColumns columns = natural;
  const float shared = std::max(0.0F, widest - natural.count - 2.0F * gap);
  if (natural.name + natural.reward <= shared) {
    return columns;
  }
  columns.reward =
      std::min(natural.reward, std::max(shared - natural.name, shared * kArmoryTierColumnShare));
  columns.name = std::min(natural.name, shared - columns.reward);
  return columns;
}

std::string ArmoryLookNextTierLabel(const ArmoryLookTierView& next, int acquired) {
  std::array<char, kTierLabelBytes> line = {};
  const int name_bytes = static_cast<int>(next.name.size());
  const int missing = next.threshold - acquired;
  if (next.threshold == 1) {
    std::snprintf(line.data(), line.size(),
                  core::Tr("Prochain palier : %.*s, à 1 costume (encore %d)"), name_bytes,
                  next.name.data(), missing);
  } else {
    std::snprintf(line.data(), line.size(),
                  core::Tr("Prochain palier : %.*s, à %d costumes (encore %d)"), name_bytes,
                  next.name.data(), next.threshold, missing);
  }
  return line.data();
}

std::string ArmoryLookRankLabel(int rank, int total) {
  std::array<char, kTierLabelBytes> line = {};
  std::snprintf(line.data(), line.size(), core::Tr("Collection %d / %d"), rank, total);
  return line.data();
}

std::string ArmoryLookMoreLabel(int more) {
  if (more == 1) {
    return core::Tr("+1 costume");
  }
  std::array<char, kTierLabelBytes> line = {};
  std::snprintf(line.data(), line.size(), core::Tr("+%d costumes"), more);
  return line.data();
}

ArmoryLookTierProgress ArmoryLookTierProgressOf(std::span<const ArmoryLookTierView> tiers,
                                                int acquired) {
  ArmoryLookTierProgress progress;
  for (const ArmoryLookTierView& tier : tiers) {
    if (tier.threshold <= acquired) {
      ++progress.reached;
    } else if (progress.next == nullptr || tier.threshold < progress.next->threshold) {
      progress.next = &tier;
    }
  }
  return progress;
}

bool ArmoryLookMatches(const ArmoryLookView& look, std::string_view needle) {
  return needle.empty() || core::AsciiContainsFolded(look.name, needle);
}

std::vector<std::uint32_t> ArmoryUnlockablePieces(const ArmoryLooksView& view) {
  std::vector<std::uint32_t> pieces;
  for (const ArmoryLookView& look : view.looks) {
    // UNE PIÈCE NE DÉBLOQUE QU'UN LOOK : deux looks ne la nomment pas deux fois.
    if (!look.acquired && look.unlock_piece_no != 0 &&
        std::ranges::find(pieces, look.unlock_piece_no) == pieces.end()) {
      pieces.push_back(look.unlock_piece_no);
    }
  }
  return pieces;
}

void RefreshArmoryLookOrder(ArmoryLooksState& state, const ArmoryLooksView& view,
                            std::string_view search) {
  if (state.order_ready && state.order_revision == view.revision && state.order_search == search &&
      state.order_ownership == state.ownership && state.order_slot == state.slot &&
      state.order_sort == state.sort) {
    return;
  }
  state.order_ready = true;
  state.order_revision = view.revision;
  state.order_search.assign(search);
  state.order_ownership = state.ownership;
  state.order_slot = state.slot;
  state.order_sort = state.sort;

  state.tally = TallyArmoryLooks(view.looks);
  state.ownership_counts.fill(0);
  state.slot_acquired.fill(0);
  state.slot_total.fill(0);
  state.order.clear();
  for (std::size_t rank = 0; rank < view.looks.size(); ++rank) {
    const ArmoryLookView& look = view.looks[rank];
    if (!ArmoryLookMatches(look, search)) {
      continue;
    }
    // LES COMPTES D'UN FILTRE ne regardent pas ce filtre-là : chaque bouton dit
    // ce qu'il montrerait.
    ++state.slot_total[SlotRank(look.slot)];
    if (look.acquired) {
      ++state.slot_acquired[SlotRank(look.slot)];
    }
    if (state.slot.has_value() && look.slot != *state.slot) {
      continue;
    }
    ++state.ownership_counts[static_cast<std::size_t>(ArmoryLookOwnership::kAll)];
    ++state.ownership_counts[static_cast<std::size_t>(
        look.acquired ? ArmoryLookOwnership::kAcquired : ArmoryLookOwnership::kMissing)];
    if (PassesOwnership(look, state.ownership)) {
      state.order.push_back(static_cast<int>(rank));
    }
  }
  const ArmoryLookSort sort = state.sort;
  std::ranges::sort(state.order, [&view, sort](int left, int right) {
    return CompareLooks(view.looks[static_cast<std::size_t>(left)],
                        view.looks[static_cast<std::size_t>(right)], sort) < 0;
  });
}

}  // namespace ro::ui
