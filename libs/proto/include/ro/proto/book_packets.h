#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ro::proto {

// ZC_READ_BOOK : un script ouvre un livre (`readbook <livre>,<page>`).
//
//   ZC 0x0294 [op][livre:4][page:4]
//
// Le livre est le numéro de l'item, celui de `data\book\<livre>.txt` ; la page
// part de UN.
struct ZcReadBook {
  static constexpr std::uint16_t kOpcode = 0x0294;
  static constexpr std::size_t kWireSize = 10;

  std::uint32_t book_id = 0;
  std::uint32_t page = 0;
};

// Faux pour une trame d'un autre opcode ou d'une autre longueur.
[[nodiscard]] bool Decode(std::span<const std::uint8_t> frame, ZcReadBook& packet);
// La trame telle que le serveur l'émet — pour les essais.
[[nodiscard]] std::vector<std::uint8_t> Encode(const ZcReadBook& packet);

}  // namespace ro::proto
