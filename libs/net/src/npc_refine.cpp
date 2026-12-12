// L'affinage par PNJ, sur le fil. Voir l'en-tête.

#include "ro/net/npc_refine.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "ro/proto/map_packets.h"

namespace ro::net {
namespace {

// Le refus d'achat qui dit « pas assez de zenys » (`PURCHASE_FAIL_MONEY`).
constexpr std::uint8_t kPurchaseLacksZeny = 1;

[[nodiscard]] std::uint32_t Unsigned(std::int32_t value) noexcept {
  return static_cast<std::uint32_t>(std::max(value, 0));
}

[[nodiscard]] sim::NpcRefineOffer OfferOf(const proto::ZcRefiningMaterialList& packet) {
  sim::NpcRefineOffer offer{
      .client_slot = static_cast<std::uint16_t>(packet.itemIndex),
      .blessing_needed = Unsigned(packet.blacksmithBlessing),
  };
  offer.materials.reserve(packet.req.size());
  for (const proto::ZcRefiningMaterialListSub& entry : packet.req) {
    offer.materials.push_back(sim::NpcRefineMaterial{.item_id = entry.itemId,
                                                     .chance_percent = Unsigned(entry.chance),
                                                     .zeny = std::max(entry.zeny, 0)});
  }
  return offer;
}

// LE RÉSULTAT POSÉ AU SAC : la pièce prend son niveau d'après, et le niveau
// d'avant se lit d'abord, pour être dit.
[[nodiscard]] sim::NpcRefineOutcome Refined(sim::Inventory& bag, sim::NpcRefineResult result,
                                            std::uint16_t slot, std::uint8_t level) {
  sim::NpcRefineOutcome outcome{.result = result, .client_slot = slot, .level_after = level};
  const sim::InventoryItem* item = bag.Find(slot);
  if (item == nullptr) {
    return outcome;
  }
  const sim::InventoryItem kept = *item;
  outcome.item_id = kept.item_id;
  outcome.level_before_known = true;
  outcome.level_before = kept.refine_level;
  static_cast<void>(bag.Reforge(slot, level, kept.grade, kept.damaged, kept.cards, kept.options));
  return outcome;
}

}  // namespace

FrameOutcome ApplyNpcRefineFrame(const Frame& frame, sim::NpcRefine& refine, sim::Inventory& bag) {
  switch (frame.opcode) {
    case proto::ZcOpenRefiningUi::kOpcode:
      refine.TellOpening();
      return FrameOutcome::kApplied;

    case proto::ZcRefiningMaterialList::kOpcode: {
      proto::ZcRefiningMaterialList packet;
      if (!proto::Decode(frame.bytes, packet)) {
        return FrameOutcome::kUndecodable;
      }
      refine.TellOffer(OfferOf(packet));
      return FrameOutcome::kApplied;
    }

    case proto::ZcAckItemrefining::kOpcode: {
      proto::ZcAckItemrefining packet;
      if (!proto::Decode(frame.bytes, packet)) {
        return FrameOutcome::kUndecodable;
      }
      if (packet.result > sim::kMostNpcRefineResult) {
        return FrameOutcome::kIgnored;
      }
      const auto level = static_cast<std::uint8_t>(
          std::min<std::uint16_t>(packet.value, std::numeric_limits<std::uint8_t>::max()));
      refine.TellResult(
          Refined(bag, static_cast<sim::NpcRefineResult>(packet.result), packet.index, level));
      return FrameOutcome::kApplied;
    }

    case proto::ZcPcPurchaseResult::kOpcode: {
      // ⚠ PARTAGÉ AVEC LE TROC ET LE MAGASIN : il n'est à nous que si une
      // demande d'affinage attend sa réponse.
      if (!refine.waiting()) {
        return FrameOutcome::kUnhandled;
      }
      proto::ZcPcPurchaseResult packet;
      if (!proto::Decode(frame.bytes, packet)) {
        return FrameOutcome::kUndecodable;
      }
      if (packet.result != kPurchaseLacksZeny) {
        return FrameOutcome::kUnhandled;
      }
      refine.TellZenyRefused();
      return FrameOutcome::kApplied;
    }

    case proto::ZcNpcackMapmove::kOpcode:
    case proto::ZcNpcackServermove::kOpcode:
      refine.CloseSilently();
      return FrameOutcome::kUnhandled;

    default:
      return FrameOutcome::kUnhandled;
  }
}

void AskNpcRefineOffer(Connection& link, sim::NpcRefine& refine) {
  if (const std::optional<std::uint16_t> slot = refine.TakeSelection(); slot.has_value()) {
    link.Send(
        proto::Encode(proto::CzRefiningSelectItem{.index = static_cast<std::int16_t>(*slot)}));
  }
}

core::Result<void> RequestNpcRefine(Connection& link, sim::NpcRefine& refine,
                                    sim::NpcRefineAttempt attempt, const sim::Inventory& bag,
                                    std::int64_t zeny, bool refineable) {
  if (!sim::CheckNpcRefineRequest(refine, attempt, bag, zeny, refineable).passed()) {
    return core::Fail(core::ErrorCode::kInvalidArgument,
                      "demande d'affinage que le serveur refuserait");
  }
  link.Send(proto::Encode(proto::CzReqRefining{
      .index = static_cast<std::int16_t>(attempt.client_slot),
      .itemId = attempt.material_id,
      .blacksmithBlessing = static_cast<std::int8_t>(attempt.blessing ? 1 : 0)}));
  refine.MarkRequestSent();
  return {};
}

void SayNpcRefineFarewell(Connection& link, sim::NpcRefine& refine) {
  if (refine.TakeFarewell()) {
    link.Send(proto::Encode(proto::CzCloseRefiningUi{}));
  }
}

}  // namespace ro::net
