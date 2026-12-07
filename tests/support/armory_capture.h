#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "ro/core/byte_reader.h"
#include "ro/core/error.h"
#include "ro/net/armory.h"
#include "ro/net/world_update.h"
#include "ro/proto/frame_reader.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"

#include "support/wire_bytes.h"

namespace ro::test_support {

// UNE CAPTURE DE SESSION, rejouée dans l'armurerie sans fenêtre ni socket.
//
// Une capture est une suite de SEGMENTS, chacun dans un sens, à un instant, tels
// que le réseau les a portés : un segment ne coïncide pas avec une trame, et le
// découpage se refait ici comme le client le fait. Sur le disque :
//
//   [sens:1][at_ms:4][taille:4][octets…]   répété jusqu'à la fin
//
// sens 0 : du client vers le serveur ; 1 : du serveur vers le client.
//
// Les trames du serveur passent par `ApplyArmoryFrame`, les autres opcodes
// aussi (ils lui sont étrangers et le disent). Les commandes `CZ 0x0F7A` du
// client s'inscrivent en vol, comme `RequestArmory` les inscrit : l'étoile
// par sa pièce, que porte la disposition de 13 octets.

enum class CaptureDirection : std::uint8_t { kToServer = 0, kToClient = 1 };

struct CaptureSegment {
  CaptureDirection direction = CaptureDirection::kToClient;
  std::uint32_t at_ms = 0;
  std::vector<std::uint8_t> bytes;
};

inline constexpr std::size_t kCaptureSegmentHeadSize = 9;

inline std::vector<std::uint8_t> SerializeCapture(std::span<const CaptureSegment> segments) {
  std::vector<std::uint8_t> out;
  for (const CaptureSegment& segment : segments) {
    out.push_back(static_cast<std::uint8_t>(segment.direction));
    PutU32(out, segment.at_ms);
    PutU32(out, static_cast<std::uint32_t>(segment.bytes.size()));
    out.insert(out.end(), segment.bytes.begin(), segment.bytes.end());
  }
  return out;
}

inline core::Result<std::vector<CaptureSegment>> ParseCapture(std::span<const std::uint8_t> file) {
  std::vector<CaptureSegment> segments;
  core::ByteReader reader(file);
  while (reader.remaining() > 0) {
    if (reader.remaining() < kCaptureSegmentHeadSize) {
      return core::Fail(core::ErrorCode::kUnexpectedEnd, "en-tête de segment tronqué");
    }
    CaptureSegment segment;
    const std::uint8_t direction = reader.U8();
    if (direction > static_cast<std::uint8_t>(CaptureDirection::kToClient)) {
      return core::Fail(core::ErrorCode::kCorruptData, "sens de segment inconnu");
    }
    segment.direction = static_cast<CaptureDirection>(direction);
    segment.at_ms = reader.U32();
    const std::uint32_t size = reader.U32();
    if (reader.remaining() < size) {
      return core::Fail(core::ErrorCode::kUnexpectedEnd, "segment tronqué");
    }
    const std::size_t at = file.size() - reader.remaining();
    segment.bytes.assign(file.begin() + static_cast<std::ptrdiff_t>(at),
                         file.begin() + static_cast<std::ptrdiff_t>(at + size));
    reader.Skip(size);
    segments.push_back(std::move(segment));
  }
  return segments;
}

// Ce que le rejeu a vu passer.
struct ArmoryReplayTally {
  int applied = 0;
  int ignored = 0;
  int foreign = 0;
  int commands = 0;
};

// Les deux flux d'une session, découpés chacun de son côté.
class ArmoryReplay {
 public:
  explicit ArmoryReplay(sim::Armory& armory) : armory_(armory) {}

  // Rejoue des segments, à la suite de ceux déjà rejoués. Une trame que le
  // décodeur refuse, ou un flux que le lecteur ne sait plus découper, arrête le
  // rejeu : un état d'après ne prouverait plus rien.
  core::Result<void> Play(std::span<const CaptureSegment> segments) {
    for (const CaptureSegment& segment : segments) {
      const bool to_client = segment.direction == CaptureDirection::kToClient;
      proto::FrameReader& reader = to_client ? from_server_ : from_client_;
      reader.Append(segment.bytes);
      for (;;) {
        proto::FrameReader::Taken taken = reader.Take();
        if (taken.status == proto::FrameStatus::kIncomplete) {
          break;
        }
        if (taken.status != proto::FrameStatus::kComplete) {
          return core::Fail(core::ErrorCode::kCorruptData, "flux de capture indécoupable");
        }
        const net::Frame frame{taken.opcode, std::move(taken.frame)};
        auto played = to_client ? FromServer(frame) : FromClient(frame, segment.at_ms);
        if (!played) {
          return played;
        }
      }
    }
    return {};
  }

  [[nodiscard]] const ArmoryReplayTally& tally() const noexcept { return tally_; }

 private:
  core::Result<void> FromServer(const net::Frame& frame) {
    switch (net::ApplyArmoryFrame(frame, armory_)) {
      case net::FrameOutcome::kApplied:
        ++tally_.applied;
        return {};
      case net::FrameOutcome::kIgnored:
        ++tally_.ignored;
        return {};
      case net::FrameOutcome::kUnhandled:
        ++tally_.foreign;
        return {};
      case net::FrameOutcome::kUndecodable:
        break;
    }
    return core::Fail(core::ErrorCode::kCorruptData, "trame d'armurerie refusée au rejeu");
  }

  core::Result<void> FromClient(const net::Frame& frame, std::uint32_t at_ms) {
    if (frame.opcode != proto::CzMoonlightArmoryCmd::kOpcode) {
      return {};
    }
    proto::CzMoonlightArmoryCmd command;
    if (!proto::Decode(frame.bytes, command)) {
      return core::Fail(core::ErrorCode::kCorruptData, "commande d'armurerie illisible");
    }
    ++tally_.commands;
    const auto verb = static_cast<sim::ArmoryCommand>(command.cmd);
    std::uint32_t piece_no = 0;
    if (frame.bytes.size() == proto::CzMoonlightArmoryCmdPiece::kWireSize) {
      proto::CzMoonlightArmoryCmdPiece placed;
      if (!proto::Decode(frame.bytes, placed)) {
        return core::Fail(core::ErrorCode::kCorruptData, "commande d'armurerie illisible");
      }
      piece_no = placed.piece_no;
    }
    if (verb == sim::ArmoryCommand::kClose) {
      armory_.Close();
    } else {
      armory_.NoteSent(verb, sim::ArmoryOrderKey(verb, command.arg, piece_no), at_ms);
    }
    // LA PAGE DU JOURNAL DEMANDÉE, de sa taille et avant son curseur, comme
    // `RequestArmory` l'inscrit.
    if (verb == sim::ArmoryCommand::kLog) {
      proto::CzMoonlightArmoryCmdLog asked;
      if (frame.bytes.size() != proto::CzMoonlightArmoryCmdLog::kWireSize ||
          !proto::Decode(frame.bytes, asked)) {
        return core::Fail(core::ErrorCode::kCorruptData, "demande de journal illisible");
      }
      armory_.NoteLogAsked(asked.before, command.arg);
    }
    return {};
  }

  sim::Armory& armory_;
  proto::FrameReader from_server_;
  proto::FrameReader from_client_;
  ArmoryReplayTally tally_;
};

}  // namespace ro::test_support
