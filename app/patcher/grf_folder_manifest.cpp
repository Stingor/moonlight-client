#include "patcher/grf_folder_manifest.h"

#include <algorithm>
#include <charconv>
#include <set>

#include "ro/formats/grf.h"
#include "ro/vfs/encoding.h"

#include "patcher/mirror_manifest.h"

namespace moonclient::patcher {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

constexpr std::size_t kSha256HexLength = 64;
constexpr std::string_view kGrfFolderQuery = "grf=1";
constexpr std::string_view kGrfFolder = "grf/";
// Le premier dossier de tout chemin d'archive que le dossier GRF publie.
constexpr std::string_view kGrfRootPrefix = "data/";
constexpr std::string_view kRemovalMark = "- ";

[[nodiscard]] bool IsLowerHex(std::string_view text) {
  return std::ranges::all_of(text, [](char digit) {
    return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
  });
}

[[nodiscard]] bool StartsWithAsciiCaseless(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         std::ranges::equal(text.substr(0, prefix.size()), prefix, [](char left, char right) {
           const auto lower = [](char character) {
             return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                         : character;
           };
           return lower(left) == lower(right);
         });
}

// Un chemin sous `data/`, sans segment vide, `.` ni `..`, sans antislash ni NUL.
[[nodiscard]] bool IsGrfFolderPath(std::string_view path) {
  if (!StartsWithAsciiCaseless(path, kGrfRootPrefix) ||
      path.find_first_of(std::string_view("\\\0", 2)) != std::string_view::npos) {
    return false;
  }
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t end = std::min(path.find('/', start), path.size());
    const std::string_view segment = path.substr(start, end - start);
    if (segment.empty() || segment == "." || segment == "..") {
      return false;
    }
    start = end + 1;
  }
  return true;
}

// Le nom de la table d'un chemin du manifeste.
//
// ⚠ LES SÉPARATEURS SE CONVERTISSENT APRÈS LE PASSAGE EN CP949 : un octet de
// queue CP949 n'est jamais `/`, et la conversion ne crée donc aucun séparateur.
[[nodiscard]] Result<std::string> GrfPathOf(std::string_view relative_path) {
  auto cp949 = ro::vfs::Utf8ToCp949(relative_path);
  if (!cp949) {
    return std::unexpected(cp949.error());
  }
  std::ranges::replace(*cp949, '/', '\\');
  return cp949;
}

// Lit le corps d'une ligne : `- <chemin>` ou `<sha256> <taille> <chemin>`.
[[nodiscard]] Result<GrfFolderEntry> ParseLine(std::string_view line) {
  GrfFolderEntry entry;
  if (line.starts_with(kRemovalMark)) {
    entry.is_removed = true;
    entry.relative_path = std::string(line.substr(kRemovalMark.size()));
  } else {
    const std::size_t sha_end = line.find(' ');
    const std::size_t size_end =
        sha_end == std::string_view::npos ? sha_end : line.find(' ', sha_end + 1);
    if (size_end == std::string_view::npos) {
      return Fail(ErrorCode::kCorruptData,
                  "« <sha256> <taille> <chemin> » ou « - <chemin> » attendu");
    }
    entry.sha256_hex = std::string(line.substr(0, sha_end));
    if (entry.sha256_hex.size() != kSha256HexLength || !IsLowerHex(entry.sha256_hex)) {
      return Fail(ErrorCode::kCorruptData, "empreinte SHA-256 illisible");
    }
    const std::string_view size_text = line.substr(sha_end + 1, size_end - sha_end - 1);
    const auto parsed =
        std::from_chars(size_text.data(), size_text.data() + size_text.size(), entry.size_bytes);
    if (size_text.empty() || parsed.ec != std::errc() ||
        parsed.ptr != size_text.data() + size_text.size()) {
      return Fail(ErrorCode::kCorruptData, "taille illisible");
    }
    entry.relative_path = std::string(line.substr(size_end + 1));
  }
  if (!IsGrfFolderPath(entry.relative_path)) {
    return Fail(ErrorCode::kCorruptData, "chemin refusé hors de data/ : " + entry.relative_path);
  }
  auto grf_path = GrfPathOf(entry.relative_path);
  if (!grf_path) {
    return Fail(ErrorCode::kCorruptData,
                "chemin que le CP949 n'écrit pas : " + entry.relative_path);
  }
  entry.grf_path = std::move(*grf_path);
  return entry;
}

// Le dossier du manifeste : son adresse jusqu'au dernier `/`, sans la requête.
[[nodiscard]] std::string_view ManifestFolderOf(std::string_view manifest_url) {
  const std::string_view without_query = manifest_url.substr(0, manifest_url.find('?'));
  const std::size_t last_slash = without_query.rfind('/');
  return last_slash == std::string_view::npos ? without_query
                                              : without_query.substr(0, last_slash + 1);
}

}  // namespace

Result<std::vector<GrfFolderEntry>> ParseGrfFolderManifest(std::string_view text) {
  std::vector<GrfFolderEntry> entries;
  std::set<std::string> seen_paths;
  bool header_read = false;
  std::size_t line_number = 0;
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = std::min(text.find('\n', start), text.size());
    std::string_view line = text.substr(start, end - start);
    start = end + 1;
    ++line_number;
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }
    if (!header_read) {
      if (line != kGrfFolderManifestHeader) {
        return Fail(ErrorCode::kCorruptData, "le manifeste ne commence pas par « " +
                                                 std::string(kGrfFolderManifestHeader) + " »");
      }
      header_read = true;
      continue;
    }
    if (line.empty()) {
      continue;
    }
    const std::string where = "manifeste du dossier GRF, ligne " + std::to_string(line_number);
    auto entry = ParseLine(line);
    if (!entry) {
      return Fail(ErrorCode::kCorruptData, where + " : " + entry.error().detail);
    }
    if (!seen_paths.insert(ro::formats::NormalizeGrfPath(entry->grf_path)).second) {
      return Fail(ErrorCode::kCorruptData, where + " : chemin répété : " + entry->relative_path);
    }
    entries.push_back(std::move(*entry));
  }
  if (!header_read) {
    return Fail(ErrorCode::kCorruptData, "le manifeste du dossier GRF est vide");
  }
  return entries;
}

std::string GrfFolderManifestUrl(std::string_view manifest_url) {
  const char separator = manifest_url.find('?') == std::string_view::npos ? '?' : '&';
  return std::string(manifest_url) + separator + std::string(kGrfFolderQuery);
}

std::string GrfFolderFileUrl(std::string_view manifest_url, std::string_view relative_path) {
  return MirrorFileUrl(std::string(ManifestFolderOf(manifest_url)) + std::string(kGrfFolder),
                       relative_path);
}

}  // namespace moonclient::patcher
