// Le modèle de l'onglet Looks : bilan, paliers, recherche, ordre. Voir
// `ro/ui/armory_look_model.h`.

#include "ro/ui/armory_look_model.h"

#include <algorithm>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"

namespace ro::ui {
namespace {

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
      return core::Tr("Coiffe");
    case ArmoryLookSlot::kGarment:
      return core::Tr("Cape");
  }
  return "";
}

const char* ArmoryLookSlotFilterLabel(ArmoryLookSlot slot) {
  switch (slot) {
    case ArmoryLookSlot::kHead:
      return core::Tr("Coiffes");
    case ArmoryLookSlot::kGarment:
      return core::Tr("Capes");
  }
  return "";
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
