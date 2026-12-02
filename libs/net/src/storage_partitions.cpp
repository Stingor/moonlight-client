// Les partitions du coffre : les marques des cases, la partition affichée, et
// les deux demandes. Voir l'en-tête pour ce que le serveur garde et ne fait pas.

#include "ro/net/storage_partitions.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "ro/core/byte_reader.h"
#include "ro/core/text.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/world.h"

namespace ro::net {
namespace {

// 🔴 LES MARQUES ET LES FAVORIS SONT CEUX DU COFFRE DE COMPTE (R5). Le même
// contenant porte le coffre de guilde quand il est ouvert : une trame du coffre
// de compte, arrivée alors, marquerait la case de même numéro chez la guilde.
// ⚠ Même texte que `moonclient::kGuildStorageName` : le nom que le serveur
// donne à la liste du coffre de guilde.
[[nodiscard]] bool HoldsGuildStorage(const sim::World& world) {
  return world.storage().name() == "Guild Storage";
}

}  // namespace

FrameOutcome ApplyStoragePartitionsFrame(const Frame& frame, sim::World& world) {
  if (frame.opcode != proto::ZcMoonlightStoragePartitions::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  proto::ZcMoonlightStoragePartitions packet;
  if (!proto::Decode(frame.bytes, packet)) {
    return FrameOutcome::kUndecodable;
  }

  if (HoldsGuildStorage(world)) {
    return FrameOutcome::kIgnored;
  }
  core::ByteReader reader(frame.bytes);
  reader.Seek(kStoragePartitionsFixedSize);

  // 🔴 LE COMPTE EST CRU, MAIS PAS SUR PAROLE : une trame tronquée en
  // annoncerait plus qu'elle n'en porte.
  const std::size_t fits = reader.remaining() / kStoragePartitionsEntrySize;
  const std::size_t count = std::min(static_cast<std::size_t>(packet.count), fits);

  sim::Inventory& storage = world.storage();
  if ((packet.flags & kStoragePartitionsFirst) != 0) {
    storage.ClearPartitions();
  }
  for (std::size_t rank = 0; rank < count; ++rank) {
    const std::uint16_t slot = reader.U16();
    const std::uint8_t partition = reader.U8();
    // ⚠ UNE CASE INCONNUE S'IGNORE : un retrait a pu la vider entre-temps.
    static_cast<void>(storage.SetPartition(slot, partition));
  }
  if (!reader.ok()) {
    return FrameOutcome::kUndecodable;
  }
  storage.SetActivePartition(packet.active);
  return FrameOutcome::kApplied;
}

FrameOutcome ApplyStoragePartitionDefsFrame(const Frame& frame, sim::World& world) {
  if (frame.opcode != proto::ZcMoonlightStoragePartitionDefs::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  proto::ZcMoonlightStoragePartitionDefs packet;
  if (!proto::Decode(frame.bytes, packet)) {
    return FrameOutcome::kUndecodable;
  }

  core::ByteReader reader(frame.bytes);
  reader.Seek(kStoragePartitionDefsFixedSize);
  const std::size_t fits = reader.remaining() / kStoragePartitionDefEntrySize;
  const std::size_t count = std::min(static_cast<std::size_t>(packet.count), fits);

  std::vector<sim::StoragePartitionDef> defs;
  defs.reserve(count);
  const int most = world.session().storage_partition_max;
  for (std::size_t rank = 0; rank < count; ++rank) {
    sim::StoragePartitionDef def;
    def.id = reader.U8();
    def.order = reader.U8();
    def.size = reader.U16();
    def.icon_item_id = reader.U32();
    def.name = core::Utf8FromCp1252(reader.FixedString(kStoragePartitionNameSize));
    // ⚠ LE VRAC (0), UN NUMÉRO HORS PLAGE OU EN DOUBLE NE SONT PAS DES
    // PARTITIONS : deux onglets du même numéro se marcheraient dessus (R5).
    const bool twice = std::ranges::any_of(
        defs, [&](const sim::StoragePartitionDef& seen) { return seen.id == def.id; });
    if (def.id == 0 || (most > 0 && def.id > most) || twice) {
      continue;
    }
    defs.push_back(std::move(def));
  }
  if (!reader.ok()) {
    return FrameOutcome::kUndecodable;
  }
  world.storage().SetPartitionDefs(std::move(defs), packet.result);
  return FrameOutcome::kApplied;
}

core::Result<void> RequestStoragePartitionEdit(Connection& link, const StoragePartitionEdit& edit) {
  proto::CzMoonlightStoragePartitionEdit request;
  request.packetLength =
      static_cast<std::int16_t>(proto::CzMoonlightStoragePartitionEdit::kWireSize);
  request.op = static_cast<std::uint8_t>(edit.op);
  request.id = edit.id;
  request.order = edit.order;
  request.size = edit.size;
  request.icon_item_id = edit.icon_item_id;
  // ⚠ UN OCTET POUR LE ZÉRO FINAL : le serveur coupe à 23.
  std::string wire = core::Cp1252FromUtf8(edit.name);
  if (wire.size() > kStoragePartitionNameSize - 1) {
    wire.resize(kStoragePartitionNameSize - 1);
  }
  request.name = std::move(wire);
  link.Send(proto::Encode(request));
  return {};
}

FrameOutcome ApplyStorageFavoriteFrame(const Frame& frame, sim::World& world) {
  if (frame.opcode != proto::ZcMoonlightStorageFavorite::kOpcode) {
    return FrameOutcome::kUnhandled;
  }
  proto::ZcMoonlightStorageFavorite packet;
  if (!proto::Decode(frame.bytes, packet)) {
    return FrameOutcome::kUndecodable;
  }
  if (HoldsGuildStorage(world)) {
    return FrameOutcome::kIgnored;
  }
  // ⚠ UNE CASE INCONNUE S'IGNORE : la liste n'est peut-être pas encore là.
  static_cast<void>(world.storage().SetFavorite(packet.index, packet.favorite != 0));
  return FrameOutcome::kApplied;
}

core::Result<void> RequestStorageFavorite(Connection& link, std::uint16_t client_slot,
                                          bool favorite) {
  proto::CzMoonlightStorageFavorite request;
  request.packetLength = static_cast<std::int16_t>(proto::CzMoonlightStorageFavorite::kWireSize);
  request.index = client_slot;
  request.favorite = favorite ? 1 : 0;
  link.Send(proto::Encode(request));
  return {};
}

core::Result<void> RequestStorageFavoriteImport(Connection& link,
                                                std::span<const std::uint32_t> item_ids) {
  // ⚠ BORNÉ À CE QU'UNE TRAME PORTE : la longueur tient sur seize bits signés.
  constexpr std::size_t kFixed = proto::CzMoonlightStorageFavoriteImport::kWireSize;
  constexpr std::size_t kMost = (0x7FFF - kFixed) / 4;
  const std::size_t count = std::min(item_ids.size(), kMost);
  const std::size_t length = kFixed + count * 4;
  std::vector<std::uint8_t> bytes;
  bytes.reserve(length);
  const auto put16 = [&bytes](std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
  };
  put16(proto::CzMoonlightStorageFavoriteImport::kOpcode);
  put16(static_cast<std::uint32_t>(length));
  put16(static_cast<std::uint32_t>(count));
  for (std::size_t rank = 0; rank < count; ++rank) {
    put16(item_ids[rank] & 0xFFFF);
    put16(item_ids[rank] >> 16);
  }
  link.Send(bytes);
  return {};
}

core::Result<void> RequestStoragePartition(Connection& link, std::uint8_t partition) {
  proto::CzMoonlightStoragePartitionSelect request;
  // ⚠ LA LONGUEUR S'ÉCRIT : le serveur la LIT, et le générateur la recopie telle
  // quelle. La laisser à zéro ferait rejeter la trame sans un mot.
  request.packetLength =
      static_cast<std::int16_t>(proto::CzMoonlightStoragePartitionSelect::kWireSize);
  request.partition = partition;
  link.Send(proto::Encode(request));
  return {};
}

core::Result<void> RequestMoveToStoragePartition(Connection& link, std::uint16_t client_slot,
                                                 std::uint8_t partition) {
  proto::CzMoonlightStoragePartitionMove request;
  request.packetLength =
      static_cast<std::int16_t>(proto::CzMoonlightStoragePartitionMove::kWireSize);
  request.index = client_slot;
  request.partition = partition;
  link.Send(proto::Encode(request));
  return {};
}

}  // namespace ro::net
