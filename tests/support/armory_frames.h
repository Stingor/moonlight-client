#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/proto/map_packets.h"

#include "support/wire_bytes.h"

namespace ro::test_support {

// LES TRAMES DE L'ARMURERIE, ÉCRITES OCTET PAR OCTET d'après les dispositions
// du plan (`docs/armurerie/plan.md`, « Les paquets des pièces ») et non par
// l'encodeur engendré : un essai qui encoderait avec le code qu'il éprouve ne
// verrait pas une structure engendrée de travers.

inline constexpr std::size_t kArmoryNameBytes = 24;
inline constexpr std::size_t kArmoryOptionSlots = 5;
inline constexpr std::size_t kArmoryCardSlots = 4;
inline constexpr std::uint8_t kArmoryIdentified = 0x01;

// UNE ENTRÉE, les champs qu'un essai fait varier.
struct ArmoryEntrySpec {
  std::uint32_t piece_no = 0;
  std::uint8_t where = 0;
  std::uint8_t holder = 0;
  std::uint8_t flags = 0;
  std::uint16_t bag_slot = 0;
  std::uint32_t item_id = 0;
  std::uint8_t type = 0;
  std::uint32_t location = 0;
  std::uint32_t worn = 0;
  std::uint32_t first_card = 0;
  std::uint8_t refine = 0;
};

// La longueur, écrite une fois la trame entière.
inline std::vector<std::uint8_t> Sealed(std::vector<std::uint8_t> bytes) {
  bytes[2] = static_cast<std::uint8_t>(bytes.size() & 0xFFU);
  bytes[3] = static_cast<std::uint8_t>(bytes.size() >> 8U);
  return bytes;
}

inline std::vector<std::uint8_t> Opened(std::uint16_t opcode) {
  std::vector<std::uint8_t> bytes;
  PutU16(bytes, opcode);
  PutU16(bytes, 0);
  return bytes;
}

// [piece_no:4][where:1][holder:1][flags:1] puis EQUIPITEM_INFO (68).
inline void PutArmoryEntry(std::vector<std::uint8_t>& bytes, const ArmoryEntrySpec& spec) {
  PutU32(bytes, spec.piece_no);
  bytes.push_back(spec.where);
  bytes.push_back(spec.holder);
  bytes.push_back(spec.flags);
  // EQUIPITEM_INFO : index, ITID, type, location, WearState.
  PutU16(bytes, spec.bag_slot);
  PutU32(bytes, spec.item_id);
  bytes.push_back(spec.type);
  PutU32(bytes, spec.location);
  PutU32(bytes, spec.worn);
  // Les cartes.
  PutU32(bytes, spec.first_card);
  for (std::size_t rank = 1; rank < kArmoryCardSlots; ++rank) {
    PutU32(bytes, 0);
  }
  // HireExpireDate, bindOnEquipType, wItemSpriteNumber, option_count.
  PutU32(bytes, 0);
  PutU16(bytes, 0);
  PutU16(bytes, 0);
  bytes.push_back(0);
  // Les options : [index:2][value:2][param:1].
  for (std::size_t rank = 0; rank < kArmoryOptionSlots; ++rank) {
    PutU16(bytes, 0);
    PutU16(bytes, 0);
    bytes.push_back(0);
  }
  bytes.push_back(spec.refine);
  bytes.push_back(0);  // grade
  bytes.push_back(kArmoryIdentified);
}

// `announced` : le nombre écrit dans l'en-tête, s'il doit mentir.
inline std::vector<std::uint8_t> ArmoryListStartFrame(std::uint16_t total, std::uint16_t max_pieces,
                                                      const std::vector<std::string>& names,
                                                      int announced = -1) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryListStart::kOpcode);
  PutU16(bytes, total);
  PutU16(bytes, max_pieces);
  bytes.push_back(static_cast<std::uint8_t>(announced < 0 ? names.size()
                                                          : static_cast<std::size_t>(announced)));
  for (const std::string& name : names) {
    for (std::size_t at = 0; at < kArmoryNameBytes; ++at) {
      bytes.push_back(at < name.size() ? static_cast<std::uint8_t>(name[at]) : 0);
    }
  }
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmoryListFrame(std::span<const ArmoryEntrySpec> entries,
                                                 int announced = -1) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryList::kOpcode);
  PutU16(bytes, static_cast<std::uint16_t>(announced < 0 ? entries.size()
                                                         : static_cast<std::size_t>(announced)));
  for (const ArmoryEntrySpec& entry : entries) {
    PutArmoryEntry(bytes, entry);
  }
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmoryListEndFrame(std::uint16_t total) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryListEnd::kOpcode);
  PutU16(bytes, total);
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmoryPieceFrame(const ArmoryEntrySpec& entry) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryPiece::kOpcode);
  PutArmoryEntry(bytes, entry);
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmoryPieceGoneFrame(std::uint32_t piece_no) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryPieceGone::kOpcode);
  PutU32(bytes, piece_no);
  return Sealed(std::move(bytes));
}

struct ArmoryVerdictSpec {
  std::uint8_t cmd = 0;
  std::uint8_t result = 0;
  std::uint32_t arg = 0;
  std::uint32_t piece_no = 0;
  std::uint16_t count = 0;
  std::uint16_t remaining = 0;
};

inline std::vector<std::uint8_t> ArmoryVerdictFrame(const ArmoryVerdictSpec& spec) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryVerdict::kOpcode);
  bytes.push_back(spec.cmd);
  bytes.push_back(spec.result);
  PutU32(bytes, spec.arg);
  PutU32(bytes, spec.piece_no);
  PutU16(bytes, spec.count);
  PutU16(bytes, spec.remaining);
  return Sealed(std::move(bytes));
}

// La commande du client, `CZ 0x0F7A`.
inline std::vector<std::uint8_t> ArmoryCommandFrame(std::uint8_t cmd, std::uint32_t arg) {
  std::vector<std::uint8_t> bytes = Opened(proto::CzMoonlightArmoryCmd::kOpcode);
  bytes.push_back(cmd);
  PutU32(bytes, arg);
  return Sealed(std::move(bytes));
}

}  // namespace ro::test_support
