#include "support/moon_builder.h"

#include <span>

#include <zstd.h>

#include "ro/core/byte_sink.h"
#include "ro/core/byte_writer.h"

namespace ro::test_support {
namespace {

// Un niveau rapide : les essais n'ont rien à gagner à compresser fort.
constexpr int kTestZstdLevel = 3;

std::vector<std::uint8_t> Compress(std::span<const std::uint8_t> bytes) {
  std::vector<std::uint8_t> out(ZSTD_compressBound(bytes.size()));
  const std::size_t written =
      ZSTD_compress(out.data(), out.size(), bytes.data(), bytes.size(), kTestZstdLevel);
  out.resize(ZSTD_isError(written) != 0 ? 0 : written);
  return out;
}

}  // namespace

MoonLayout MakeMoonLayout(const std::vector<std::vector<std::uint8_t>>& contents, bool stored) {
  MoonLayout layout;
  std::uint64_t offset = formats::kMoonHeaderSize;
  for (const std::vector<std::uint8_t>& content : contents) {
    std::vector<std::uint8_t> payload = stored ? content : Compress(content);
    layout.blocks.push_back(formats::MoonBlock{
        .offset = offset,
        .stored_size = static_cast<std::uint32_t>(payload.size()),
        .size = static_cast<std::uint32_t>(content.size()),
        .codec = stored ? formats::MoonBlockCodec::kStored : formats::MoonBlockCodec::kZstd});
    offset += payload.size();
    layout.payloads.push_back(std::move(payload));
  }
  return layout;
}

std::vector<std::uint8_t> BuildMoon(const MoonLayout& layout) {
  std::vector<std::uint8_t> index;
  core::ByteWriter index_writer(index);
  index_writer.U32(static_cast<std::uint32_t>(layout.blocks.size()));
  for (const formats::MoonBlock& block : layout.blocks) {
    index_writer.U64(block.offset);
    index_writer.U32(block.stored_size);
    index_writer.U32(block.size);
    index_writer.U8(static_cast<std::uint8_t>(block.codec));
  }
  index_writer.U32(static_cast<std::uint32_t>(layout.entries.size()));
  for (const MoonEntrySpec& entry : layout.entries) {
    index_writer.U16(static_cast<std::uint16_t>(entry.name.size()));
    index_writer.Text(entry.name);
    index_writer.U32(entry.block);
    index_writer.U32(entry.offset);
    index_writer.U32(entry.size);
  }
  index_writer.Bytes(layout.index_tail);
  const std::vector<std::uint8_t> stored_index = Compress(index);

  std::vector<std::uint8_t> file;
  core::ByteWriter writer(file);
  writer.FixedString(layout.signature, formats::kMoonSignature.size());
  writer.U32(layout.version);
  writer.U32(layout.reserved);
  std::uint64_t index_offset = formats::kMoonHeaderSize;
  for (const std::vector<std::uint8_t>& payload : layout.payloads) {
    index_offset += payload.size();
  }
  writer.U64(index_offset);
  writer.U32(static_cast<std::uint32_t>(stored_index.size()));
  writer.U32(static_cast<std::uint32_t>(static_cast<std::int64_t>(index.size()) +
                                        layout.index_size_error));
  for (const std::vector<std::uint8_t>& payload : layout.payloads) {
    writer.Bytes(payload);
  }
  writer.Bytes(stored_index);
  return file;
}

std::vector<std::uint8_t> PackMoonFiles(const std::vector<MoonFileSpec>& files,
                                        std::uint32_t block_bytes) {
  std::vector<std::string> names;
  names.reserve(files.size());
  for (const MoonFileSpec& file : files) {
    names.push_back(file.name);
  }
  const formats::MoonFileReader read =
      [&files](std::size_t file_index) -> core::Result<std::vector<std::uint8_t>> {
    return files[file_index].content;
  };
  core::MemoryByteSink sink;
  // Une écriture refusée rend une archive vide, que tout lecteur refuse : l'essai
  // tombe à l'ouverture, sans exception à attraper.
  const formats::MoonWriteOptions options{.block_bytes = block_bytes, .zstd_level = kTestZstdLevel};
  if (!formats::WriteMoonArchive(names, read, options, sink)) {
    return {};
  }
  return sink.bytes();
}

}  // namespace ro::test_support
