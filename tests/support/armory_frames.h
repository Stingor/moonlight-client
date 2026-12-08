#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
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
// Le bit de l'étoile des favoris, dans le même drapeau d'EQUIPITEM_INFO.
inline constexpr std::uint8_t kArmoryFavoriteItem = 0x04;
// Le drapeau d'une entrée qui compte sous le plafond des costumes.
inline constexpr std::uint8_t kArmoryCostumeEntry = 0x02;
// Le plafond des costumes d'un début de liste, sauf demande.
inline constexpr std::uint16_t kArmoryFramesMaxCostumes = 3000;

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
  // Le drapeau d'EQUIPITEM_INFO, son dernier octet.
  std::uint8_t item_flags = kArmoryIdentified;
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
  bytes.push_back(spec.item_flags);
}

// `announced` : le nombre écrit dans l'en-tête, s'il doit mentir.
// [total:2][max_pieces:2][max_costumes:2][holder_count:1] puis les noms.
inline std::vector<std::uint8_t> ArmoryListStartFrame(
    std::uint16_t total, std::uint16_t max_pieces, const std::vector<std::string>& names,
    int announced = -1, std::uint16_t max_costumes = kArmoryFramesMaxCostumes) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryListStart::kOpcode);
  PutU16(bytes, total);
  PutU16(bytes, max_pieces);
  PutU16(bytes, max_costumes);
  bytes.push_back(static_cast<std::uint8_t>(announced < 0 ? names.size()
                                                          : static_cast<std::size_t>(announced)));
  for (const std::string& name : names) {
    for (std::size_t at = 0; at < kArmoryNameBytes; ++at) {
      bytes.push_back(at < name.size() ? static_cast<std::uint8_t>(name[at]) : 0);
    }
  }
  return Sealed(std::move(bytes));
}

// LE DÉBUT DE LISTE D'UN SERVEUR D'AVANT LES DEUX ÉTAGÈRES, à un seul plafond :
// [total:2][max_pieces:2][holder_count:1] puis les noms. Le client le refuse.
inline std::vector<std::uint8_t> ArmoryOldListStartFrame(std::uint16_t total,
                                                         std::uint16_t max_pieces,
                                                         const std::vector<std::string>& names) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmoryListStart::kOpcode);
  PutU16(bytes, total);
  PutU16(bytes, max_pieces);
  bytes.push_back(static_cast<std::uint8_t>(names.size()));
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

// UNE OUVERTURE PORTE SON NUMÉRO dans `arg` (`ro::sim::Armory::NextOpenSerial`),
// après l'opcode, la longueur et la commande.
inline constexpr std::uint8_t kArmoryOpenWire = 0;
inline constexpr std::size_t kArmoryCommandAt = 4;
inline constexpr std::size_t kArmoryCommandArgAt = 5;

// Le numéro d'une trame d'ouverture ; nul pour une autre trame.
inline std::uint32_t ArmoryOpenSerialOf(const std::vector<std::uint8_t>& bytes) {
  if (bytes.size() < kArmoryCommandArgAt + sizeof(std::uint32_t) ||
      bytes[kArmoryCommandAt] != kArmoryOpenWire) {
    return 0;
  }
  return ReadU32(bytes, kArmoryCommandArgAt);
}

// LA MÊME TRAME, son numéro d'ouverture effacé : un banc compare la commande,
// pas le numéro, que le client choisit.
inline std::vector<std::uint8_t> WithoutOpenSerial(std::vector<std::uint8_t> bytes) {
  if (ArmoryOpenSerialOf(bytes) != 0) {
    std::fill_n(bytes.begin() + static_cast<std::ptrdiff_t>(kArmoryCommandArgAt),
                sizeof(std::uint32_t), std::uint8_t{0});
  }
  return bytes;
}

// La même, suivie d'un nom de set complété de zéros : créer, renommer.
inline std::vector<std::uint8_t> ArmoryNamedCommandFrame(std::uint8_t cmd, std::uint32_t arg,
                                                         std::string_view name) {
  std::vector<std::uint8_t> bytes = Opened(proto::CzMoonlightArmoryCmd::kOpcode);
  bytes.push_back(cmd);
  PutU32(bytes, arg);
  for (std::size_t at = 0; at < kArmoryNameBytes; ++at) {
    bytes.push_back(at < name.size() ? static_cast<std::uint8_t>(name[at]) : 0);
  }
  return Sealed(std::move(bytes));
}

// La même, suivie d'un numéro de pièce : poser.
inline std::vector<std::uint8_t> ArmoryPlaceCommandFrame(std::uint8_t cmd, std::uint32_t arg,
                                                         std::uint32_t piece_no) {
  std::vector<std::uint8_t> bytes = Opened(proto::CzMoonlightArmoryCmd::kOpcode);
  bytes.push_back(cmd);
  PutU32(bytes, arg);
  PutU32(bytes, piece_no);
  return Sealed(std::move(bytes));
}

// ── Les sets (« Les paquets des sets » du plan) ────────────────────────────

inline constexpr std::size_t kArmorySetSlots = 20;
inline constexpr std::uint16_t kArmoryNoJobWire = 0xFFFF;

// UN SET, les champs qu'un essai fait varier ; `pieces[slot]`, zéro : libre.
struct ArmorySetSpec {
  std::uint16_t set_no = 0;
  std::uint8_t kind = 0;
  std::uint16_t order = 0;
  std::uint16_t job = kArmoryNoJobWire;
  std::string name;
  std::vector<std::pair<std::size_t, std::uint32_t>> pieces;
};

// [set_no:2][kind:1][order:2][job:2][name:24][pieces:20×4], 111 octets.
inline void PutArmorySet(std::vector<std::uint8_t>& bytes, const ArmorySetSpec& spec) {
  PutU16(bytes, spec.set_no);
  bytes.push_back(spec.kind);
  PutU16(bytes, spec.order);
  PutU16(bytes, spec.job);
  for (std::size_t at = 0; at < kArmoryNameBytes; ++at) {
    bytes.push_back(at < spec.name.size() ? static_cast<std::uint8_t>(spec.name[at]) : 0);
  }
  std::vector<std::uint32_t> slots(kArmorySetSlots, 0);
  for (const auto& [slot, piece_no] : spec.pieces) {
    slots.at(slot) = piece_no;
  }
  for (const std::uint32_t piece_no : slots) {
    PutU32(bytes, piece_no);
  }
}

inline std::vector<std::uint8_t> ArmorySetListFrame(std::uint16_t max_sets,
                                                    std::span<const ArmorySetSpec> sets,
                                                    int announced = -1) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmorySetList::kOpcode);
  PutU16(bytes, max_sets);
  PutU16(bytes, static_cast<std::uint16_t>(announced < 0 ? sets.size()
                                                         : static_cast<std::size_t>(announced)));
  for (const ArmorySetSpec& set : sets) {
    PutArmorySet(bytes, set);
  }
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmorySetFrame(const ArmorySetSpec& set) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmorySet::kOpcode);
  PutArmorySet(bytes, set);
  return Sealed(std::move(bytes));
}

inline std::vector<std::uint8_t> ArmorySetGoneFrame(std::uint16_t set_no) {
  std::vector<std::uint8_t> bytes = Opened(proto::ZcMoonlightArmorySetGone::kOpcode);
  PutU16(bytes, set_no);
  return Sealed(std::move(bytes));
}

// ── La marque et le verrou des sets (`ZC 0x0F86`, lot 21 a du serveur) ─────

inline constexpr std::uint16_t kArmorySetStyleOpcode = 0x0F86;
inline constexpr std::uint8_t kArmorySetLockedWire = 0x01;

// UN STYLE : [set_no:2][color:1][flags:1].
struct ArmorySetStyleSpec {
  std::uint16_t set_no = 0;
  std::uint8_t color = 0;
  std::uint8_t flags = 0;
};

// [op:2][len:2][count:2] puis count × 4. `count` vaut le nombre d'entrées,
// sauf s'il est imposé.
inline std::vector<std::uint8_t> ArmorySetStyleFrame(
    std::span<const ArmorySetStyleSpec> styles, std::optional<std::uint16_t> count = std::nullopt) {
  std::vector<std::uint8_t> bytes = Opened(kArmorySetStyleOpcode);
  PutU16(bytes, count.value_or(static_cast<std::uint16_t>(styles.size())));
  for (const ArmorySetStyleSpec& style : styles) {
    PutU16(bytes, style.set_no);
    bytes.push_back(style.color);
    bytes.push_back(style.flags);
  }
  return Sealed(std::move(bytes));
}

// LA COLLECTION DE LOOKS. Les opcodes s'écrivent ici en clair, d'après le
// plan, et non par les constantes engendrées : une table engendrée de travers
// ne se verrait pas autrement.
inline constexpr std::uint16_t kArmoryLookListOpcode = 0x0F84;
inline constexpr std::uint16_t kArmoryLookOpenedOpcode = 0x0F85;
inline constexpr std::uint8_t kArmoryLookAcquiredWire = 0x01;
inline constexpr std::uint8_t kArmoryLookGarmentWire = 0x02;

// UN LOOK DE LA LISTE : [nameid:4][look:2][flags:1].
struct ArmoryLookSpec {
  std::uint32_t item_id = 0;
  std::uint16_t sprite = 0;
  std::uint8_t flags = 0;
};

// [op:2][len:2][total:2][acquired:2][first:2][count:2] puis count × 7.
// `count` vaut le nombre d'entrées, sauf s'il est imposé : une trame qui ment
// sur son compte.
inline std::vector<std::uint8_t> ArmoryLookListFrame(
    std::uint16_t total, std::uint16_t acquired, std::uint16_t first,
    std::span<const ArmoryLookSpec> looks, std::optional<std::uint16_t> count = std::nullopt) {
  std::vector<std::uint8_t> bytes = Opened(kArmoryLookListOpcode);
  PutU16(bytes, total);
  PutU16(bytes, acquired);
  PutU16(bytes, first);
  PutU16(bytes, count.value_or(static_cast<std::uint16_t>(looks.size())));
  for (const ArmoryLookSpec& look : looks) {
    PutU32(bytes, look.item_id);
    PutU16(bytes, look.sprite);
    bytes.push_back(look.flags);
  }
  return Sealed(std::move(bytes));
}

// [op:2][len:2][acquired:2][count:2] puis count × [nameid:4].
inline std::vector<std::uint8_t> ArmoryLookOpenedFrame(std::uint16_t acquired,
                                                       std::span<const std::uint32_t> item_ids) {
  std::vector<std::uint8_t> bytes = Opened(kArmoryLookOpenedOpcode);
  PutU16(bytes, acquired);
  PutU16(bytes, static_cast<std::uint16_t>(item_ids.size()));
  for (const std::uint32_t item_id : item_ids) {
    PutU32(bytes, item_id);
  }
  return Sealed(std::move(bytes));
}

// ── La garde-robe (`ZC 0x0F88`, lot 27 du serveur) ──────────────────────────

inline constexpr std::uint16_t kArmoryLookWornOpcodeWire = 0x0F88;
// Les drapeaux neufs d'un look, et ceux d'une place portée.
inline constexpr std::uint8_t kArmoryLookWearableWire = 0x04;
inline constexpr std::uint8_t kArmoryLookTopWire = 0x08;
inline constexpr std::uint8_t kArmoryLookMidWire = 0x10;
inline constexpr std::uint8_t kArmoryLookLowWire = 0x20;
inline constexpr std::uint8_t kArmoryWornHiddenJobWire = 0x01;
// Les places : coiffe basse, cape, coiffe haute, coiffe du milieu.
inline constexpr std::uint8_t kArmoryPlaceLowWire = 0;
inline constexpr std::uint8_t kArmoryPlaceGarmentWire = 2;
inline constexpr std::uint8_t kArmoryPlaceTopWire = 8;
inline constexpr std::uint8_t kArmoryPlaceMidWire = 9;

// UNE PLACE : [place:1][nameid:4][transmog:4][flags:1].
struct ArmoryWornSpec {
  std::uint8_t place = 0;
  std::uint32_t item_id = 0;
  std::uint32_t transmog = 0;
  std::uint8_t flags = 0;
};

// [op:2][len:2][count:1] puis count × 10.
inline std::vector<std::uint8_t> ArmoryLookWornFrame(std::span<const ArmoryWornSpec> places) {
  std::vector<std::uint8_t> bytes = Opened(kArmoryLookWornOpcodeWire);
  bytes.push_back(static_cast<std::uint8_t>(places.size()));
  for (const ArmoryWornSpec& place : places) {
    bytes.push_back(place.place);
    PutU32(bytes, place.item_id);
    PutU32(bytes, place.transmog);
    bytes.push_back(place.flags);
  }
  return Sealed(std::move(bytes));
}

// ── Le journal (`ZC 0x0F87`, lot 21 a du serveur) ───────────────────────────

inline constexpr std::uint16_t kArmoryLogOpcode = 0x0F87;
inline constexpr std::size_t kArmoryLogLineBytes = 148;

// UNE LIGNE : [cursor:8][time:4][action:1][cause:1][piece_no:4][set_no:2]
// [slot:1][detail:4][amount:2][amount_left:2][nameid:4][refine:1]
// [enchantgrade:1][cards:4×4][options:5×5][char_name:24][set_name:24]
// [set_name_was:24].
struct ArmoryLogLineSpec {
  std::uint64_t cursor = 0;
  std::uint32_t time = 0;
  std::uint8_t action = 0;
  std::uint8_t cause = 0;
  std::uint32_t piece_no = 0;
  std::uint16_t set_no = 0;
  std::uint8_t slot = 0;
  std::int32_t detail = 0;
  std::uint16_t amount = 0;
  std::uint16_t amount_left = 0;
  std::uint32_t item_id = 0;
  std::uint8_t refine = 0;
  std::uint8_t grade = 0;
  std::uint32_t first_card = 0;
  // La première option : [index:2][value:2][param:1].
  std::uint16_t option_id = 0;
  std::int16_t option_value = 0;
  std::string char_name;
  std::string set_name;
  std::string set_name_was;
};

inline void PutArmoryName(std::vector<std::uint8_t>& bytes, std::string_view name) {
  for (std::size_t at = 0; at < kArmoryNameBytes; ++at) {
    bytes.push_back(at < name.size() ? static_cast<std::uint8_t>(name[at]) : 0);
  }
}

// [op:2][len:2][count:2] puis count × 148. `count` vaut le nombre de lignes,
// sauf s'il est imposé.
inline std::vector<std::uint8_t> ArmoryLogFrame(std::span<const ArmoryLogLineSpec> lines,
                                                std::optional<std::uint16_t> count = std::nullopt) {
  std::vector<std::uint8_t> bytes = Opened(kArmoryLogOpcode);
  PutU16(bytes, count.value_or(static_cast<std::uint16_t>(lines.size())));
  for (const ArmoryLogLineSpec& line : lines) {
    PutU64(bytes, line.cursor);
    PutU32(bytes, line.time);
    bytes.push_back(line.action);
    bytes.push_back(line.cause);
    PutU32(bytes, line.piece_no);
    PutU16(bytes, line.set_no);
    bytes.push_back(line.slot);
    PutU32(bytes, static_cast<std::uint32_t>(line.detail));
    PutU16(bytes, line.amount);
    PutU16(bytes, line.amount_left);
    PutU32(bytes, line.item_id);
    bytes.push_back(line.refine);
    bytes.push_back(line.grade);
    PutU32(bytes, line.first_card);
    for (std::size_t card = 1; card < kArmoryCardSlots; ++card) {
      PutU32(bytes, 0);
    }
    PutU16(bytes, line.option_id);
    PutU16(bytes, static_cast<std::uint16_t>(line.option_value));
    bytes.push_back(0);
    for (std::size_t option = 1; option < kArmoryOptionSlots; ++option) {
      PutU16(bytes, 0);
      PutU16(bytes, 0);
      bytes.push_back(0);
    }
    PutArmoryName(bytes, line.char_name);
    PutArmoryName(bytes, line.set_name);
    PutArmoryName(bytes, line.set_name_was);
  }
  return Sealed(std::move(bytes));
}

}  // namespace ro::test_support
