#include "ro/formats/moon_writer.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <map>
#include <string_view>
#include <thread>
#include <utility>

#include "ro/core/byte_writer.h"
#include "ro/formats/grf.h"
#include "ro/formats/moon_archive.h"

#include "zstd_codec.h"

namespace ro::formats {
namespace {

using core::ErrorCode;
using core::Fail;
using core::Result;

// Un fichier tel qu'il sera rangé : sa clé, et son rang dans la liste reçue.
struct PlannedFile {
  std::string key;
  // ⚠ UNE COPIE, PAS UNE VUE SUR LA CLÉ : le tri déplace les clés, et une clé
  // courte porte ses octets dans l'objet même, qui change d'adresse.
  std::string extension;
  std::size_t source_index = 0;
};

// Un fichier dont les octets ne recopient aucun autre : là où ils sont rangés.
struct DistinctFile {
  std::size_t source_index = 0;
  MoonEntry entry;
};

struct PendingBlock {
  std::uint32_t index = 0;
  std::vector<std::uint8_t> bytes;
  Result<std::vector<std::uint8_t>> compressed = std::vector<std::uint8_t>{};
};

// L'extension d'une clé, point compris, ou rien. Le point d'un DOSSIER ne
// compte pas.
std::string_view ExtensionOf(std::string_view key) {
  const std::size_t dot = key.rfind('.');
  const std::size_t separator = key.rfind('\\');
  if (dot == std::string_view::npos || (separator != std::string_view::npos && dot < separator)) {
    return {};
  }
  return key.substr(dot);
}

std::string_view AsText(std::span<const std::uint8_t> bytes) {
  return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

class Writer {
 public:
  Writer(const MoonFileReader& read, const MoonWriteOptions& options, core::ByteSink& sink)
      : read_(read), options_(options), sink_(sink) {}

  Result<MoonWriteReport> Write(std::span<const std::string> names);

 private:
  Result<void> Place(const PlannedFile& file);
  // Le doublon déjà rangé de ces octets, s'il y en a un.
  Result<const DistinctFile*> FindTwin(std::span<const std::uint8_t> bytes,
                                       const std::vector<DistinctFile>& candidates);
  Result<void> CloseCurrentBlock();
  Result<void> CompressAndAppend();
  Result<void> AppendIndex();

  const MoonFileReader& read_;
  const MoonWriteOptions& options_;
  core::ByteSink& sink_;
  MoonWriteReport report_;

  // Les fichiers distincts, par taille et par empreinte de leurs octets.
  std::map<std::pair<std::size_t, std::size_t>, std::vector<DistinctFile>> distinct_;
  std::vector<std::pair<std::string, MoonEntry>> entries_;
  std::vector<MoonBlock> blocks_;

  // Le bloc en cours de remplissage, et les blocs fermés qui attendent zstd.
  std::vector<std::uint8_t> current_;
  bool current_has_entries_ = false;
  std::uint32_t next_block_index_ = 0;
  std::vector<PendingBlock> pending_;
};

Result<MoonWriteReport> Writer::Write(std::span<const std::string> names) {
  if (options_.block_bytes == 0 || options_.block_bytes > kMoonLargestBlockBytes) {
    return Fail(ErrorCode::kInvalidArgument,
                "taille de bloc " + std::to_string(options_.block_bytes));
  }
  if (options_.zstd_level < detail::LowestZstdLevel() ||
      options_.zstd_level > detail::HighestZstdLevel()) {
    return Fail(ErrorCode::kInvalidArgument, "niveau zstd " + std::to_string(options_.zstd_level));
  }
  if (options_.compression_threads == 0) {
    return Fail(ErrorCode::kInvalidArgument, "aucun fil de compression");
  }
  if (sink_.size() != 0) {
    return Fail(ErrorCode::kInvalidArgument, "la sortie d'une archive .moon doit être vide");
  }
  if (names.size() > std::numeric_limits<std::uint32_t>::max()) {
    return Fail(ErrorCode::kInvalidArgument, std::to_string(names.size()) + " fichiers");
  }

  std::vector<PlannedFile> planned;
  planned.reserve(names.size());
  for (std::size_t at = 0; at < names.size(); ++at) {
    PlannedFile file{.key = NormalizeGrfPath(names[at]), .source_index = at};
    if (file.key.empty() || file.key.size() > std::numeric_limits<std::uint16_t>::max()) {
      return Fail(ErrorCode::kInvalidArgument,
                  "nom de " + std::to_string(file.key.size()) + " octets : " + names[at]);
    }
    file.extension = ExtensionOf(file.key);
    planned.push_back(std::move(file));
  }
  const bool by_extension = options_.order == MoonFileOrder::kByExtension;
  std::ranges::sort(planned, [by_extension](const PlannedFile& left, const PlannedFile& right) {
    if (by_extension && left.extension != right.extension) {
      return left.extension < right.extension;
    }
    return left.key < right.key;
  });
  // Deux clés égales ont la même extension : elles sont voisines.
  const auto twin = std::ranges::adjacent_find(
      planned,
      [](const PlannedFile& left, const PlannedFile& right) { return left.key == right.key; });
  if (twin != planned.end()) {
    return Fail(ErrorCode::kInvalidArgument, "nom donné deux fois : " + twin->key);
  }

  // L'en-tête se réserve, et ne s'écrit qu'une fois l'index posé.
  const std::vector<std::uint8_t> blank_header(kMoonHeaderSize, 0);
  if (auto appended = sink_.Append(blank_header); !appended) {
    return std::unexpected(appended.error());
  }
  for (const PlannedFile& file : planned) {
    if (auto placed = Place(file); !placed) {
      return std::unexpected(placed.error());
    }
  }
  if (auto closed = CloseCurrentBlock(); !closed) {
    return std::unexpected(closed.error());
  }
  if (auto flushed = CompressAndAppend(); !flushed) {
    return std::unexpected(flushed.error());
  }
  if (auto indexed = AppendIndex(); !indexed) {
    return std::unexpected(indexed.error());
  }
  report_.files = names.size();
  report_.blocks = blocks_.size();
  report_.archive_bytes = sink_.size();
  return report_;
}

Result<void> Writer::Place(const PlannedFile& file) {
  auto bytes = read_(file.source_index);
  if (!bytes) {
    return Fail(bytes.error().code, file.key + " : " + bytes.error().detail);
  }
  if (bytes->size() > kMoonLargestBlockBytes) {
    return Fail(ErrorCode::kInvalidArgument,
                file.key + " : " + std::to_string(bytes->size()) + " octets");
  }
  report_.file_bytes += bytes->size();

  std::vector<DistinctFile>& candidates =
      distinct_[{bytes->size(), std::hash<std::string_view>{}(AsText(*bytes))}];
  auto found = FindTwin(*bytes, candidates);
  if (!found) {
    return Fail(found.error().code, file.key + " : " + found.error().detail);
  }
  if (*found != nullptr) {
    entries_.emplace_back(file.key, (*found)->entry);
    return {};
  }

  // Un fichier qui ferait déborder le bloc en cours le ferme d'abord. Un
  // fichier plus grand qu'un bloc en occupe donc un à lui seul : le bloc en
  // cours se ferme devant lui, et le suivant le fera fermer derrière.
  if (current_.size() + bytes->size() > options_.block_bytes) {
    if (auto closed = CloseCurrentBlock(); !closed) {
      return std::unexpected(closed.error());
    }
  }
  const MoonEntry entry{.block = next_block_index_,
                        .offset = static_cast<std::uint32_t>(current_.size()),
                        .size = static_cast<std::uint32_t>(bytes->size())};
  current_.insert(current_.end(), bytes->begin(), bytes->end());
  current_has_entries_ = true;
  candidates.push_back(DistinctFile{.source_index = file.source_index, .entry = entry});
  entries_.emplace_back(file.key, entry);
  ++report_.distinct_files;
  return {};
}

Result<const DistinctFile*> Writer::FindTwin(std::span<const std::uint8_t> bytes,
                                             const std::vector<DistinctFile>& candidates) {
  for (const DistinctFile& candidate : candidates) {
    // Un candidat du bloc en cours se compare dans le bloc ; un autre se relit.
    if (candidate.entry.block == next_block_index_ && current_has_entries_) {
      const auto first = current_.begin() + candidate.entry.offset;
      if (std::ranges::equal(bytes, std::span(first, first + candidate.entry.size))) {
        return &candidate;
      }
      continue;
    }
    auto earlier = read_(candidate.source_index);
    if (!earlier) {
      return std::unexpected(earlier.error());
    }
    if (std::ranges::equal(bytes, *earlier)) {
      return &candidate;
    }
  }
  return nullptr;
}

Result<void> Writer::CloseCurrentBlock() {
  if (!current_has_entries_) {
    return {};
  }
  pending_.push_back(PendingBlock{.index = next_block_index_, .bytes = std::move(current_)});
  current_ = {};
  current_has_entries_ = false;
  ++next_block_index_;
  if (pending_.size() == options_.compression_threads) {
    return CompressAndAppend();
  }
  return {};
}

Result<void> Writer::CompressAndAppend() {
  {
    std::vector<std::jthread> workers;
    workers.reserve(pending_.size());
    for (PendingBlock& block : pending_) {
      workers.emplace_back([&block, level = options_.zstd_level] {
        block.compressed = detail::CompressZstd(block.bytes, level);
      });
    }
  }
  for (PendingBlock& block : pending_) {
    if (!block.compressed) {
      return std::unexpected(block.compressed.error());
    }
    // Un bloc que zstd ne rétrécit pas reste brut : il se lira en place.
    const bool stored = block.compressed->size() >= block.bytes.size();
    const std::span<const std::uint8_t> written = stored ? block.bytes : *block.compressed;
    blocks_.push_back(MoonBlock{.offset = sink_.size(),
                                .stored_size = static_cast<std::uint32_t>(written.size()),
                                .size = static_cast<std::uint32_t>(block.bytes.size()),
                                .codec = stored ? MoonBlockCodec::kStored : MoonBlockCodec::kZstd});
    if (stored) {
      ++report_.stored_blocks;
    }
    if (auto appended = sink_.Append(written); !appended) {
      return std::unexpected(appended.error());
    }
  }
  pending_.clear();
  return {};
}

Result<void> Writer::AppendIndex() {
  std::ranges::sort(entries_, {}, &std::pair<std::string, MoonEntry>::first);
  std::vector<std::uint8_t> raw_index;
  core::ByteWriter index(raw_index);
  index.U32(static_cast<std::uint32_t>(blocks_.size()));
  for (const MoonBlock& block : blocks_) {
    index.U64(block.offset);
    index.U32(block.stored_size);
    index.U32(block.size);
    index.U8(static_cast<std::uint8_t>(block.codec));
  }
  index.U32(static_cast<std::uint32_t>(entries_.size()));
  for (const auto& [key, entry] : entries_) {
    index.U16(static_cast<std::uint16_t>(key.size()));
    index.Bytes(std::span(reinterpret_cast<const std::uint8_t*>(key.data()), key.size()));
    index.U32(entry.block);
    index.U32(entry.offset);
    index.U32(entry.size);
  }
  if (raw_index.size() > kMoonLargestIndexBytes) {
    return Fail(ErrorCode::kInvalidArgument,
                "index de " + std::to_string(raw_index.size()) + " octets");
  }
  auto stored_index = detail::CompressZstd(raw_index, options_.zstd_level);
  if (!stored_index) {
    return std::unexpected(stored_index.error());
  }

  std::vector<std::uint8_t> header_bytes;
  core::ByteWriter header(header_bytes);
  header.Bytes(std::span(reinterpret_cast<const std::uint8_t*>(kMoonSignature.data()),
                         kMoonSignature.size()));
  header.U32(kMoonVersion);
  header.U32(0);
  header.U64(sink_.size());
  header.U32(static_cast<std::uint32_t>(stored_index->size()));
  header.U32(static_cast<std::uint32_t>(raw_index.size()));
  if (auto appended = sink_.Append(*stored_index); !appended) {
    return std::unexpected(appended.error());
  }
  return sink_.Overwrite(0, header_bytes);
}

}  // namespace

Result<MoonWriteReport> WriteMoonArchive(std::span<const std::string> names,
                                         const MoonFileReader& read,
                                         const MoonWriteOptions& options, core::ByteSink& sink) {
  Writer writer(read, options, sink);
  return writer.Write(names);
}

}  // namespace ro::formats
