#pragma once

#include <cstdint>
#include <optional>

#include "ro/net/world_update.h"

namespace ro::net {

// UN SCRIPT OUVRE UN LIVRE : `readbook <livre>,<page>` — voir
// ro/proto/book_packets.h.
struct BookOpening {
  std::uint32_t book_id = 0;
  // À partir de UN ; la fenêtre ramène une page hors du livre à sa borne.
  int page = 1;
};

// Le livre demandé, ou rien quand la trame n'en est pas une.
[[nodiscard]] std::optional<BookOpening> ReadBookOpening(const Frame& frame);

}  // namespace ro::net
