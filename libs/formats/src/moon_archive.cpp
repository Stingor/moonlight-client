#include "ro/formats/moon_archive.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>

#include "ro/core/byte_reader.h"
#include "ro/formats/grf.h"

#include "zstd_codec.h"

namespace ro::formats {
namespace {

using core::ByteReader;
using core::ErrorCode;
using core::Fail;
using core::Result;

// Ce que l'index écrit pour un bloc : u64 offset, u32 taille stockée, u32
// taille, u8 codec.
constexpr std::size_t kBlockRecordBytes = 8 + 4 + 4 + 1;

struct Header {
  std::uint64_t index_offset = 0;
  std::uint32_t index_stored_size = 0;
  std::uint32_t index_size = 0;
};

Result<Header> ReadHeader(core::ByteSource& source) {
  auto bytes = source.ReadBlock(0, kMoonHeaderSize);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  ByteReader reader(*bytes);
  const std::span<const std::uint8_t> signature = reader.Bytes(kMoonSignature.size());
  if (std::string_view(reinterpret_cast<const char*>(signature.data()), signature.size()) !=
      kMoonSignature) {
    return Fail(ErrorCode::kBadSignature, "ce n'est pas une archive .moon");
  }
  const std::uint32_t version = reader.U32();
  if (version != kMoonVersion) {
    return Fail(ErrorCode::kUnsupportedVersion, ".moon version " + std::to_string(version));
  }
  if (const std::uint32_t reserved = reader.U32(); reserved != 0) {
    return Fail(ErrorCode::kCorruptData, "champ réservé non nul : " + std::to_string(reserved));
  }
  Header header;
  header.index_offset = reader.U64();
  header.index_stored_size = reader.U32();
  header.index_size = reader.U32();
  if (!reader.ok()) {
    return Fail(ErrorCode::kUnexpectedEnd, "en-tête .moon tronqué");
  }
  if (header.index_offset < kMoonHeaderSize || header.index_offset > source.size() ||
      header.index_stored_size > source.size() - header.index_offset) {
    return Fail(ErrorCode::kCorruptData, "index hors du fichier");
  }
  if (header.index_size > kMoonLargestIndexBytes) {
    return Fail(ErrorCode::kCorruptData,
                "index annoncé à " + std::to_string(header.index_size) + " octets");
  }
  return header;
}

Result<MoonBlock> ReadBlockRecord(ByteReader& reader, std::uint64_t index_offset) {
  MoonBlock block;
  block.offset = reader.U64();
  block.stored_size = reader.U32();
  block.size = reader.U32();
  const std::uint8_t codec = reader.U8();
  if (!reader.ok()) {
    return Fail(ErrorCode::kCorruptData, "index tronqué dans ses blocs");
  }
  // Un bloc se range ENTRE l'en-tête et l'index.
  if (block.offset < kMoonHeaderSize || block.offset > index_offset ||
      block.stored_size > index_offset - block.offset) {
    return Fail(ErrorCode::kCorruptData,
                "bloc hors du fichier, à l'offset " + std::to_string(block.offset));
  }
  if (block.size > kMoonLargestBlockBytes) {
    return Fail(ErrorCode::kCorruptData,
                "bloc annoncé à " + std::to_string(block.size) + " octets");
  }
  switch (codec) {
    case static_cast<std::uint8_t>(MoonBlockCodec::kStored):
      if (block.stored_size != block.size) {
        return Fail(ErrorCode::kCorruptData, "bloc brut dont les deux tailles diffèrent");
      }
      block.codec = MoonBlockCodec::kStored;
      break;
    case static_cast<std::uint8_t>(MoonBlockCodec::kZstd):
      block.codec = MoonBlockCodec::kZstd;
      break;
    default:
      return Fail(ErrorCode::kCorruptData, "bloc d'un codec inconnu : " + std::to_string(codec));
  }
  return block;
}

}  // namespace

bool HasMoonSignature(core::ByteSource& source) {
  auto bytes = source.ReadBlock(0, kMoonSignature.size());
  return bytes.has_value() && std::string_view(reinterpret_cast<const char*>(bytes->data()),
                                               bytes->size()) == kMoonSignature;
}

Result<MoonArchive> MoonArchive::OpenFile(const std::filesystem::path& path) {
  auto source = core::FileByteSource::Open(path);
  if (!source) {
    return std::unexpected(source.error());
  }
  return Open(std::move(*source));
}

Result<MoonArchive> MoonArchive::Open(std::unique_ptr<core::ByteSource> source) {
  if (!source) {
    return Fail(ErrorCode::kIoFailure, "source nulle");
  }
  auto header = ReadHeader(*source);
  if (!header) {
    return std::unexpected(header.error());
  }
  auto stored_index = source->ReadBlock(header->index_offset, header->index_stored_size);
  if (!stored_index) {
    return std::unexpected(stored_index.error());
  }
  auto index = detail::DecompressZstdExactly(*stored_index, header->index_size);
  if (!index) {
    return Fail(ErrorCode::kCorruptData, "index : " + index.error().detail);
  }

  MoonArchive archive;
  archive.index_ = std::move(*index);
  ByteReader reader(archive.index_);

  const std::uint32_t block_count = reader.U32();
  // Chaque bloc occupe ses dix-sept octets dans l'index : un compte plus grand
  // que ce qui reste ne se réserve pas.
  if (!reader.ok() || block_count > reader.remaining() / kBlockRecordBytes) {
    return Fail(ErrorCode::kCorruptData, "index tronqué dans ses blocs");
  }
  archive.blocks_.reserve(block_count);
  for (std::uint32_t at = 0; at < block_count; ++at) {
    auto block = ReadBlockRecord(reader, header->index_offset);
    if (!block) {
      return std::unexpected(block.error());
    }
    archive.blocks_.push_back(*block);
  }

  const std::uint32_t entry_count = reader.U32();
  if (!reader.ok()) {
    return Fail(ErrorCode::kCorruptData, "index tronqué avant ses entrées");
  }
  for (std::uint32_t at = 0; at < entry_count; ++at) {
    const std::uint16_t name_size = reader.U16();
    const std::span<const std::uint8_t> name_bytes = reader.Bytes(name_size);
    MoonEntry entry;
    entry.block = reader.U32();
    entry.offset = reader.U32();
    entry.size = reader.U32();
    if (!reader.ok()) {
      return Fail(ErrorCode::kCorruptData,
                  "index tronqué après " + std::to_string(at) + " entrées");
    }
    const std::string_view name(reinterpret_cast<const char*>(name_bytes.data()),
                                name_bytes.size());
    if (name.empty() || NormalizeGrfPath(name) != name) {
      return Fail(ErrorCode::kCorruptData, "nom non normalisé : " + std::string(name));
    }
    // Strictement croissants : c'est ce qui rend la recherche dichotomique
    // juste, et un nom répété impossible.
    if (!archive.entries_.empty() && archive.entries_.back().first >= name) {
      return Fail(ErrorCode::kCorruptData, "noms hors d'ordre ou répétés : " + std::string(name));
    }
    if (entry.block >= archive.blocks_.size()) {
      return Fail(ErrorCode::kCorruptData, std::string(name) + " : bloc absent");
    }
    if (std::uint64_t{entry.offset} + entry.size > archive.blocks_[entry.block].size) {
      return Fail(ErrorCode::kCorruptData, std::string(name) + " déborde de son bloc");
    }
    archive.entries_.emplace_back(name, entry);
  }
  if (reader.remaining() != 0) {
    return Fail(ErrorCode::kCorruptData,
                std::to_string(reader.remaining()) + " octets en trop après la dernière entrée");
  }

  archive.source_ = std::move(source);
  return archive;
}

const std::vector<std::string>& MoonArchive::names() const {
  if (!names_listed_) {
    names_.reserve(entries_.size());
    for (const auto& [name, entry] : entries_) {
      names_.emplace_back(name);
    }
    names_listed_ = true;
  }
  return names_;
}

std::vector<std::string_view> MoonArchive::NamesStartingWith(std::string_view prefix) const {
  const std::string wanted = NormalizeGrfPath(prefix);
  // Triés : ceux qui commencent par le préfixe se suivent, à partir du premier
  // qui ne lui est pas inférieur.
  auto at = std::ranges::lower_bound(entries_, std::string_view(wanted), {},
                                     &std::pair<std::string_view, MoonEntry>::first);
  std::vector<std::string_view> kept;
  for (; at != entries_.end() && at->first.starts_with(wanted); ++at) {
    kept.push_back(at->first);
  }
  return kept;
}

const MoonEntry* MoonArchive::Find(std::string_view path) const {
  const std::string key = NormalizeGrfPath(path);
  const auto found = std::ranges::lower_bound(entries_, std::string_view(key), {},
                                              &std::pair<std::string_view, MoonEntry>::first);
  return found == entries_.end() || found->first != key ? nullptr : &found->second;
}

Result<std::vector<std::uint8_t>> MoonArchive::Read(std::string_view path) {
  const MoonEntry* entry = Find(path);
  if (entry == nullptr) {
    return Fail(ErrorCode::kNotFound, std::string(path));
  }
  return Read(*entry, path);
}

Result<std::vector<std::uint8_t>> MoonArchive::Read(const MoonEntry& entry,
                                                    std::string_view reported_path) {
  if (entry.block >= blocks_.size() ||
      std::uint64_t{entry.offset} + entry.size > blocks_[entry.block].size) {
    return Fail(ErrorCode::kInvalidArgument,
                std::string(reported_path) + " : entrée étrangère à cette archive");
  }
  const MoonBlock& block = blocks_[entry.block];
  if (block.codec == MoonBlockCodec::kStored) {
    // Un bloc brut se lit EN PLACE : une vidéo de trente mébioctets n'a pas à
    // traverser le cache pour en rendre une partie.
    return source_->ReadBlock(block.offset + entry.offset, entry.size);
  }
  auto decompressed = DecompressedBlock(entry.block);
  if (!decompressed) {
    return Fail(decompressed.error().code,
                std::string(reported_path) + " : " + decompressed.error().detail);
  }
  const auto first = (*decompressed)->begin() + entry.offset;
  return std::vector<std::uint8_t>(first, first + entry.size);
}

Result<const std::vector<std::uint8_t>*> MoonArchive::DecompressedBlock(std::uint32_t block_index) {
  const auto cached = std::ranges::find(
      cache_, block_index, &std::pair<std::uint32_t, std::vector<std::uint8_t>>::first);
  if (cached != cache_.end()) {
    // Le plus récent passe à la fin : c'est le premier du vecteur qui sort.
    std::rotate(cached, cached + 1, cache_.end());
    return &cache_.back().second;
  }
  const MoonBlock& block = blocks_[block_index];
  auto stored = source_->ReadBlock(block.offset, block.stored_size);
  if (!stored) {
    return std::unexpected(stored.error());
  }
  auto bytes = detail::DecompressZstdExactly(*stored, block.size);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  if (cache_.size() == kMoonCachedBlocks) {
    cache_.erase(cache_.begin());
  }
  cache_.emplace_back(block_index, std::move(*bytes));
  return &cache_.back().second;
}

}  // namespace ro::formats
