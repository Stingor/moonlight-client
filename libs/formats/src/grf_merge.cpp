#include "ro/formats/grf_merge.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ro/formats/grf.h"
#include "ro/formats/grf_writer.h"
#include "ro/formats/moon_archive.h"

namespace ro::formats {
namespace {

using core::ErrorCode;
using core::Fail;
using core::Result;

constexpr std::uint32_t kGrfMajorVersion2 = 2;

// L'EFFET FINAL D'UNE SUITE DE CHANGEMENTS, chemin par chemin : l'indice du
// dernier.
struct FinalChanges {
  std::unordered_map<std::string, std::size_t> last_change_by_path;
  // Les indices retenus, dans l'ordre des changements.
  std::vector<std::size_t> ordered_changes;
};

[[nodiscard]] FinalChanges CollectFinalChanges(std::span<const std::string_view> paths) {
  FinalChanges changes;
  std::vector<std::string> normalized_paths;
  normalized_paths.reserve(paths.size());
  for (std::size_t change_index = 0; change_index < paths.size(); ++change_index) {
    normalized_paths.push_back(NormalizeGrfPath(paths[change_index]));
    changes.last_change_by_path.insert_or_assign(normalized_paths.back(), change_index);
  }
  for (std::size_t change_index = 0; change_index < paths.size(); ++change_index) {
    if (changes.last_change_by_path.at(normalized_paths[change_index]) == change_index) {
      changes.ordered_changes.push_back(change_index);
    }
  }
  return changes;
}

// Recopie les fichiers de l'ancienne archive que les changements ne touchent pas.
[[nodiscard]] Result<void> CopyUntouched(core::ByteSource& previous, const GrfListing& listing,
                                         const FinalChanges& changes, GrfWriter& writer,
                                         GrfMergeReport& report) {
  for (const GrfListedEntry& file : listing.files) {
    if (changes.last_change_by_path.contains(NormalizeGrfPath(file.name))) {
      continue;
    }
    const std::uint64_t data_at = kGrfHeaderSize + file.entry.data_offset;
    if (data_at > previous.size()) {
      return Fail(ErrorCode::kCorruptData, file.name + " : données au-delà de l'archive");
    }
    const std::uint64_t readable =
        std::min<std::uint64_t>(file.entry.aligned_size, previous.size() - data_at);
    auto bytes = previous.ReadBlock(data_at, readable);
    if (!bytes) {
      return std::unexpected(bytes.error());
    }
    if (auto added = writer.AddRaw(file.name, file.entry, *bytes); !added) {
      return added;
    }
    ++report.kept_files;
  }
  return {};
}

// Compte un changement dans le rapport, selon que l'ancienne archive avait
// déjà le chemin.
void CountChange(bool was_there, bool is_removed, GrfMergeReport& report) {
  if (is_removed) {
    report.removed_files += was_there ? 1 : 0;
  } else if (was_there) {
    ++report.replaced_files;
  } else {
    ++report.added_files;
  }
}

// Écrit le changement `change_index` dans l'archive nouvelle.
using WriteChange = std::function<Result<void>(std::size_t change_index, GrfWriter& writer)>;

// LA FUSION, quelle que soit l'origine des changements : `paths` les nomme
// dans l'ordre, `is_removed` dit lesquels retirent, `write` pose les autres.
[[nodiscard]] Result<GrfMergeReport> Merge(std::span<const std::string_view> paths,
                                           const std::function<bool(std::size_t)>& is_removed,
                                           const WriteChange& write, core::ByteSource* previous,
                                           core::ByteSink& merged) {
  const FinalChanges changes = CollectFinalChanges(paths);
  std::optional<GrfListing> listing;
  std::unordered_set<std::string> previous_paths;
  if (previous != nullptr) {
    // Un `.moon` ne se réécrit jamais chez le joueur (ADR 0164) : ses patchs
    // vont dans `data\` ou dans un GRF, et se replient à la publication.
    if (HasMoonSignature(*previous)) {
      return Fail(ErrorCode::kUnsupportedVersion,
                  "une archive .moon ne reçoit pas de patch : la fusion doit viser un GRF");
    }
    auto listed = ListGrfEntries(*previous);
    if (!listed) {
      return std::unexpected(listed.error());
    }
    if ((listed->version >> 8) != kGrfMajorVersion2) {
      return Fail(ErrorCode::kUnsupportedVersion, "seule une archive GRF 2.0 se réécrit");
    }
    for (const GrfListedEntry& file : listed->files) {
      previous_paths.insert(NormalizeGrfPath(file.name));
    }
    listing = std::move(*listed);
  }

  auto writer = GrfWriter::Begin(merged);
  if (!writer) {
    return std::unexpected(writer.error());
  }
  GrfMergeReport report;
  if (listing.has_value()) {
    if (auto copied = CopyUntouched(*previous, *listing, changes, *writer, report); !copied) {
      return std::unexpected(copied.error());
    }
  }
  for (const std::size_t change_index : changes.ordered_changes) {
    const bool removes = is_removed(change_index);
    if (!removes) {
      if (auto written = write(change_index, *writer); !written) {
        return std::unexpected(written.error());
      }
    }
    CountChange(previous_paths.contains(NormalizeGrfPath(paths[change_index])), removes, report);
  }
  if (auto finished = writer->Finish(); !finished) {
    return std::unexpected(finished.error());
  }
  return report;
}

}  // namespace

Result<GrfMergeReport> MergeThorIntoGrf(ThorArchive& patch, core::ByteSource* previous,
                                        core::ByteSink& merged) {
  const std::span<const ThorEntry> entries = patch.entries();
  std::vector<std::string_view> paths;
  paths.reserve(entries.size());
  for (const ThorEntry& entry : entries) {
    paths.emplace_back(entry.path);
  }
  return Merge(
      paths, [&](std::size_t entry_index) { return entries[entry_index].is_removed; },
      [&](std::size_t entry_index, GrfWriter& writer) -> Result<void> {
        const ThorEntry& entry = entries[entry_index];
        if (auto proven = patch.Read(entry); !proven) {
          return std::unexpected(proven.error());
        }
        auto stream = patch.ReadCompressed(entry);
        if (!stream) {
          return std::unexpected(stream.error());
        }
        return writer.AddCompressed(entry.path, *stream, entry.real_size);
      },
      previous, merged);
}

Result<GrfMergeReport> MergeFilesIntoGrf(std::span<const GrfFileChange> changes,
                                         core::ByteSource* previous, core::ByteSink& merged) {
  std::vector<std::string_view> paths;
  paths.reserve(changes.size());
  for (const GrfFileChange& change : changes) {
    if (!change.is_removed && !change.read_content) {
      return Fail(ErrorCode::kInvalidArgument, change.path + " : fichier sans contenu");
    }
    paths.emplace_back(change.path);
  }
  return Merge(
      paths, [&](std::size_t change_index) { return changes[change_index].is_removed; },
      [&](std::size_t change_index, GrfWriter& writer) -> Result<void> {
        const GrfFileChange& change = changes[change_index];
        auto content = change.read_content();
        if (!content) {
          return Fail(content.error().code, change.path + " : " + content.error().detail);
        }
        return writer.AddFile(change.path, *content);
      },
      previous, merged);
}

}  // namespace ro::formats
