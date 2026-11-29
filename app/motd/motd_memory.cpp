#include "motd/motd_memory.h"

#include <algorithm>
#include <optional>

#include <yaml-cpp/yaml.h>

#include "ro/core/log.h"

#include "game/yaml_load.h"

namespace moonclient {
namespace {

// Les champs du fichier. ⚠ GRAVÉS : les changer remontre à tous les joueurs ce
// qu'ils avaient déjà vu, sans que rien ne le dise.
constexpr const char* kWelcomeHiddenField = "welcome_hidden";
constexpr const char* kSeenNewsField = "seen_news";

constexpr const char* kFileHeader =
    "# L'encart d'accueil, tel que le client le retient.\n"
    "#\n"
    "# welcome_hidden : l'accueil tel qu'il était quand il a été masqué. Il\n"
    "# reparaît dès qu'il change ; vider le champ le fait reparaître aussitôt.\n"
    "# seen_news : les nouveautés déjà vues, qui ne paraissent plus d'elles-mêmes.\n"
    "#\n"
    "# ⚠ TOUT CECI EST AU CLIENT : le serveur n'en sait rien.\n";

}  // namespace

bool MotdMemory::Saw(std::string_view news_id) const {
  return std::ranges::find(seen_news, news_id) != seen_news.end();
}

bool MotdMemory::See(std::string_view news_id) {
  if (news_id.empty() || Saw(news_id)) {
    return false;
  }
  seen_news.emplace_back(news_id);
  return true;
}

void MotdMemory::KeepOnly(const std::vector<std::string>& known) {
  std::erase_if(seen_news, [&known](const std::string& news_id) {
    return std::ranges::find(known, news_id) == known.end();
  });
}

std::filesystem::path MotdMemoryPath(const std::filesystem::path& client_root) {
  return client_root / kSaveFolder / kMotdMemoryFileName;
}

void LoadMotdMemory(const std::filesystem::path& client_root, MotdMemory& into) {
  std::optional<YAML::Node> whole =
      LoadYamlMap(MotdMemoryPath(client_root), "accueil", "tout paraît");
  if (!whole.has_value()) {
    return;
  }
  try {
    into.welcome_hidden = (*whole)[kWelcomeHiddenField].as<std::string>(into.welcome_hidden);
    const YAML::Node listed = (*whole)[kSeenNewsField];
    if (listed && listed.IsSequence()) {
      for (const YAML::Node& entry : listed) {
        static_cast<void>(into.See(entry.as<std::string>(std::string())));
      }
    }
  } catch (const YAML::Exception& broken) {
    ro::core::LogWarning("accueil : champ illisible ({}) — tout paraît", broken.what());
  }
}

bool SaveMotdMemory(const std::filesystem::path& client_root, const MotdMemory& from) {
  YAML::Emitter out;
  out << YAML::BeginMap;
  // EN BLOC LITTÉRAL, qui se relit à l'octet près : l'accueil court sur
  // plusieurs lignes, et une seule différence le ferait reparaître.
  out << YAML::Key << kWelcomeHiddenField << YAML::Value;
  if (from.welcome_hidden.empty()) {
    out << "";
  } else {
    out << YAML::Literal << from.welcome_hidden;
  }
  out << YAML::Key << kSeenNewsField << YAML::Value << YAML::BeginSeq;
  for (const std::string& news_id : from.seen_news) {
    out << news_id;
  }
  out << YAML::EndSeq << YAML::EndMap;
  return SaveYamlFile(MotdMemoryPath(client_root), kFileHeader, out, "accueil");
}

}  // namespace moonclient
