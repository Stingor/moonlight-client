#include "capture/clipboard_history_file.h"

#include <chrono>
#include <exception>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include <yaml-cpp/yaml.h>

#include "ro/core/error.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"

#include "game/save_folder.h"

namespace moonclient {
namespace {

// Les clés du fichier. ⚠ GRAVÉES : en changer perd l'historique gardé de tous
// les joueurs sans que rien ne le dise.
constexpr const char* kVersionField = "version";
constexpr const char* kCopiesField = "copies";
constexpr const char* kTextField = "text";
constexpr const char* kPinnedField = "pinned";
constexpr const char* kCopiedAtField = "copied_at";

constexpr int kFileVersion = 1;
constexpr std::int64_t kMillisecondsPerSecond = 1000;

constexpr const char* kFileHeader =
    "# L'historique du presse-papiers de ce client, garde d'une session a l'autre\n"
    "# parce que l'option le demande. Il porte en clair ce qui a ete copie.\n"
    "#\n"
    "# Eteindre l'option, ou l'historique, l'efface. L'effacer a la main ne perd\n"
    "# rien d'autre que ces copies.\n";

[[nodiscard]] std::int64_t NowUnixSeconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

}  // namespace

std::filesystem::path ClipboardHistoryPath(const std::filesystem::path& client_root) {
  return client_root / kSaveFolder / kClipboardHistoryFileName;
}

std::string FormatClipboardHistory(std::span<const SavedClip> saved, std::int64_t now_unix_s) {
  YAML::Node whole(YAML::NodeType::Map);
  whole[kVersionField] = kFileVersion;
  YAML::Node copies(YAML::NodeType::Sequence);
  for (const SavedClip& clip : saved) {
    YAML::Node copy(YAML::NodeType::Map);
    copy[kTextField] = clip.text;
    if (clip.pinned) {
      copy[kPinnedField] = true;
    }
    copy[kCopiedAtField] =
        now_unix_s -
        static_cast<std::int64_t>(clip.age_ms / static_cast<std::uint64_t>(kMillisecondsPerSecond));
    copies.push_back(copy);
  }
  whole[kCopiesField] = copies;
  YAML::Emitter out;
  out << whole;
  return std::string(kFileHeader) + out.c_str() + "\n";
}

std::vector<SavedClip> ParseClipboardHistory(std::string_view body, std::int64_t now_unix_s) {
  std::vector<SavedClip> saved;
  try {
    const YAML::Node whole = YAML::Load(std::string(body));
    if (!whole.IsMap() || !whole[kVersionField] ||
        whole[kVersionField].as<int>(0) != kFileVersion) {
      return saved;
    }
    const YAML::Node copies = whole[kCopiesField];
    if (!copies.IsSequence()) {
      return saved;
    }
    for (const YAML::Node& copy : copies) {
      if (!copy.IsMap() || !copy[kTextField]) {
        continue;
      }
      SavedClip clip;
      clip.text = copy[kTextField].as<std::string>(std::string());
      if (clip.text.empty()) {
        continue;
      }
      clip.pinned = copy[kPinnedField] && copy[kPinnedField].as<bool>(false);
      const std::int64_t copied_at =
          copy[kCopiedAtField] ? copy[kCopiedAtField].as<std::int64_t>(now_unix_s) : now_unix_s;
      const std::int64_t age_s = now_unix_s > copied_at ? now_unix_s - copied_at : 0;
      clip.age_ms =
          static_cast<std::uint64_t>(age_s) * static_cast<std::uint64_t>(kMillisecondsPerSecond);
      saved.push_back(std::move(clip));
    }
  } catch (const std::exception& trouble) {
    ro::core::LogWarning("presse-papiers : historique gardé illisible ({})", trouble.what());
    saved.clear();
  }
  return saved;
}

std::vector<SavedClip> LoadClipboardHistory(const std::filesystem::path& path) {
  std::error_code missing;
  if (!std::filesystem::exists(path, missing)) {
    return {};
  }
  std::ifstream in(path, std::ios::binary);
  const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return ParseClipboardHistory(body, NowUnixSeconds());
}

bool SaveClipboardHistory(const std::filesystem::path& path, std::span<const SavedClip> saved) {
  std::error_code unused;
  std::filesystem::create_directories(path.parent_path(), unused);
  if (auto written =
          ro::core::WriteFileAtomically(path, FormatClipboardHistory(saved, NowUnixSeconds()));
      !written) {
    ro::core::LogWarning("presse-papiers : {}", ro::core::Describe(written.error()));
    return false;
  }
  return true;
}

void ForgetClipboardHistoryFile(const std::filesystem::path& path) {
  std::error_code unused;
  std::filesystem::remove(path, unused);
}

}  // namespace moonclient
