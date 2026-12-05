// L'armurerie sur le fil. Voir l'en-tête pour la forme des trames.

#include "ro/net/armory.h"

#include <utility>

#include "ro/core/byte_reader.h"
#include "ro/core/text.h"
#include "ro/proto/map_packets.h"

#include "equip_item.h"

namespace ro::net {

static_assert(proto::ZcMoonlightArmoryEntry::kWireSize == kArmoryEntrySize);
static_assert(proto::ZcMoonlightArmoryListStartHolder::kWireSize == kArmoryHolderNameSize);

namespace {

// [op:2][len:2] : ce que toutes les trames de l'armurerie ont en tête.
constexpr std::size_t kHeadSize = 4;

constexpr auto kLastWhere = static_cast<std::uint8_t>(sim::ArmoryWhere::kAway);
constexpr auto kLastCommand = static_cast<std::uint8_t>(sim::ArmoryCommand::kDepositUnworn);

// L'opcode attendu, et une longueur écrite égale à celle de la trame.
[[nodiscard]] core::Result<void> CheckHead(std::span<const std::uint8_t> frame,
                                           std::uint16_t opcode) {
  if (frame.size() < kHeadSize) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "en-tête d'armurerie tronqué");
  }
  core::ByteReader reader(frame);
  if (reader.U16() != opcode) {
    return core::Fail(core::ErrorCode::kBadSignature, "trame d'armurerie d'un autre opcode");
  }
  if (reader.U16() != frame.size()) {
    return core::Fail(core::ErrorCode::kCorruptData, "longueur d'armurerie contredite");
  }
  return {};
}

// Décode par la structure engendrée, après l'en-tête.
template <typename Packet>
[[nodiscard]] core::Result<Packet> DecodePacket(std::span<const std::uint8_t> frame) {
  if (auto head = CheckHead(frame, Packet::kOpcode); !head) {
    return std::unexpected(head.error());
  }
  Packet packet;
  if (!proto::Decode(frame, packet)) {
    return core::Fail(core::ErrorCode::kUnexpectedEnd, "trame d'armurerie tronquée");
  }
  return packet;
}

[[nodiscard]] core::Result<sim::ArmoryPiece> PieceFromEntry(
    const proto::ZcMoonlightArmoryEntry& entry, std::size_t holder_count) {
  if (entry.piece_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "pièce d'armurerie sans numéro");
  }
  if (entry.where > kLastWhere) {
    return core::Fail(core::ErrorCode::kCorruptData, "endroit de pièce inconnu");
  }
  if (entry.holder > holder_count) {
    return core::Fail(core::ErrorCode::kCorruptData, "porteur hors de la table des noms");
  }
  sim::ArmoryPiece piece;
  piece.piece_no = entry.piece_no;
  piece.where = static_cast<sim::ArmoryWhere>(entry.where);
  piece.holder_rank = piece.where == sim::ArmoryWhere::kAway ? entry.holder : 0;
  piece.wearable_here = (entry.flags & kArmoryWearableFlag) != 0;
  piece.item = ItemFromEquip(entry.item);
  return piece;
}

[[nodiscard]] core::Result<void> SendCommand(Connection& link, sim::Armory& armory,
                                             sim::ArmoryCommand command, std::uint32_t arg,
                                             std::uint32_t now_ms) {
  proto::CzMoonlightArmoryCmd request;
  request.cmd = static_cast<std::uint8_t>(command);
  request.arg = arg;
  const std::vector<std::uint8_t> bytes = proto::Encode(request);
  if (bytes.empty()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie non encodable");
  }
  link.Send(bytes);
  armory.NoteSent(command, arg, now_ms);
  return {};
}

}  // namespace

core::Result<ArmoryListStart> DecodeArmoryListStart(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryListStart>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->holders.size() != packet->holder_count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre de porteurs contredit");
  }
  ArmoryListStart start;
  start.total = packet->total;
  start.max_pieces = packet->max_pieces;
  start.holder_names.reserve(packet->holders.size());
  for (const proto::ZcMoonlightArmoryListStartHolder& holder : packet->holders) {
    // Un nom de personnage vient du JEU, donc de sa page de codes.
    start.holder_names.push_back(core::Utf8FromCp1252(holder.name));
  }
  return start;
}

core::Result<std::vector<sim::ArmoryPiece>> DecodeArmoryList(std::span<const std::uint8_t> frame,
                                                             std::size_t holder_count) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryList>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->entries.size() != packet->count) {
    return core::Fail(core::ErrorCode::kCorruptData, "nombre d'entrées contredit");
  }
  std::vector<sim::ArmoryPiece> pieces;
  pieces.reserve(packet->entries.size());
  for (const proto::ZcMoonlightArmoryEntry& entry : packet->entries) {
    auto piece = PieceFromEntry(entry, holder_count);
    if (!piece) {
      return std::unexpected(piece.error());
    }
    pieces.push_back(std::move(*piece));
  }
  return pieces;
}

core::Result<std::uint16_t> DecodeArmoryListEnd(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryListEnd>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return packet->total;
}

core::Result<sim::ArmoryPiece> DecodeArmoryPiece(std::span<const std::uint8_t> frame,
                                                 std::size_t holder_count) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryPiece>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return PieceFromEntry(packet->entry, holder_count);
}

core::Result<std::uint32_t> DecodeArmoryPieceGone(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryPieceGone>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  if (packet->piece_no == 0) {
    return core::Fail(core::ErrorCode::kCorruptData, "pièce partie sans numéro");
  }
  return packet->piece_no;
}

core::Result<sim::ArmoryVerdict> DecodeArmoryVerdict(std::span<const std::uint8_t> frame) {
  auto packet = DecodePacket<proto::ZcMoonlightArmoryVerdict>(frame);
  if (!packet) {
    return std::unexpected(packet.error());
  }
  return sim::ArmoryVerdict{
      .command = static_cast<sim::ArmoryCommand>(packet->cmd),
      .result = static_cast<sim::ArmoryResult>(packet->result),
      .arg = packet->arg,
      .piece_no = packet->piece_no,
      .count = packet->count,
      .remaining = packet->remaining,
  };
}

FrameOutcome ApplyArmoryFrame(const Frame& frame, sim::Armory& armory) {
  const std::size_t holder_count = armory.holder_names().size();
  switch (frame.opcode) {
    case proto::ZcMoonlightArmoryListStart::kOpcode: {
      auto start = DecodeArmoryListStart(frame.bytes);
      if (!start) {
        return FrameOutcome::kUndecodable;
      }
      armory.BeginList(start->total, start->max_pieces, std::move(start->holder_names));
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryList::kOpcode: {
      auto pieces = DecodeArmoryList(frame.bytes, holder_count);
      if (!pieces) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.receiving()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceiveListChunk(*pieces);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryListEnd::kOpcode: {
      auto total = DecodeArmoryListEnd(frame.bytes);
      if (!total) {
        return FrameOutcome::kUndecodable;
      }
      armory.EndList(*total);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryPiece::kOpcode: {
      auto piece = DecodeArmoryPiece(frame.bytes, holder_count);
      if (!piece) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceivePiece(*piece);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryPieceGone::kOpcode: {
      auto piece_no = DecodeArmoryPieceGone(frame.bytes);
      if (!piece_no) {
        return FrameOutcome::kUndecodable;
      }
      if (!armory.open()) {
        return FrameOutcome::kIgnored;
      }
      armory.ReceivePieceGone(*piece_no);
      return FrameOutcome::kApplied;
    }
    case proto::ZcMoonlightArmoryVerdict::kOpcode: {
      auto verdict = DecodeArmoryVerdict(frame.bytes);
      if (!verdict) {
        return FrameOutcome::kUndecodable;
      }
      armory.ReceiveVerdict(*verdict);
      return FrameOutcome::kApplied;
    }
    default:
      return FrameOutcome::kUnhandled;
  }
}

core::Result<void> RequestArmory(Connection& link, const sim::SessionSettings& session,
                                 sim::Armory& armory, sim::ArmoryCommand command, std::uint32_t arg,
                                 std::uint32_t now_ms) {
  if (session.armory_protocol < kArmoryProtocolPieces) {
    return core::Fail(core::ErrorCode::kUnsupportedVersion, "le serveur ne sert pas l'armurerie");
  }
  if (static_cast<std::uint8_t>(command) > kLastCommand) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie inconnue");
  }
  // L'ouverture, la fermeture et le lot n'ont pas d'argument : le serveur
  // l'ignore et le rend tel quel, et zéro est ce qui retrouve la commande.
  const bool takes_arg = command == sim::ArmoryCommand::kDeposit ||
                         command == sim::ArmoryCommand::kDepositPiece ||
                         command == sim::ArmoryCommand::kWithdraw;
  const std::uint32_t sent_arg = takes_arg ? arg : 0;

  if (command == sim::ArmoryCommand::kClose) {
    auto sent = SendCommand(link, armory, command, sent_arg, now_ms);
    if (sent) {
      armory.Close();
    }
    return sent;
  }
  if (command == sim::ArmoryCommand::kDepositUnworn && armory.unworn_running()) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "le rangement par lots court déjà");
  }
  if (armory.InFlight(command, sent_arg)) {
    return core::Fail(core::ErrorCode::kInvalidArgument, "commande d'armurerie déjà en vol");
  }
  return SendCommand(link, armory, command, sent_arg, now_ms);
}

core::Result<bool> PumpArmoryUnworn(Connection& link, const sim::SessionSettings& session,
                                    sim::Armory& armory, std::uint32_t now_ms) {
  if (!armory.UnwornBatchDue(now_ms)) {
    return false;
  }
  if (session.armory_protocol < kArmoryProtocolPieces) {
    armory.StopUnworn();
    return core::Fail(core::ErrorCode::kUnsupportedVersion, "le serveur ne sert pas l'armurerie");
  }
  if (auto sent = SendCommand(link, armory, sim::ArmoryCommand::kDepositUnworn, 0, now_ms); !sent) {
    armory.StopUnworn();
    return std::unexpected(sent.error());
  }
  return true;
}

}  // namespace ro::net
