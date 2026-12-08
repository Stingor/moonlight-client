// LA COLLECTION DE LOOKS DE L'ARMURERIE sur le fil : sa liste (`ZC 0x0F84`),
// les looks ouverts (`0x0F85`), et sa garde-robe — l'état porté (`0x0F88`) et
// ce que ses trois commandes exigent avant de partir. Voir `ro/net/armory.h`.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "ro/core/byte_reader.h"
#include "ro/net/armory.h"
#include "ro/proto/map_packets.h"
#include "ro/proto/packet_lengths.h"

#include "armory_frames.h"

namespace ro::net {

static_assert(proto::ZcMoonlightArmoryLookEntry::kWireSize == kArmoryLookEntrySize);

namespace {

using armory_frames::DecodePacket;

// Les drapeaux qu'un look connaît ; tout autre bit dit une trame mal lue.
constexpr std::uint8_t kKnownLookFlags =
    sim::kArmoryLookAcquiredFlag | sim::kArmoryLookGarmentFlag | sim::kArmoryLookWearableFlag |
    sim::kArmoryLookTopFlag | sim::kArmoryLookMidFlag | sim::kArmoryLookLowFlag;

}  // namespace

core::Result<sim::ArmoryLookChunk> DecodeArmoryLookList(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryLookList>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->looks.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de looks contredit");
  }
  if (std::size_t{packet->first} + packet->count > packet->total) {
    return core::Fail(core::ErrorCode::kCorruptData, "morceau de looks au-delà du total");
  }
  sim::ArmoryLookChunk chunk{
      .total = packet->total, .acquired = packet->acquired, .first = packet->first};
  chunk.looks.reserve(packet->looks.size());
  for (const proto::ZcMoonlightArmoryLookEntry& entry : packet->looks) {
    if (entry.nameid == 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "look sans objet");
    }
    if ((entry.flags & ~kKnownLookFlags) != 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "drapeau de look inconnu");
    }
    const auto has = [&entry](std::uint8_t flag) { return (entry.flags & flag) != 0; };
    chunk.looks.push_back(sim::ArmoryLook{.item_id = entry.nameid,
                                          .sprite = entry.look,
                                          .acquired = has(sim::kArmoryLookAcquiredFlag),
                                          .garment = has(sim::kArmoryLookGarmentFlag),
                                          .wearable = has(sim::kArmoryLookWearableFlag),
                                          .at_top = has(sim::kArmoryLookTopFlag),
                                          .at_mid = has(sim::kArmoryLookMidFlag),
                                          .at_low = has(sim::kArmoryLookLowFlag)});
  }
  return chunk;
}

core::Result<sim::ArmoryLooksOpened> DecodeArmoryLooksOpened(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryLook>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->nameids.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de looks ouverts contredit");
  }
  if (std::ranges::find(packet->nameids, 0U) != packet->nameids.end()) {
    return core::Fail(core::ErrorCode::kCorruptData, "look ouvert sans objet");
  }
  return sim::ArmoryLooksOpened{.acquired = packet->acquired,
                                .item_ids = std::move(packet->nameids)};
}

bool ArmoryLookWornFramed() noexcept {
  return proto::PacketLength(kArmoryLookWornOpcode).has_value();
}

bool ArmoryIsWardrobeCommand(sim::ArmoryCommand command) noexcept {
  return command == sim::ArmoryCommand::kLookWear || command == sim::ArmoryCommand::kLookRemove ||
         command == sim::ArmoryCommand::kLookUnlock;
}

std::uint32_t ArmoryLooksArg(const sim::SessionSettings& session) noexcept {
  return session.armory_wardrobe_served ? kArmoryLooksWardrobe : 0;
}

core::Result<void> CheckArmoryWardrobeRequest(const sim::SessionSettings& session,
                                              const sim::Armory& armory,
                                              const ArmoryRequest& request) {
  if (!session.armory_wardrobe_served) {
    return core::Fail(core::ErrorCode::kUnsupportedVersion,
                      "le serveur ne sert pas la garde-robe de l'armurerie");
  }
  // LE SERVEUR NE JUGE LE PORT QU'ARMURERIE TENUE : partie avant, la commande
  // reviendrait refusée.
  if (!armory.open()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "la garde-robe attend l'armurerie tenue");
  }
  switch (request.command) {
    case sim::ArmoryCommand::kLookWear:
    case sim::ArmoryCommand::kLookRemove:
      if (!sim::ArmoryLookPlaceKnown(request.arg)) {
        return core::Fail(core::ErrorCode::kInvalidArgument, "place de la garde-robe inconnue");
      }
      return {};
    case sim::ArmoryCommand::kLookUnlock:
      if (request.arg == 0) {
        return core::Fail(core::ErrorCode::kInvalidArgument, "déblocage sans pièce");
      }
      return {};
    default:
      return {};
  }
}

core::Result<std::vector<sim::ArmoryWornPlace>> DecodeArmoryLooksWorn(
    std::span<const std::uint8_t> frame) {
  if (frame.size() < kArmoryLookWornHeadSize) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "état porté tronqué");
  }
  core::ByteReader reader(frame);
  if (reader.U16() != kArmoryLookWornOpcode) {
    return core::Fail(core::ErrorCode::kBadSignature, "état porté d'un autre opcode");
  }
  if (reader.U16() != frame.size()) {
    return core::Fail(core::ErrorCode::kCorruptData, "longueur de l'état porté contredite");
  }
  const std::size_t count = reader.U8();
  if (frame.size() != kArmoryLookWornHeadSize + count * kArmoryLookWornEntrySize) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de places portées contredit");
  }
  std::vector<sim::ArmoryWornPlace> worn;
  worn.reserve(count);
  for (std::size_t rank = 0; rank < count; ++rank) {
    const std::uint8_t place = reader.U8();
    const std::uint32_t look_item_id = reader.U32();
    const std::uint32_t transmog = reader.U32();
    const std::uint8_t flags = reader.U8();
    if (!sim::ArmoryLookPlaceKnown(place)) {
      return core::Fail(core::ErrorCode::kCorruptData, "place portée inconnue");
    }
    // PAR PLACE CROISSANTE, chacune une fois.
    if (!worn.empty() && place <= static_cast<std::uint8_t>(worn.back().place)) {
      return core::Fail(core::ErrorCode::kCorruptData, "places portées hors de leur ordre");
    }
    // 🔴 LE LOOK ET LE TRANSMOG NE SE TIENNENT JAMAIS ENSEMBLE : une place qui
    // porterait les deux dit une trame qu'on ne lit pas comme elle s'écrit.
    if (look_item_id != 0 && transmog != 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "look et transmog à la même place");
    }
    const auto at = static_cast<sim::ArmoryLookPlace>(place);
    if (at == sim::ArmoryLookPlace::kGarment && transmog != 0) {
      return core::Fail(core::ErrorCode::kCorruptData, "transmog à la place cape");
    }
    // UN DRAPEAU INCONNU S'IGNORE : un serveur plus récent peut en ajouter.
    worn.push_back(
        sim::ArmoryWornPlace{.place = at,
                             .look_item_id = look_item_id,
                             .transmog = transmog,
                             .hidden_job = (flags & sim::kArmoryWornHiddenJobFlag) != 0});
  }
  if (!reader.ok()) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "état porté tronqué");
  }
  return worn;
}

}  // namespace ro::net
