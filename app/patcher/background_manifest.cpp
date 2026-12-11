#include "patcher/background_manifest.h"

#include <algorithm>
#include <charconv>
#include <set>

namespace moonclient::patcher {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

constexpr std::size_t kSha256HexLength = 64;
constexpr std::string_view kPatcherFilePrefix = "moonclient-";
constexpr std::string_view kGrfExtension = ".grf";
constexpr std::string_view kMoonExtension = ".moon";
constexpr std::string_view kBackgroundQuery = "fond=1";
constexpr std::string_view kBackgroundFolder = "fond/";

[[nodiscard]] bool IsLowerHex(std::string_view text) {
  return std::ranges::all_of(text, [](char digit) {
    return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
  });
}

[[nodiscard]] char LowerAscii(char character) {
  return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                              : character;
}

[[nodiscard]] std::string LowerName(std::string_view name) {
  std::string lowered(name);
  std::ranges::transform(lowered, lowered.begin(), LowerAscii);
  return lowered;
}

// Les mots d'une ligne, séparés par une espace ; un mot vide n'en est pas un.
[[nodiscard]] std::vector<std::string_view> WordsOf(std::string_view line) {
  std::vector<std::string_view> words;
  std::size_t start = 0;
  while (start <= line.size()) {
    const std::size_t end = std::min(line.find(' ', start), line.size());
    words.push_back(line.substr(start, end - start));
    start = end + 1;
  }
  return words;
}

}  // namespace

bool IsPlainArchiveName(std::string_view name) {
  const std::string lowered = LowerName(name);
  if (lowered.empty() || lowered.front() == '.' || lowered.starts_with(kPatcherFilePrefix) ||
      !(lowered.ends_with(kGrfExtension) || lowered.ends_with(kMoonExtension))) {
    return false;
  }
  return std::ranges::all_of(name, [](char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9') || character == '.' || character == '_' ||
           character == '-';
  });
}

bool SameArchiveName(std::string_view left, std::string_view right) {
  return LowerName(left) == LowerName(right);
}

Result<BackgroundFile> ParseBackgroundLine(std::string_view line, std::string_view default_grf) {
  // L'empreinte, la taille et le nom, puis les archives remplacées.
  constexpr std::size_t kLeadingWords = 3;
  const std::vector<std::string_view> words = WordsOf(line);
  if (words.size() < kLeadingWords ||
      std::ranges::any_of(words, [](std::string_view word) { return word.empty(); })) {
    return Fail(ErrorCode::kCorruptData, "« <sha256> <taille> <nom> [<remplacé> ...] » attendu");
  }
  BackgroundFile file;
  file.sha256_hex = std::string(words[0]);
  if (file.sha256_hex.size() != kSha256HexLength || !IsLowerHex(file.sha256_hex)) {
    return Fail(ErrorCode::kCorruptData, "empreinte SHA-256 illisible");
  }
  const std::string_view size_text = words[1];
  const auto parsed =
      std::from_chars(size_text.data(), size_text.data() + size_text.size(), file.size_bytes);
  if (parsed.ec != std::errc() || parsed.ptr != size_text.data() + size_text.size()) {
    return Fail(ErrorCode::kCorruptData, "taille illisible");
  }
  file.name = std::string(words[2]);
  for (std::size_t rank = kLeadingWords; rank < words.size(); ++rank) {
    file.replaced.emplace_back(words[rank]);
  }
  std::set<std::string> seen = {LowerName(file.name)};
  if (!IsPlainArchiveName(file.name)) {
    return Fail(ErrorCode::kCorruptData, "nom refusé : " + file.name);
  }
  if (SameArchiveName(file.name, default_grf)) {
    return Fail(ErrorCode::kCorruptData, file.name + " est l'archive que la chaîne enrichit");
  }
  for (const std::string& replaced : file.replaced) {
    if (!IsPlainArchiveName(replaced)) {
      return Fail(ErrorCode::kCorruptData, "nom remplacé refusé : " + replaced);
    }
    if (SameArchiveName(replaced, default_grf)) {
      return Fail(ErrorCode::kCorruptData,
                  replaced + " est l'archive que la chaîne enrichit : elle ne se remplace pas");
    }
    if (!seen.insert(LowerName(replaced)).second) {
      return Fail(ErrorCode::kCorruptData, "nom répété : " + replaced);
    }
  }
  return file;
}

std::string FormatBackgroundLine(const BackgroundFile& file) {
  std::string line = file.sha256_hex + ' ' + std::to_string(file.size_bytes) + ' ' + file.name;
  for (const std::string& replaced : file.replaced) {
    line += ' ' + replaced;
  }
  return line;
}

Result<std::vector<BackgroundFile>> ParseBackgroundManifest(std::string_view text,
                                                            std::string_view default_grf) {
  std::vector<BackgroundFile> files;
  std::set<std::string> seen_names;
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
      if (line != kBackgroundManifestHeader) {
        return Fail(ErrorCode::kCorruptData, "le manifeste ne commence pas par « " +
                                                 std::string(kBackgroundManifestHeader) + " »");
      }
      header_read = true;
      continue;
    }
    if (line.empty()) {
      continue;
    }
    const std::string where = "manifeste d'arrière-plan, ligne " + std::to_string(line_number);
    auto file = ParseBackgroundLine(line, default_grf);
    if (!file) {
      return Fail(ErrorCode::kCorruptData, where + " : " + file.error().detail);
    }
    if (!seen_names.insert(LowerName(file->name)).second) {
      return Fail(ErrorCode::kCorruptData, where + " : archive répétée : " + file->name);
    }
    files.push_back(std::move(*file));
  }
  if (!header_read) {
    return Fail(ErrorCode::kCorruptData, "le manifeste d'arrière-plan est vide");
  }
  return files;
}

std::string BackgroundManifestUrl(std::string_view manifest_url) {
  const char separator = manifest_url.find('?') == std::string_view::npos ? '?' : '&';
  return std::string(manifest_url) + separator + std::string(kBackgroundQuery);
}

std::string BackgroundFileUrl(std::string_view manifest_url, std::string_view name) {
  const std::string_view without_query = manifest_url.substr(0, manifest_url.find('?'));
  const std::size_t last_slash = without_query.rfind('/');
  const std::string_view folder = last_slash == std::string_view::npos
                                      ? without_query
                                      : without_query.substr(0, last_slash + 1);
  return std::string(folder) + std::string(kBackgroundFolder) + std::string(name);
}

}  // namespace moonclient::patcher
