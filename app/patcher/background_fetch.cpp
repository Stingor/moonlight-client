#include "patcher/background_fetch.h"

#include <algorithm>
#include <fstream>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/sha256.h"
#include "ro/core/utf8_path.h"

#include "patcher/archive_replacement.h"
#include "patcher/background_manifest.h"
#include "patcher/mirror_cache.h"

namespace moonclient::patcher {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

constexpr std::uint64_t kMillisecondsPerSecond = 1000;
constexpr std::uint64_t kBytesPerKibibyte = 1024;
constexpr std::uint64_t kBytesPerMebibyte = 1024U * 1024U;
// Le manifeste d'arrière-plan ne liste que quelques archives.
constexpr std::uint64_t kManifestLimitBytes = 1024U * 1024U;
constexpr std::size_t kHashChunkBytes = 1024U * 1024U;
// Le journal note l'avancée d'un téléchargement par dixièmes.
constexpr std::uint64_t kProgressSteps = 10;

enum class Standing : std::uint8_t { kInPlace, kReady };

[[nodiscard]] std::chrono::milliseconds SinceStart(std::chrono::steady_clock::time_point started) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                               started);
}

[[nodiscard]] std::int64_t WriteTicksOf(const std::filesystem::path& path,
                                        std::error_code& failed) {
  return static_cast<std::int64_t>(
      std::filesystem::last_write_time(path, failed).time_since_epoch().count());
}

[[nodiscard]] MirrorCache ReadBackgroundCache(const std::filesystem::path& install_root) {
  std::ifstream file(install_root / kBackgroundCacheFileName, std::ios::binary);
  if (!file) {
    return {};
  }
  std::ostringstream all;
  all << file.rdbuf();
  return ParseMirrorCache(all.str());
}

void WriteBackgroundCache(const std::filesystem::path& install_root, const MirrorCache& cache) {
  if (auto saved = ro::core::WriteFileAtomically(install_root / kBackgroundCacheFileName,
                                                 FormatMirrorCache(cache));
      !saved) {
    // Sans le cache, la passe suivante relit l'archive : plus lent, pas faux.
    ro::core::LogWarning("arrière-plan : cache non enregistré — {}",
                         ro::core::Describe(saved.error()));
  }
}

void RemoveQuietly(const std::filesystem::path& path) {
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

// LE MANIFESTE D'ARRIÈRE-PLAN du premier miroir qui répond, et dans
// `chosen_manifest_url` l'adresse de son manifeste. Vide quand ce miroir ne
// publie rien en arrière-plan.
[[nodiscard]] Result<std::vector<BackgroundFile>> FetchBackgroundManifest(
    const PatcherConfig& config, PatchFetcher& fetcher, std::string& chosen_manifest_url,
    std::stop_token stop) {
  std::string failures;
  for (const PatchMirror& mirror : config.mirrors) {
    if (mirror.manifest_url.empty()) {
      continue;
    }
    auto text =
        fetcher.FetchText(BackgroundManifestUrl(mirror.manifest_url), kManifestLimitBytes, stop);
    if (!text) {
      failures += "\n  " + mirror.name + " : " + ro::core::Describe(text.error());
      continue;
    }
    // Un serveur qui ne connaît pas l'arrière-plan rend le manifeste ordinaire.
    if (!std::string_view(*text).starts_with(kBackgroundManifestHeader)) {
      ro::core::LogInfo("arrière-plan : {} ne publie rien en arrière-plan", mirror.name);
      return std::vector<BackgroundFile>();
    }
    chosen_manifest_url = mirror.manifest_url;
    return ParseBackgroundManifest(*text, config.default_grf);
  }
  return Fail(ErrorCode::kIoFailure, "aucun miroir n'a répondu :" + failures);
}

// L'ARCHIVE EST-ELLE DÉJÀ EN PLACE, à l'empreinte du manifeste ?
[[nodiscard]] Result<bool> IsInPlace(const std::filesystem::path& install_root,
                                     const BackgroundFile& file, MirrorCache& cache,
                                     const PauseFor& pause, std::stop_token stop) {
  const std::filesystem::path path = install_root / file.name;
  std::error_code failed;
  if (!std::filesystem::is_regular_file(path, failed) ||
      std::filesystem::file_size(path, failed) != file.size_bytes || failed) {
    return false;
  }
  const std::int64_t write_ticks = WriteTicksOf(path, failed);
  if (failed) {
    return false;
  }
  const auto known = cache.find(file.name);
  if (known != cache.end() && known->second.size_bytes == file.size_bytes &&
      known->second.write_ticks == write_ticks) {
    return known->second.sha256_hex == file.sha256_hex;
  }
  auto digest = PacedSha256OfFile(path, kBackgroundHashBytesPerSecond, pause, stop);
  if (!digest) {
    return std::unexpected(digest.error());
  }
  cache.insert_or_assign(file.name, KnownFile{file.size_bytes, write_ticks, *digest});
  return *digest == file.sha256_hex;
}

// L'ARCHIVE ATTEND-ELLE DÉJÀ LE LANCEMENT SUIVANT ? Une archive prête qui ne
// correspond plus au manifeste s'efface ; une fiche dont seuls les
// remplacements ont changé se réécrit.
[[nodiscard]] bool IsReady(const BackgroundPaths& paths, const BackgroundFile& file,
                           std::string_view default_grf) {
  std::error_code failed;
  if (!std::filesystem::exists(paths.ready, failed)) {
    return false;
  }
  auto note = ReadBackgroundNote(paths.ready_note, default_grf);
  const bool same_bytes = note.has_value() && note->sha256_hex == file.sha256_hex &&
                          note->size_bytes == file.size_bytes &&
                          std::filesystem::file_size(paths.ready, failed) == file.size_bytes &&
                          !failed;
  if (!same_bytes) {
    RemoveQuietly(paths.ready);
    RemoveQuietly(paths.ready_note);
    return false;
  }
  if (*note != file) {
    if (auto written = WriteBackgroundNote(paths.ready_note, file); !written) {
      ro::core::LogWarning("arrière-plan : {}", ro::core::Describe(written.error()));
    }
  }
  return true;
}

// TÉLÉCHARGE L'ARCHIVE, en reprenant ce qui est déjà reçu, la vérifie, et la
// laisse prête.
[[nodiscard]] Result<void> Download(const PatchRunSettings& settings, const BackgroundFile& file,
                                    const BackgroundPaths& paths, const std::string& url,
                                    PatchFetcher& fetcher, BackgroundProgressBoard& board,
                                    const PauseFor& pause, std::stop_token stop) {
  // ⚠ UN PARTIEL NE SE REPREND QUE POUR LA MÊME EMPREINTE : le serveur a pu
  // publier une autre archive sous le même nom.
  auto partial_note = ReadBackgroundNote(paths.partial_note, settings.config.default_grf);
  if (!partial_note || partial_note->sha256_hex != file.sha256_hex ||
      partial_note->size_bytes != file.size_bytes) {
    RemoveQuietly(paths.partial);
    if (auto written = WriteBackgroundNote(paths.partial_note, file); !written) {
      return written;
    }
  }
  std::error_code failed;
  const std::uint64_t held_bytes = std::filesystem::exists(paths.partial, failed)
                                       ? std::filesystem::file_size(paths.partial, failed)
                                       : 0;
  if (failed || held_bytes > file.size_bytes) {
    RemoveQuietly(paths.partial);
    return Fail(ErrorCode::kCorruptData, file.name + " : partiel illisible, il repart de zéro");
  }
  const std::uint64_t missing_bytes = file.size_bytes - held_bytes;
  const std::filesystem::space_info space = std::filesystem::space(settings.install_root, failed);
  if (failed || space.available < missing_bytes + kBackgroundSpaceMarginBytes) {
    return Fail(ErrorCode::kIoFailure, file.name + " : pas assez de place sur le disque (" +
                                           std::to_string(missing_bytes / kBytesPerMebibyte) +
                                           " Mio à recevoir)");
  }
  ro::core::LogInfo("arrière-plan : {} — {} Mio à recevoir sur {}", file.name,
                    missing_bytes / kBytesPerMebibyte, file.size_bytes / kBytesPerMebibyte);
  board.Publish({BackgroundPhase::kDownloading, file.name, held_bytes, file.size_bytes});

  const std::uint64_t bytes_per_second =
      settings.config.background_kib_per_second * kBytesPerKibibyte;
  const auto started = std::chrono::steady_clock::now();
  std::uint64_t logged_step =
      (held_bytes * kProgressSteps) / std::max<std::uint64_t>(file.size_bytes, 1);
  const FetchProgressSink on_progress = [&](const FetchProgress& progress) {
    board.Publish({BackgroundPhase::kDownloading, file.name, held_bytes + progress.received_bytes,
                   file.size_bytes});
    const std::uint64_t step = ((held_bytes + progress.received_bytes) * kProgressSteps) /
                               std::max<std::uint64_t>(file.size_bytes, 1);
    if (step > logged_step) {
      logged_step = step;
      ro::core::LogInfo("arrière-plan : {} reçu à {} %", file.name, step * kProgressSteps);
    }
    if (bytes_per_second != 0) {
      if (const auto delay =
              PaceDelay(progress.received_bytes, SinceStart(started), bytes_per_second);
          delay.count() > 0) {
        pause(delay, stop);
      }
    }
  };
  if (auto received =
          fetcher.FetchRemainder(url, paths.partial, file.size_bytes, on_progress, stop);
      !received) {
    return received;
  }

  // LA VÉRIFICATION SE MONTRE : à 100 % reçus, le joueur croirait l'archive
  // prête et fermerait le jeu pendant la relecture, qui reprendrait de zéro.
  board.Publish({BackgroundPhase::kVerifying, file.name, 0, file.size_bytes});
  ro::core::LogInfo("arrière-plan : {} reçu, vérification de son empreinte", file.name);
  auto digest = PacedSha256OfFile(
      paths.partial, kBackgroundHashBytesPerSecond, pause, stop, [&](std::uint64_t read_bytes) {
        board.Publish({BackgroundPhase::kVerifying, file.name, read_bytes, file.size_bytes});
      });
  if (!digest) {
    return std::unexpected(digest.error());
  }
  if (*digest != file.sha256_hex) {
    RemoveQuietly(paths.partial);
    RemoveQuietly(paths.partial_note);
    return Fail(
        ErrorCode::kCorruptData,
        file.name + " : l'empreinte reçue ne correspond pas au manifeste (" + *digest + ")");
  }
  // 🔴 LA FICHE AVANT LE FICHIER : qui voit `.ready` voit aussi sa fiche.
  if (auto written = WriteBackgroundNote(paths.ready_note, file); !written) {
    return written;
  }
  std::filesystem::rename(paths.partial, paths.ready, failed);
  if (failed) {
    return Fail(ErrorCode::kIoFailure, file.name + " : " + failed.message());
  }
  RemoveQuietly(paths.partial_note);
  ro::core::LogInfo("arrière-plan : {} reçu et vérifié, en place au prochain lancement", file.name);
  return {};
}

[[nodiscard]] Result<Standing> BringOne(const PatchRunSettings& settings,
                                        const BackgroundFile& file, const std::string& manifest_url,
                                        MirrorCache& cache, PatchFetcher& fetcher,
                                        BackgroundProgressBoard& board, const PauseFor& pause,
                                        std::stop_token stop) {
  auto in_place = IsInPlace(settings.install_root, file, cache, pause, stop);
  if (!in_place) {
    return std::unexpected(in_place.error());
  }
  if (*in_place) {
    return Standing::kInPlace;
  }
  const BackgroundPaths paths = BackgroundPathsOf(settings.install_root, file.name);
  if (IsReady(paths, file, settings.config.default_grf)) {
    return Standing::kReady;
  }
  if (auto downloaded = Download(settings, file, paths, BackgroundFileUrl(manifest_url, file.name),
                                 fetcher, board, pause, stop);
      !downloaded) {
    return std::unexpected(downloaded.error());
  }
  return Standing::kReady;
}

}  // namespace

std::chrono::milliseconds PaceDelay(std::uint64_t moved_bytes, std::chrono::milliseconds elapsed,
                                    std::uint64_t bytes_per_second) {
  if (bytes_per_second == 0) {
    return std::chrono::milliseconds(0);
  }
  const std::uint64_t due_ms = (moved_bytes * kMillisecondsPerSecond) / bytes_per_second;
  const auto spent_ms = static_cast<std::uint64_t>(std::max<std::int64_t>(elapsed.count(), 0));
  return std::chrono::milliseconds(due_ms > spent_ms ? due_ms - spent_ms : 0);
}

Result<std::string> PacedSha256OfFile(const std::filesystem::path& path,
                                      std::uint64_t bytes_per_second, const PauseFor& pause,
                                      std::stop_token stop, const HashProgressSink& on_progress) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return Fail(ErrorCode::kIoFailure, "impossible de relire " + ro::core::Utf8FromPath(path));
  }
  ro::core::Sha256 hasher;
  std::vector<char> chunk(kHashChunkBytes);
  std::uint64_t read_bytes = 0;
  const auto started = std::chrono::steady_clock::now();
  while (file) {
    if (stop.stop_requested()) {
      return Fail(ErrorCode::kIoFailure, "relecture interrompue");
    }
    file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const auto read = static_cast<std::size_t>(file.gcount());
    hasher.Update(std::span(reinterpret_cast<const std::uint8_t*>(chunk.data()), read));
    read_bytes += read;
    if (on_progress) {
      on_progress(read_bytes);
    }
    if (const auto delay = PaceDelay(read_bytes, SinceStart(started), bytes_per_second);
        delay.count() > 0) {
      pause(delay, stop);
    }
  }
  if (file.bad()) {
    return Fail(ErrorCode::kIoFailure, "lecture interrompue de " + ro::core::Utf8FromPath(path));
  }
  return ro::core::Sha256::ToHex(hasher.Finish());
}

Result<BackgroundPassOutcome> RunBackgroundPass(const PatchRunSettings& settings,
                                                PatchFetcher& fetcher,
                                                BackgroundProgressBoard& board,
                                                const PauseFor& pause, std::stop_token stop) {
  // CE QUE LA PASSE LAISSE AU TABLEAU, quelle qu'en soit l'issue : l'archive
  // qui attend le lancement, ou rien.
  BackgroundProgress last_ready;
  struct LeaveBoard {
    BackgroundProgressBoard& board;
    const BackgroundProgress& last_ready;
    ~LeaveBoard() { board.Publish(last_ready); }
  } leave_board{board, last_ready};

  std::string manifest_url;
  auto files = FetchBackgroundManifest(settings.config, fetcher, manifest_url, stop);
  if (!files) {
    return std::unexpected(files.error());
  }
  BackgroundPassOutcome outcome;
  if (files->empty()) {
    return outcome;
  }
  std::error_code ignored;
  std::filesystem::create_directories(settings.install_root / kDownloadFolderName, ignored);
  MirrorCache cache = ReadBackgroundCache(settings.install_root);
  std::optional<ro::core::Error> first_failure;
  for (const BackgroundFile& file : *files) {
    if (stop.stop_requested()) {
      break;
    }
    auto standing = BringOne(settings, file, manifest_url, cache, fetcher, board, pause, stop);
    if (!standing) {
      ro::core::LogWarning("arrière-plan : {}", ro::core::Describe(standing.error()));
      first_failure = first_failure.value_or(standing.error());
      continue;
    }
    if (*standing == Standing::kInPlace) {
      ++outcome.in_place;
      continue;
    }
    ++outcome.ready;
    last_ready = {BackgroundPhase::kReady, file.name, file.size_bytes, file.size_bytes};
  }
  WriteBackgroundCache(settings.install_root, cache);
  if (stop.stop_requested()) {
    return Fail(ErrorCode::kIoFailure, "arrière-plan interrompu");
  }
  if (first_failure.has_value()) {
    return std::unexpected(*first_failure);
  }
  return outcome;
}

}  // namespace moonclient::patcher
