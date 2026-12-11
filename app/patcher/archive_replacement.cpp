#include "patcher/archive_replacement.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>
#include <utility>

#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/utf8_path.h"
#include "ro/vfs/mounted_archive.h"

#include "patcher/patch_run.h"

namespace moonclient::patcher {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

[[nodiscard]] Result<std::string> ReadWholeFile(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return Fail(ErrorCode::kNotFound, "illisible : " + ro::core::Utf8FromPath(path));
  }
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

void RemoveQuietly(const std::filesystem::path& path) {
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

[[nodiscard]] std::filesystem::path WithSuffix(std::filesystem::path path,
                                               std::string_view suffix) {
  path += suffix;
  return path;
}

// L'archive en attente que nomme un fichier `<nom>.ready`, ou rien.
[[nodiscard]] std::string ReadyArchiveName(const std::filesystem::path& candidate) {
  const std::string file_name = ro::core::Utf8FromPath(candidate.filename());
  if (!file_name.ends_with(kBackgroundReadySuffix)) {
    return {};
  }
  std::string name = file_name.substr(0, file_name.size() - kBackgroundReadySuffix.size());
  return IsPlainArchiveName(name) ? name : std::string();
}

// MET EN PLACE UNE ARCHIVE EN ATTENTE, et l'inscrit au registre.
[[nodiscard]] Result<void> InstallOne(const std::filesystem::path& install_root,
                                      const std::string& name, std::string_view default_grf) {
  const BackgroundPaths paths = BackgroundPathsOf(install_root, name);
  auto note = ReadBackgroundNote(paths.ready_note, default_grf);
  if (!note || !SameArchiveName(note->name, name)) {
    RemoveQuietly(paths.ready);
    RemoveQuietly(paths.ready_note);
    return Fail(ErrorCode::kCorruptData, name + " : fiche illisible, le fichier est effacé");
  }
  std::error_code failed;
  if (std::filesystem::file_size(paths.ready, failed) != note->size_bytes || failed) {
    RemoveQuietly(paths.ready);
    RemoveQuietly(paths.ready_note);
    return Fail(ErrorCode::kCorruptData, name + " : taille inattendue, le fichier est effacé");
  }
  // 🔴 L'ARCHIVE S'OUVRE AVANT DE PRENDRE SA PLACE : une archive illisible
  // n'écrase pas celle qui porte déjà son nom, et ne fait rien effacer.
  if (auto opened = ro::vfs::MountedArchive::OpenFile(paths.ready); !opened) {
    RemoveQuietly(paths.ready);
    RemoveQuietly(paths.ready_note);
    return Fail(opened.error().code,
                name + " ne s'ouvre pas, le fichier est effacé : " + opened.error().detail);
  }
  std::filesystem::rename(paths.ready, install_root / name, failed);
  if (failed) {
    return Fail(ErrorCode::kIoFailure,
                name + " : impossible de le mettre en place : " + failed.message());
  }
  if (!note->replaced.empty()) {
    ReplacementRegistry registry = ReadReplacementRegistry(install_root);
    std::erase_if(registry, [&](const ArchiveReplacement& entry) {
      return SameArchiveName(entry.archive, name);
    });
    registry.push_back(ArchiveReplacement{name, note->replaced});
    if (auto written = ro::core::WriteFileAtomically(install_root / kReplacementRegistryFileName,
                                                     FormatReplacementRegistry(registry));
        !written) {
      return written;
    }
  }
  RemoveQuietly(paths.ready_note);
  return {};
}

}  // namespace

ReplacementRegistry ParseReplacementRegistry(std::string_view text) {
  ReplacementRegistry registry;
  std::istringstream lines{std::string(text)};
  std::string line;
  while (std::getline(lines, line)) {
    if (line.ends_with('\r')) {
      line.pop_back();
    }
    std::istringstream words(line);
    std::vector<std::string> names{std::istream_iterator<std::string>(words),
                                   std::istream_iterator<std::string>()};
    // L'archive, puis au moins une remplacée.
    constexpr std::size_t kFewestNames = 2;
    if (names.size() < kFewestNames || !std::ranges::all_of(names, IsPlainArchiveName)) {
      continue;
    }
    ArchiveReplacement entry;
    entry.archive = std::move(names.front());
    entry.replaced.assign(std::make_move_iterator(names.begin() + 1),
                          std::make_move_iterator(names.end()));
    registry.push_back(std::move(entry));
  }
  return registry;
}

std::string FormatReplacementRegistry(const ReplacementRegistry& registry) {
  std::string text;
  for (const ArchiveReplacement& entry : registry) {
    text += entry.archive;
    for (const std::string& replaced : entry.replaced) {
      text += ' ' + replaced;
    }
    text += '\n';
  }
  return text;
}

ReplacementRegistry ReadReplacementRegistry(const std::filesystem::path& install_root) {
  auto text = ReadWholeFile(install_root / kReplacementRegistryFileName);
  return text ? ParseReplacementRegistry(*text) : ReplacementRegistry();
}

ReplacementRegistry ReplacementsInForce(const std::filesystem::path& install_root) {
  ReplacementRegistry registry = ReadReplacementRegistry(install_root);
  std::erase_if(registry, [&](const ArchiveReplacement& entry) {
    std::error_code failed;
    return !std::filesystem::is_regular_file(install_root / entry.archive, failed);
  });
  return registry;
}

std::vector<std::string> ArchivesToMount(std::vector<std::string> configured,
                                         const ReplacementRegistry& registry) {
  for (const ArchiveReplacement& entry : registry) {
    const auto is_replaced = [&](const std::string& name) {
      return std::ranges::any_of(entry.replaced, [&](const std::string& replaced) {
        return SameArchiveName(name, replaced);
      });
    };
    const auto first_replaced = std::ranges::find_if(configured, is_replaced);
    if (first_replaced == configured.end()) {
      continue;
    }
    const bool already_listed = std::ranges::any_of(
        configured, [&](const std::string& name) { return SameArchiveName(name, entry.archive); });
    if (!already_listed) {
      *first_replaced = entry.archive;
    }
    std::erase_if(configured, is_replaced);
  }
  return configured;
}

bool IsReplacedArchive(const ReplacementRegistry& registry, std::string_view name) {
  return std::ranges::any_of(registry, [&](const ArchiveReplacement& entry) {
    return std::ranges::any_of(entry.replaced, [&](const std::string& replaced) {
      return SameArchiveName(name, replaced);
    });
  });
}

BackgroundPaths BackgroundPathsOf(const std::filesystem::path& install_root,
                                  std::string_view name) {
  const std::filesystem::path base =
      install_root / kDownloadFolderName / ro::core::PathFromUtf8(name);
  BackgroundPaths paths;
  paths.partial = WithSuffix(base, kBackgroundPartialSuffix);
  paths.partial_note = WithSuffix(paths.partial, kBackgroundNoteSuffix);
  paths.ready = WithSuffix(base, kBackgroundReadySuffix);
  paths.ready_note = WithSuffix(paths.ready, kBackgroundNoteSuffix);
  return paths;
}

Result<BackgroundFile> ReadBackgroundNote(const std::filesystem::path& note,
                                          std::string_view default_grf) {
  auto text = ReadWholeFile(note);
  if (!text) {
    return std::unexpected(text.error());
  }
  std::string_view line = *text;
  while (line.ends_with('\n') || line.ends_with('\r')) {
    line.remove_suffix(1);
  }
  return ParseBackgroundLine(line, default_grf);
}

Result<void> WriteBackgroundNote(const std::filesystem::path& note, const BackgroundFile& file) {
  return ro::core::WriteFileAtomically(note, FormatBackgroundLine(file) + '\n');
}

std::size_t InstallReadyArchives(const std::filesystem::path& install_root,
                                 std::string_view default_grf) {
  std::vector<std::string> waiting;
  std::error_code failed;
  for (const auto& entry :
       std::filesystem::directory_iterator(install_root / kDownloadFolderName, failed)) {
    if (std::string name = ReadyArchiveName(entry.path()); !name.empty()) {
      waiting.push_back(std::move(name));
    }
  }
  std::size_t installed = 0;
  for (const std::string& name : waiting) {
    if (auto done = InstallOne(install_root, name, default_grf); !done) {
      ro::core::LogWarning("arrière-plan : {}", ro::core::Describe(done.error()));
      continue;
    }
    ++installed;
    ro::core::LogInfo("arrière-plan : {} mise en place", name);
  }
  return installed;
}

void RemoveReplacedArchives(const std::filesystem::path& install_root,
                            const ReplacementRegistry& registry) {
  for (const ArchiveReplacement& entry : registry) {
    std::error_code failed;
    if (!std::filesystem::is_regular_file(install_root / entry.archive, failed)) {
      continue;
    }
    for (const std::string& replaced : entry.replaced) {
      const std::filesystem::path path = install_root / replaced;
      if (!std::filesystem::exists(path, failed)) {
        continue;
      }
      if (std::filesystem::remove(path, failed); failed) {
        ro::core::LogWarning("arrière-plan : {} remplacée par {}, mais pas encore effacée : {}",
                             replaced, entry.archive, failed.message());
        continue;
      }
      ro::core::LogInfo("arrière-plan : {} remplacée par {}, effacée", replaced, entry.archive);
    }
  }
}

}  // namespace moonclient::patcher
