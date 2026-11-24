#include "ro/net/book_open.h"

#include <algorithm>
#include <limits>

#include "ro/proto/book_packets.h"

namespace ro::net {

std::optional<BookOpening> ReadBookOpening(const Frame& frame) {
  if (frame.opcode != proto::ZcReadBook::kOpcode) {
    return std::nullopt;
  }
  proto::ZcReadBook packet;
  if (!proto::Decode(frame.bytes, packet)) {
    return std::nullopt;
  }
  // Une page que `int` ne tient pas est au-delà de tout livre : la dernière.
  const auto page =
      static_cast<int>(std::min<std::uint32_t>(packet.page, std::numeric_limits<int>::max()));
  return BookOpening{.book_id = packet.book_id, .page = std::max(page, 1)};
}

}  // namespace ro::net
