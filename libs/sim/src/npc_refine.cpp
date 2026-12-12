// L'affinage par PNJ. Voir l'en-tête pour les refus muets.

#include "ro/sim/npc_refine.h"

#include <algorithm>
#include <array>
#include <utility>

#include "ro/sim/inventory.h"
#include "ro/sim/item_reform.h"

namespace ro::sim {
namespace {

// LA RÈGLE DES MINERAIS, telle que le client l'annonce : ce qu'un échec coûte
// sans bénédiction. Les minerais renforcés et HD ne cassent pas, Carnium et
// Bradium du commerce font l'un ou l'autre selon le niveau.
struct MaterialRisk {
  std::uint32_t item_id;
  RefineFailureRisk risk;
};
constexpr std::array kMaterialRisks{
    MaterialRisk{984, RefineFailureRisk::kVanishes},               // Oridecon
    MaterialRisk{985, RefineFailureRisk::kVanishes},               // Elunium
    MaterialRisk{1010, RefineFailureRisk::kVanishes},              // Phracon
    MaterialRisk{1011, RefineFailureRisk::kVanishes},              // Emveretarcon
    MaterialRisk{7619, RefineFailureRisk::kVanishes},              // Enriched Elunium
    MaterialRisk{7620, RefineFailureRisk::kVanishes},              // Enriched Oridecon
    MaterialRisk{1000335, RefineFailureRisk::kVanishes},           // HD Ethernium
    MaterialRisk{1000336, RefineFailureRisk::kVanishes},           // HD Etherdeocon
    MaterialRisk{1000368, RefineFailureRisk::kVanishes},           // Etel Bradium
    MaterialRisk{1000369, RefineFailureRisk::kVanishes},           // HD Etel Bradium
    MaterialRisk{1000370, RefineFailureRisk::kVanishes},           // Etel Carnium
    MaterialRisk{1000371, RefineFailureRisk::kVanishes},           // HD Etel Carnium
    MaterialRisk{6223, RefineFailureRisk::kVanishesOrDowngrades},  // Carnium
    MaterialRisk{6224, RefineFailureRisk::kVanishesOrDowngrades},  // Bradium
    MaterialRisk{6225, RefineFailureRisk::kDowngrades},            // HD Carnium
    MaterialRisk{6226, RefineFailureRisk::kDowngrades},            // HD Bradium
    MaterialRisk{6240, RefineFailureRisk::kDowngrades},            // HD Oridecon
    MaterialRisk{6241, RefineFailureRisk::kDowngrades},            // HD Elunium
    MaterialRisk{6327, RefineFailureRisk::kDowngrades},            // HD Bradium (lié)
    MaterialRisk{6906, RefineFailureRisk::kDowngrades},            // HD Carnium (lié)
    MaterialRisk{6910, RefineFailureRisk::kDowngrades},            // HD Oridecon (lié)
    MaterialRisk{6911, RefineFailureRisk::kDowngrades},            // HD Elunium (lié)
    MaterialRisk{1000331, RefineFailureRisk::kDowngrades},         // Ethernium
    MaterialRisk{1000332, RefineFailureRisk::kDowngrades},         // Etherdeocon
    MaterialRisk{1000333, RefineFailureRisk::kDowngrades},         // Enriched Ethernium
    MaterialRisk{1000334, RefineFailureRisk::kDowngrades},         // Enriched Etherdeocon
};

}  // namespace

const NpcRefineMaterial* NpcRefineOffer::Find(std::uint32_t item_id) const noexcept {
  const auto found = std::ranges::find(materials, item_id, &NpcRefineMaterial::item_id);
  return found == materials.end() ? nullptr : &*found;
}

RefineFailureRisk RefineFailureRiskOf(std::uint32_t material_id) noexcept {
  const auto found = std::ranges::find(kMaterialRisks, material_id, &MaterialRisk::item_id);
  return found == kMaterialRisks.end() ? RefineFailureRisk::kUnknown : found->risk;
}

NpcRefineRefusal JudgeRefinePiece(const InventoryItem& item, bool refineable) {
  if ((item.type != kRefineArmorType && item.type != kRefineWeaponType) || item.wearable_at == 0) {
    return NpcRefineRefusal::kNotEquipment;
  }
  if (item.equipped()) {
    return NpcRefineRefusal::kWorn;
  }
  if (!item.identified) {
    return NpcRefineRefusal::kUnidentified;
  }
  if (item.damaged) {
    return NpcRefineRefusal::kDamaged;
  }
  if (!refineable) {
    return NpcRefineRefusal::kNotRefinable;
  }
  if (item.refine_level >= kRefineCap) {
    return NpcRefineRefusal::kAtCap;
  }
  return NpcRefineRefusal::kNone;
}

void NpcRefine::Reset() noexcept {
  chosen_.reset();
  offer_.reset();
  selection_due_ = false;
  ++choice_seq_;
  waiting_ = false;
}

void NpcRefine::TellOpening() {
  // L'ouverture prouve que le serveur a réarmé : une fermeture encore due le
  // refermerait.
  farewell_due_ = false;
  open_ = true;
  ++opening_seq_;
  Reset();
}

bool NpcRefine::Choose(std::uint16_t client_slot) {
  if (!open_ || waiting_) {
    return false;
  }
  chosen_ = client_slot;
  offer_.reset();
  selection_due_ = true;
  ++choice_seq_;
  return true;
}

void NpcRefine::Forget() noexcept {
  if (chosen_.has_value()) {
    chosen_.reset();
    offer_.reset();
    selection_due_ = false;
    ++choice_seq_;
  }
}

std::optional<std::uint16_t> NpcRefine::TakeSelection() noexcept {
  if (!std::exchange(selection_due_, false) || !open_) {
    return std::nullopt;
  }
  return chosen_;
}

void NpcRefine::TellOffer(NpcRefineOffer offer) {
  if (!open_ || chosen_ != offer.client_slot) {
    return;
  }
  offer_ = std::move(offer);
  ++choice_seq_;
}

void NpcRefine::ReleaseWait() noexcept {
  if (!waiting_) {
    return;
  }
  waiting_ = false;
  offer_.reset();
  selection_due_ = open_ && chosen_.has_value();
  ++choice_seq_;
}

void NpcRefine::TellZenyRefused() noexcept {
  ReleaseWait();
  ++zeny_refused_seq_;
}

void NpcRefine::TellResult(const NpcRefineOutcome& outcome) {
  outcome_ = outcome;
  ++result_seq_;
  if (chosen_ == outcome.client_slot) {
    waiting_ = false;
    offer_.reset();
    ++choice_seq_;
  }
}

void NpcRefine::Close() {
  if (!open_) {
    return;
  }
  farewell_due_ = true;
  open_ = false;
  Reset();
}

void NpcRefine::CloseSilently() noexcept {
  open_ = false;
  farewell_due_ = false;
  Reset();
}

bool NpcRefine::TakeFarewell() noexcept { return std::exchange(farewell_due_, false); }

NpcRefineCheck CheckNpcRefineRequest(const NpcRefine& refine, NpcRefineAttempt attempt,
                                     const Inventory& inventory, std::int64_t zeny,
                                     bool refineable) {
  if (!refine.open()) {
    return {.refusal = NpcRefineRefusal::kNotOpen};
  }
  if (refine.waiting()) {
    return {.refusal = NpcRefineRefusal::kWaiting};
  }
  if (!refine.chosen_slot().has_value()) {
    return {.refusal = NpcRefineRefusal::kNothingChosen};
  }
  if (*refine.chosen_slot() != attempt.client_slot) {
    return {.refusal = NpcRefineRefusal::kChoiceChanged};
  }
  const InventoryItem* item = inventory.Find(*refine.chosen_slot());
  if (item == nullptr) {
    return {.refusal = NpcRefineRefusal::kPieceGone};
  }
  if (const NpcRefineRefusal refusal = JudgeRefinePiece(*item, refineable);
      refusal != NpcRefineRefusal::kNone) {
    return {.refusal = refusal};
  }
  const std::optional<NpcRefineOffer>& offer = refine.offer();
  if (!offer.has_value()) {
    return {.refusal = NpcRefineRefusal::kAwaitingOffer};
  }
  if (offer->materials.empty()) {
    return {.refusal = NpcRefineRefusal::kNoMaterial};
  }
  if (attempt.material_id == 0) {
    return {.refusal = NpcRefineRefusal::kNothingSelected};
  }
  const NpcRefineMaterial* material = offer->Find(attempt.material_id);
  if (material == nullptr) {
    return {.refusal = NpcRefineRefusal::kNoSuchMaterial, .item_id = attempt.material_id};
  }
  if (CountedMaterial(inventory, material->item_id) == 0) {
    return {.refusal = NpcRefineRefusal::kMissingMaterial, .item_id = material->item_id};
  }
  if (attempt.blessing) {
    if (offer->blessing_needed == 0) {
      return {.refusal = NpcRefineRefusal::kBlessingUnused, .item_id = kBlacksmithBlessingId};
    }
    if (CountedMaterial(inventory, kBlacksmithBlessingId) < offer->blessing_needed) {
      return {.refusal = NpcRefineRefusal::kMissingBlessing, .item_id = kBlacksmithBlessingId};
    }
  }
  if (zeny < material->zeny) {
    return {.refusal = NpcRefineRefusal::kNotEnoughZeny};
  }
  return {};
}

}  // namespace ro::sim
