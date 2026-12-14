#include "patcher/grf_folder_sync.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "ro/core/byte_source.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/sha256.h"
#include "ro/core/utf8_path.h"
#include "ro/formats/grf.h"
#include "ro/formats/grf_merge.h"

#include "patcher/grf_folder_manifest.h"
#include "patcher/install_path.h"
#include "patcher/mirror_cache.h"

namespace moonclient::patcher {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

// Ce qu'un manifeste peut peser : une ligne d'une centaine d'octets par
// fichier, pour des dizaines de milliers de fichiers.
constexpr std::uint64_t kManifestLimitBytes = 16U * 1024U * 1024U;
// Le sous-dossier des téléchargements où les fichiers attendent la fusion.
constexpr std::string_view kGrfDownloadFolderName = "grf";
constexpr std::string_view kGrfDownloadSuffix = ".download";

// La taille et la date d'un fichier : ce qui dit qu'il n'a pas bougé.
struct FileIdentity {
  std::uint64_t size_bytes = 0;
  std::int64_t write_ticks = 0;
};

[[nodiscard]] std::optional<FileIdentity> IdentityOf(const std::filesystem::path& path) {
  std::error_code failed;
  const std::uint64_t size_bytes = std::filesystem::file_size(path, failed);
  if (failed) {
    return std::nullopt;
  }
  const auto written = std::filesystem::last_write_time(path, failed);
  if (failed) {
    return std::nullopt;
  }
  return FileIdentity{size_bytes, static_cast<std::int64_t>(written.time_since_epoch().count())};
}

[[nodiscard]] MirrorCache ReadGrfFolderCache(const std::filesystem::path& install_root) {
  std::ifstream file(install_root / kGrfFolderCacheFileName, std::ios::binary);
  if (!file) {
    return {};
  }
  std::ostringstream all;
  all << file.rdbuf();
  return ParseMirrorCache(all.str());
}

void WriteGrfFolderCache(const std::filesystem::path& install_root, const MirrorCache& cache) {
  if (auto saved = ro::core::WriteFileAtomically(install_root / kGrfFolderCacheFileName,
                                                 FormatMirrorCache(cache));
      !saved) {
    // Sans le cache, le prochain lancement relit l'archive : plus lent, pas faux.
    ro::core::LogWarning("patcher : cache du dossier GRF non enregistré — {}",
                         ro::core::Describe(saved.error()));
  }
}

[[nodiscard]] std::string Sha256Of(std::span<const std::uint8_t> bytes) {
  return ro::core::Sha256::ToHex(ro::core::Sha256::Hash(bytes));
}

// Ce que le cache retient d'un chemin à jour : l'empreinte d'un fichier, ou la
// marque d'un chemin retiré.
[[nodiscard]] std::string ExpectedDigestOf(const GrfFolderEntry& entry) {
  return entry.is_removed ? std::string(kGrfFolderAbsentDigest) : entry.sha256_hex;
}

// CE QUE LA PASSE DOIT FAIRE : les fichiers à ranger et les chemins à retirer,
// par leur rang dans le manifeste.
struct GrfFolderWork {
  std::vector<std::size_t> stale_files;
  std::vector<std::size_t> removals;
};

// Compare le manifeste à l'archive. Ce qu'on apprend des fichiers en chemin
// s'inscrit dans `fresh_cache`.
[[nodiscard]] Result<GrfFolderWork> CompareWithArchive(
    const std::vector<GrfFolderEntry>& entries, const std::filesystem::path& grf_path,
    const std::optional<FileIdentity>& grf_identity, const MirrorCache& known_cache,
    MirrorCache& fresh_cache, std::stop_token stop) {
  GrfFolderWork work;
  std::optional<ro::formats::GrfArchive> archive;
  if (grf_identity.has_value()) {
    auto opened = ro::formats::GrfArchive::OpenFile(grf_path);
    if (!opened) {
      return Fail(opened.error().code,
                  ro::core::Utf8FromPath(grf_path) + " : " + opened.error().detail);
    }
    archive = std::move(*opened);
  }
  for (std::size_t rank = 0; rank < entries.size(); ++rank) {
    if (stop.stop_requested()) {
      return Fail(ErrorCode::kIoFailure, "vérification interrompue");
    }
    const GrfFolderEntry& entry = entries[rank];
    const ro::formats::GrfEntry* found =
        archive.has_value() ? archive->Find(entry.grf_path) : nullptr;
    if (entry.is_removed) {
      if (found != nullptr) {
        work.removals.push_back(rank);
      } else if (grf_identity.has_value()) {
        fresh_cache.insert_or_assign(entry.relative_path,
                                     KnownFile{grf_identity->size_bytes, grf_identity->write_ticks,
                                               ExpectedDigestOf(entry)});
      }
      continue;
    }
    if (found == nullptr || found->real_size != entry.size_bytes) {
      work.stale_files.push_back(rank);
      continue;
    }
    std::string sha256_hex;
    const auto known = known_cache.find(entry.relative_path);
    if (known != known_cache.end() && known->second.size_bytes == grf_identity->size_bytes &&
        known->second.write_ticks == grf_identity->write_ticks) {
      sha256_hex = known->second.sha256_hex;
    } else {
      // Une entrée illisible — chiffrée, abîmée — se remplace.
      auto content = archive->Read(*found, entry.grf_path);
      if (!content) {
        work.stale_files.push_back(rank);
        continue;
      }
      sha256_hex = Sha256Of(*content);
    }
    if (sha256_hex != entry.sha256_hex) {
      work.stale_files.push_back(rank);
      continue;
    }
    fresh_cache.insert_or_assign(
        entry.relative_path,
        KnownFile{grf_identity->size_bytes, grf_identity->write_ticks, std::move(sha256_hex)});
  }
  return work;
}

// Le contenu d'un fichier reçu, lu au moment de la fusion.
[[nodiscard]] ro::formats::GrfContentReader ReaderOf(std::filesystem::path received) {
  return [received = std::move(received)]() -> Result<std::vector<std::uint8_t>> {
    auto source = ro::core::FileByteSource::Open(received);
    if (!source) {
      return std::unexpected(source.error());
    }
    return (*source)->ReadBlock(0, (*source)->size());
  };
}

}  // namespace

Result<std::vector<GrfFolderEntry>> FetchGrfFolderManifest(const PatcherConfig& config,
                                                           PatchFetcher& fetcher,
                                                           std::string& chosen_manifest_url,
                                                           std::stop_token stop) {
  std::string failures;
  for (const PatchMirror& mirror : config.mirrors) {
    if (mirror.manifest_url.empty()) {
      continue;
    }
    auto text =
        fetcher.FetchText(GrfFolderManifestUrl(mirror.manifest_url), kManifestLimitBytes, stop);
    if (!text) {
      ro::core::LogWarning("patcher : dossier GRF de {} injoignable — {}", mirror.name,
                           ro::core::Describe(text.error()));
      failures += "\n  " + mirror.name + " : " + ro::core::Describe(text.error());
      continue;
    }
    // Un serveur qui ne connaît pas le dossier GRF rend le manifeste ordinaire.
    if (!std::string_view(*text).starts_with(kGrfFolderManifestHeader)) {
      ro::core::LogInfo("patcher : {} ne publie pas de dossier GRF", mirror.name);
      return std::vector<GrfFolderEntry>();
    }
    auto entries = ParseGrfFolderManifest(*text);
    if (!entries) {
      return Fail(entries.error().code, mirror.name + " : " + entries.error().detail);
    }
    ro::core::LogInfo("patcher : dossier GRF de {} ({} chemin(s))", mirror.name, entries->size());
    chosen_manifest_url = mirror.manifest_url;
    return entries;
  }
  return Fail(ErrorCode::kIoFailure, "aucun miroir n'a publié de dossier GRF :" + failures);
}

bool GrfFolderHasNewer(const std::vector<GrfFolderEntry>& entries,
                       const PatchRunSettings& settings) {
  if (entries.empty() || settings.config.default_grf.empty()) {
    return false;
  }
  auto grf_path = InstallPathOf(settings.install_root, settings.config.default_grf);
  if (!grf_path) {
    return false;
  }
  const std::optional<FileIdentity> grf_identity = IdentityOf(*grf_path);
  if (!grf_identity.has_value()) {
    return false;
  }
  const MirrorCache cache = ReadGrfFolderCache(settings.install_root);
  const auto describes_archive = [&](const KnownFile& known) {
    return known.size_bytes == grf_identity->size_bytes &&
           known.write_ticks == grf_identity->write_ticks;
  };
  // Une archive qu'aucune ligne du cache ne décrit a bougé depuis : rien de sûr.
  if (std::ranges::none_of(cache,
                           [&](const auto& line) { return describes_archive(line.second); })) {
    return false;
  }
  return std::ranges::any_of(entries, [&](const GrfFolderEntry& entry) {
    const auto known = cache.find(entry.relative_path);
    return known == cache.end() || !describes_archive(known->second) ||
           known->second.sha256_hex != ExpectedDigestOf(entry);
  });
}

Result<GrfFolderOutcome> SyncGrfFolder(const PatchRunSettings& settings, PatchFetcher& fetcher,
                                       PatchProgressBoard& board, PatchProgress& progress,
                                       std::stop_token stop) {
  GrfFolderOutcome outcome;
  if (std::ranges::none_of(settings.config.mirrors, [](const PatchMirror& mirror) {
        return !mirror.manifest_url.empty();
      })) {
    return outcome;
  }
  progress = PatchProgress{};
  progress.phase = PatchPhase::kListing;
  board.Publish(progress);
  std::string manifest_url;
  auto entries = FetchGrfFolderManifest(settings.config, fetcher, manifest_url, stop);
  if (!entries) {
    return std::unexpected(entries.error());
  }
  if (entries->empty()) {
    return outcome;
  }
  if (settings.config.default_grf.empty()) {
    return Fail(ErrorCode::kInvalidArgument,
                "le serveur publie un dossier GRF, mais moonclient.yml ne nomme pas default_grf");
  }
  auto grf_path = InstallPathOf(settings.install_root, settings.config.default_grf);
  if (!grf_path) {
    return std::unexpected(grf_path.error());
  }
  std::optional<FileIdentity> grf_identity = IdentityOf(*grf_path);

  const MirrorCache known_cache = ReadGrfFolderCache(settings.install_root);
  MirrorCache fresh_cache;
  auto work = CompareWithArchive(*entries, *grf_path, grf_identity, known_cache, fresh_cache, stop);
  if (!work) {
    return std::unexpected(work.error());
  }
  ro::core::LogInfo("patcher : dossier GRF, {} fichier(s) à ranger et {} à retirer sur {}",
                    work->stale_files.size(), work->removals.size(), entries->size());
  if (work->stale_files.empty() && work->removals.empty()) {
    if (fresh_cache != known_cache) {
      WriteGrfFolderCache(settings.install_root, fresh_cache);
    }
    return outcome;
  }
  if (!grf_identity.has_value() && !settings.config.create_grf) {
    return Fail(ErrorCode::kNotFound,
                ro::core::Utf8FromPath(*grf_path) + " : archive à enrichir absente");
  }

  const std::filesystem::path download_folder =
      settings.install_root / kDownloadFolderName / kGrfDownloadFolderName;
  std::error_code failed;
  std::filesystem::create_directories(download_folder, failed);
  // Les fichiers reçus ne survivent pas à la passe, quelle qu'en soit l'issue.
  struct Discard {
    const std::filesystem::path& folder;
    ~Discard() {
      std::error_code ignored;
      std::filesystem::remove_all(folder, ignored);
    }
  } discard{download_folder};

  std::vector<ro::formats::GrfFileChange> changes;
  changes.reserve(work->stale_files.size() + work->removals.size());
  progress.patch_count = work->stale_files.size();
  for (const std::size_t rank : work->stale_files) {
    if (stop.stop_requested()) {
      return Fail(ErrorCode::kIoFailure, "téléchargement interrompu");
    }
    const GrfFolderEntry& entry = (*entries)[rank];
    ++progress.patch_number;
    progress.archive_name = entry.relative_path;
    progress.phase = PatchPhase::kDownloading;
    progress.download = FetchProgress{};
    board.Publish(progress);
    std::filesystem::path received = download_folder / std::to_string(rank);
    received += kGrfDownloadSuffix;
    auto fetched = fetcher.FetchToFile(
        GrfFolderFileUrl(manifest_url, entry.relative_path), received, entry.size_bytes,
        [&](const FetchProgress& download) {
          progress.download = download;
          board.Publish(progress);
        },
        stop);
    if (!fetched) {
      return Fail(fetched.error().code, entry.relative_path + " : " + fetched.error().detail);
    }
    auto digest = Sha256OfFile(received);
    if (!digest) {
      return std::unexpected(digest.error());
    }
    if (*digest != entry.sha256_hex) {
      return Fail(ErrorCode::kCorruptData,
                  entry.relative_path +
                      " : le fichier reçu ne correspond pas au manifeste (dépôt en cours ?)");
    }
    changes.push_back({.path = entry.grf_path, .read_content = ReaderOf(std::move(received))});
  }
  for (const std::size_t rank : work->removals) {
    changes.push_back({.path = (*entries)[rank].grf_path, .is_removed = true});
  }

  progress.phase = PatchPhase::kApplying;
  progress.archive_name = settings.config.default_grf;
  board.Publish(progress);
  ro::formats::GrfMergeReport report;
  auto written =
      ro::core::WriteFileAtomicallyWith(*grf_path, [&](ro::core::ByteSink& sink) -> Result<void> {
        // ⚠ L'ANCIENNE ARCHIVE SE REFERME ICI, avant le renommage qui la
        // remplace.
        std::unique_ptr<ro::core::FileByteSource> previous;
        if (grf_identity.has_value()) {
          auto opened = ro::core::FileByteSource::Open(*grf_path);
          if (!opened) {
            return std::unexpected(opened.error());
          }
          previous = std::move(*opened);
        }
        auto merged = ro::formats::MergeFilesIntoGrf(changes, previous.get(), sink);
        if (!merged) {
          return std::unexpected(merged.error());
        }
        report = *merged;
        return {};
      });
  if (!written) {
    return Fail(written.error().code, settings.config.default_grf + " : " + written.error().detail);
  }
  outcome.packed_files = work->stale_files.size();
  outcome.removed_files = report.removed_files;
  ro::core::LogInfo(
      "patcher : {} réécrite depuis le dossier GRF — {} ajouté(s), {} remplacé(s), {} retiré(s)",
      settings.config.default_grf, report.added_files, report.replaced_files, report.removed_files);

  // L'archive a changé de taille et de date : tout le cache se réécrit sous
  // sa nouvelle identité.
  if (const std::optional<FileIdentity> rewritten = IdentityOf(*grf_path)) {
    MirrorCache rewritten_cache;
    for (const GrfFolderEntry& entry : *entries) {
      rewritten_cache.insert_or_assign(
          entry.relative_path,
          KnownFile{rewritten->size_bytes, rewritten->write_ticks, ExpectedDigestOf(entry)});
    }
    WriteGrfFolderCache(settings.install_root, rewritten_cache);
  }
  return outcome;
}

}  // namespace moonclient::patcher
