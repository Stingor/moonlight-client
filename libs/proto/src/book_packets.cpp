#include "ro/proto/book_packets.h"

#include "ro/core/byte_reader.h"
#include "ro/core/byte_writer.h"

namespace ro::proto {

bool Decode(std::span<const std::uint8_t> frame, ZcReadBook& packet) {
  if (frame.size() != ZcReadBook::kWireSize) {
    return false;
  }
  core::ByteReader reader(frame);
  if (reader.U16() != ZcReadBook::kOpcode) {
    return false;
  }
  const std::uint32_t book_id = reader.U32();
  const std::uint32_t page = reader.U32();
  if (!reader.ok()) {
    return false;
  }
  packet.book_id = book_id;
  packet.page = page;
  return true;
}

std::vector<std::uint8_t> Encode(const ZcReadBook& packet) {
  std::vector<std::uint8_t> frame;
  frame.reserve(ZcReadBook::kWireSize);
  core::ByteWriter writer(frame);
  writer.U16(ZcReadBook::kOpcode);
  writer.U32(packet.book_id);
  writer.U32(packet.page);
  return frame;
}

}  // namespace ro::proto
