#include "patcher/archive_replacement.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string_view>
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

// ─── La liste `archives:` de moonclient.yml ──────────────────────────────

// La clé de la liste, en tête de ligne : une clé indentée appartiendrait à une
// autre section (`patcher:` a aussi ses `archives`).
constexpr std::string_view kArchivesKeyLine = "archives:";
constexpr std::string_view kUtf8ByteOrderMark = "\xEF\xBB\xBF";

// UNE LIGNE DE LA LISTE : ce qui précède le nom (retrait, tiret, guillemet
// ouvrant), le nom, et ce qui le suit (guillemet fermant, commentaire, fin de
// ligne). Réécrire le nom garde donc tout le reste à l'octet près.
struct ArchiveLine {
  std::size_t line = 0;
  std::string head;
  std::string name;
  std::string tail;
};

struct ArchiveBlock {
  std::vector<std::string> lines;  // le texte, ligne par ligne, fins comprises
  std::vector<ArchiveLine> entries;
};

[[nodiscard]] std::vector<std::string> SplitKeepingEnds(std::string_view text) {
  std::vector<std::string> lines;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::size_t length = end == std::string_view::npos ? text.size() : end + 1;
    lines.emplace_back(text.substr(0, length));
    text.remove_prefix(length);
  }
  return lines;
}

[[nodiscard]] std::string_view WithoutEnd(std::string_view line) {
  while (line.ends_with('\n') || line.ends_with('\r')) {
    line.remove_suffix(1);
  }
  return line;
}

[[nodiscard]] bool IsYamlSpace(char c) { return c == ' ' || c == '\t'; }

[[nodiscard]] std::string_view TrimmedLeft(std::string_view text) {
  while (!text.empty() && IsYamlSpace(text.front())) {
    text.remove_prefix(1);
  }
  return text;
}

// Une ligne `- nom`, `- "nom"  # commentaire`… ou rien : une ligne que l'on ne
// sait pas relire arrête la réécriture, elle ne se devine pas.
[[nodiscard]] std::optional<ArchiveLine> ParseArchiveLine(std::size_t index,
                                                          std::string_view line) {
  const std::string_view body = WithoutEnd(line);
  const std::size_t dash = body.find_first_not_of(" \t");
  constexpr std::size_t kDashAndSpace = 2;
  if (dash == std::string_view::npos || body[dash] != '-' || body.size() < dash + kDashAndSpace ||
      !IsYamlSpace(body[dash + 1])) {
    return std::nullopt;
  }
  std::size_t begin = body.find_first_not_of(" \t", dash + 1);
  if (begin == std::string_view::npos) {
    return std::nullopt;
  }
  // Le commentaire commence à un « # » précédé d'un blanc.
  std::size_t value_end = body.size();
  for (std::size_t at = begin + 1; at < body.size(); ++at) {
    if (body[at] == '#' && IsYamlSpace(body[at - 1])) {
      value_end = at;
      break;
    }
  }
  while (value_end > begin && IsYamlSpace(body[value_end - 1])) {
    --value_end;
  }
  std::size_t end = value_end;
  const char quote = body[begin];
  if (quote == '"' || quote == '\'') {
    constexpr std::size_t kQuotePair = 2;
    if (value_end - begin < kQuotePair || body[value_end - 1] != quote) {
      return std::nullopt;
    }
    ++begin;
    --end;
  }
  std::string name(body.substr(begin, end - begin));
  if (!IsPlainArchiveName(name)) {
    return std::nullopt;
  }
  return ArchiveLine{index, std::string(body.substr(0, begin)), std::move(name),
                     std::string(line.substr(end))};
}

[[nodiscard]] std::optional<ArchiveBlock> ReadArchiveBlock(std::string_view text) {
  ArchiveBlock block;
  block.lines = SplitKeepingEnds(text);
  std::size_t key = block.lines.size();
  for (std::size_t index = 0; index < block.lines.size(); ++index) {
    const std::string_view body = WithoutEnd(block.lines[index]);
    if (!body.starts_with(kArchivesKeyLine)) {
      continue;
    }
    // Une liste en ligne (`archives: [a, b]`) ne se réécrit pas ici.
    const std::string_view rest = TrimmedLeft(body.substr(kArchivesKeyLine.size()));
    if (!rest.empty() && !rest.starts_with('#')) {
      return std::nullopt;
    }
    key = index;
    break;
  }
  if (key == block.lines.size()) {
    return std::nullopt;
  }
  for (std::size_t index = key + 1; index < block.lines.size(); ++index) {
    const std::string_view body = WithoutEnd(block.lines[index]);
    const std::string_view trimmed = TrimmedLeft(body);
    if (trimmed.empty() || trimmed.starts_with('#')) {
      continue;
    }
    // La section suivante commence en tête de ligne ; un tiret en tête de
    // ligne reste une entrée de la liste, que YAML permet sans retrait.
    if (!IsYamlSpace(body.front()) && body.front() != '-') {
      break;
    }
    auto entry = ParseArchiveLine(index, block.lines[index]);
    if (!entry) {
      return std::nullopt;
    }
    block.entries.push_back(std::move(*entry));
  }
  if (block.entries.empty()) {
    return std::nullopt;
  }
  return block;
}

[[nodiscard]] std::vector<std::string> NamesOf(const std::vector<ArchiveLine>& entries) {
  std::vector<std::string> names;
  names.reserve(entries.size());
  for (const ArchiveLine& entry : entries) {
    names.push_back(entry.name);
  }
  return names;
}

}  // namespace

std::optional<std::string> ConfigWithArchivesReplaced(std::string_view config_text,
                                                      const ReplacementRegistry& registry) {
  std::string_view text = config_text;
  const bool marked = text.starts_with(kUtf8ByteOrderMark);
  if (marked) {
    text.remove_prefix(kUtf8ByteOrderMark.size());
  }
  auto block = ReadArchiveBlock(text);
  if (!block) {
    return std::nullopt;
  }
  const std::vector<std::string> configured = NamesOf(block->entries);
  const std::vector<std::string> wanted = ArchivesToMount(configured, registry);
  if (wanted == configured) {
    return std::nullopt;
  }

  // La même règle que `ArchivesToMount`, appliquée aux lignes.
  std::vector<ArchiveLine> kept = block->entries;
  for (const ArchiveReplacement& entry : registry) {
    const auto is_replaced = [&](const ArchiveLine& line) {
      return std::ranges::any_of(entry.replaced, [&](const std::string& replaced) {
        return SameArchiveName(line.name, replaced);
      });
    };
    const auto first_replaced = std::ranges::find_if(kept, is_replaced);
    if (first_replaced == kept.end()) {
      continue;
    }
    const bool already_listed = std::ranges::any_of(
        kept, [&](const ArchiveLine& line) { return SameArchiveName(line.name, entry.archive); });
    if (!already_listed) {
      first_replaced->name = entry.archive;
    }
    std::erase_if(kept, is_replaced);
  }

  std::string rewritten(marked ? kUtf8ByteOrderMark : std::string_view());
  std::size_t next_kept = 0;
  std::size_t next_entry = 0;
  for (std::size_t index = 0; index < block->lines.size(); ++index) {
    const bool is_entry =
        next_entry < block->entries.size() && block->entries[next_entry].line == index;
    if (!is_entry) {
      rewritten += block->lines[index];
      continue;
    }
    ++next_entry;
    if (next_kept < kept.size() && kept[next_kept].line == index) {
      const ArchiveLine& line = kept[next_kept++];
      rewritten += line.head + line.name + line.tail;
    }
  }

  // 🔴 LE TEXTE PRODUIT SE RELIT, ET DOIT DONNER LA LISTE MONTÉE : sinon il ne
  // s'écrit pas, et la configuration reste celle du joueur.
  auto reread =
      ReadArchiveBlock(std::string_view(rewritten).substr(marked ? kUtf8ByteOrderMark.size() : 0));
  if (!reread || NamesOf(reread->entries) != wanted) {
    return std::nullopt;
  }
  return rewritten;
}

Result<bool> RewriteConfiguredArchives(const std::filesystem::path& config_path,
                                       const ReplacementRegistry& registry) {
  auto text = ReadWholeFile(config_path);
  if (!text) {
    return std::unexpected(text.error());
  }
  auto rewritten = ConfigWithArchivesReplaced(*text, registry);
  if (!rewritten) {
    return false;
  }
  if (auto written = ro::core::WriteFileAtomically(config_path, *rewritten); !written) {
    return std::unexpected(written.error());
  }
  return true;
}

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
