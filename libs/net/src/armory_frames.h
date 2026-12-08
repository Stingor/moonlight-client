#pragma once

// CE QUE LES TRAMES DE L'ARMURERIE ONT EN COMMUN : l'en-tête qui se vérifie, et
// le décodage par la structure engendrée. Partagé par les fichiers de
// l'armurerie sur le fil.

#include <cstddef>
#include <cstdint>
#include <span>

#include "ro/core/byte_reader.h"
#include "ro/core/error.h"
#include "ro/proto/map_packets.h"

namespace ro::net::armory_frames {

// [op:2][len:2] : ce que toutes les trames de l'armurerie ont en tête.
inline constexpr std::size_t kHeadSize = 4;

// L'opcode attendu, et une longueur écrite égale à celle de la trame.
[[nodiscard]] inline core::Result<void> CheckHead(std::span<const std::uint8_t> frame,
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

}  // namespace ro::net::armory_frames
