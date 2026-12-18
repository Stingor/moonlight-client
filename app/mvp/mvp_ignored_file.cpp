// Les MVP ignorés du carnet de chasse, sur le disque. Voir l'en-tête.

#include "mvp/mvp_ignored_file.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

#include <yaml-cpp/yaml.h>

#include "ro/core/error.h"
#include "ro/core/file_write.h"
#include "ro/core/log.h"
#include "ro/core/utf8_path.h"

#include "game/save_folder.h"

namespace moonclient {
namespace {

// Les champs du fichier. ⚠ GRAVÉS, et en anglais : les changer rendrait au
// joueur tous les MVP qu'il avait écartés, sans que rien ne le dise.
constexpr const char* kIgnoredField = "ignored";
constexpr const char* kMobField = "mob";
constexpr const char* kMapField = "map";

constexpr const char* kFileHeader =
    "# Les MVP ignorés du carnet de chasse : la table ne les montre que sur demande.\n"
    "# mob : le monstre (0 pour un créneau scripté, que la carte identifie) ; map : la carte.\n";

[[nodiscard]] std::filesystem::path IgnoredPath(const std::filesystem::path& client_root) {
  return client_root / kSaveFolder / kMvpIgnoredFileName;
}

// UNE ENTRÉE, ou rien : sans carte, ou d'un monstre hors des seize bits du
// fil, elle ne désigne aucun créneau.
[[nodiscard]] std::optional<MvpIgnoredMvp> ReadOne(const YAML::Node& entry) {
  if (!entry.IsMap()) {
    return std::nullopt;
  }
  const YAML::Node mob = entry[kMobField];
  const YAML::Node map = entry[kMapField];
  if (!mob || !mob.IsScalar() || !map || !map.IsScalar()) {
    return std::nullopt;
  }
  MvpIgnoredMvp ignored;
  try {
    const int mob_id = mob.as<int>();
    if (mob_id < 0 || mob_id > std::numeric_limits<std::uint16_t>::max()) {
      return std::nullopt;
    }
    ignored.mob_id = static_cast<std::uint16_t>(mob_id);
    ignored.map = map.Scalar();
  } catch (const YAML::Exception&) {
    return std::nullopt;
  }
  if (ignored.map.empty()) {
    return std::nullopt;
  }
  return ignored;
}

}  // namespace

std::string WriteMvpIgnored(const std::vector<MvpIgnoredMvp>& ignored) {
  YAML::Emitter out;
  out << YAML::BeginMap;
  out << YAML::Key << kIgnoredField << YAML::Value << YAML::BeginSeq;
  for (const MvpIgnoredMvp& entry : ignored) {
    out << YAML::BeginMap;
    out << YAML::Key << kMobField << YAML::Value << entry.mob_id;
    out << YAML::Key << kMapField << YAML::Value << YAML::DoubleQuoted << entry.map;
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;
  out << YAML::EndMap;
  return std::string(kFileHeader) + out.c_str() + "\n";
}

bool ReadMvpIgnored(std::string_view text, std::vector<MvpIgnoredMvp>& into) {
  YAML::Node whole;
  try {
    whole = YAML::Load(std::string(text));
  } catch (const YAML::Exception&) {
    return false;
  }
  std::vector<MvpIgnoredMvp> read;
  // UN TEXTE VIDE N'EST PAS ILLISIBLE : c'est un fichier sans MVP ignoré.
  if (!whole || whole.IsNull()) {
    into = std::move(read);
    return true;
  }
  if (!whole.IsMap()) {
    return false;
  }
  const YAML::Node entries = whole[kIgnoredField];
  if (entries && !entries.IsNull()) {
    if (!entries.IsSequence()) {
      return false;
    }
    for (const YAML::Node& entry : entries) {
      std::optional<MvpIgnoredMvp> ignored = ReadOne(entry);
      if (ignored.has_value() && std::ranges::find(read, *ignored) == read.end()) {
        read.push_back(std::move(*ignored));
      }
    }
  }
  into = std::move(read);
  return true;
}

bool LoadMvpIgnored(const std::filesystem::path& client_root, std::vector<MvpIgnoredMvp>& into) {
  const std::filesystem::path path = IgnoredPath(client_root);
  std::error_code missing;
  if (!std::filesystem::exists(path, missing)) {
    into.clear();
    return true;
  }
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    ro::core::LogWarning("carnet MVP : {} ne s'ouvre pas, il ne sera pas réécrit",
                         ro::core::Utf8FromPath(path));
    return false;
  }
  std::ostringstream text;
  text << file.rdbuf();
  if (!ReadMvpIgnored(text.str(), into)) {
    ro::core::LogWarning("carnet MVP : {} illisible, il ne sera pas réécrit",
                         ro::core::Utf8FromPath(path));
    return false;
  }
  return true;
}

bool SaveMvpIgnored(const std::filesystem::path& client_root,
                    const std::vector<MvpIgnoredMvp>& ignored) {
  if (const ro::core::Result<void> written =
          ro::core::WriteFileAtomically(IgnoredPath(client_root), WriteMvpIgnored(ignored));
      !written) {
    ro::core::LogWarning("carnet MVP : MVP ignorés non écrits ({})",
                         ro::core::Describe(written.error()));
    return false;
  }
  return true;
}

}  // namespace moonclient
