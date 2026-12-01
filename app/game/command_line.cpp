#include "game/command_line.h"

#include <cstdio>

#include "ro/core/build_flavor.h"
#include "ro/core/utf8_path.h"

namespace moonclient {
namespace {

// Les options d'essai, chacune suivie d'un chemin.
constexpr std::string_view kFolderMarker = "--dossier";
constexpr std::string_view kArchivesMarker = "--archives";
constexpr std::string_view kCaptureMarker = "--capture";

// Les options que lit aussi la construction livrée : l'une sans valeur, l'autre
// suivie de `live` ou `test`.
constexpr std::string_view kNoPatchMarker = "--no-patch";
constexpr std::string_view kServerMarker = "--serveur";
constexpr std::string_view kLiveServerValue = "live";
constexpr std::string_view kTestServerValue = "test";

constexpr int kUsageExitCode = 2;

// Lit les options d'essai, ou rend faux sur une option inconnue ou sans valeur.
[[maybe_unused]] bool ParseDevOptions(std::span<const std::string_view> args, Launch& launch) {
  for (std::size_t index = 0; index < args.size(); ++index) {
    // ⚠ UN ARGUMENT VIDE N'EST PAS UN ARGUMENT : un raccourci qui passe `""`
    // n'obtiendrait sinon que le mode d'emploi, sur une sortie que personne ne
    // lit.
    if (args[index].empty() || args[index] == kNoPatchMarker) {
      continue;
    }
    // Déjà lue par `ParseShippedOptions`, valeur comprise.
    if (args[index] == kServerMarker) {
      ++index;
      continue;
    }
    if (index + 1 >= args.size() || args[index + 1].empty()) {
      return false;
    }
    // Les arguments arrivent en UTF-8 : voir `ProgramArguments`.
    const std::filesystem::path value = ro::core::PathFromUtf8(args[index + 1]);
    if (args[index] == kFolderMarker) {
      launch.install_folder = value;
    } else if (args[index] == kArchivesMarker) {
      launch.archive_folder = value;
    } else if (args[index] == kCaptureMarker) {
      launch.capture_file = value;
    } else {
      return false;
    }
    ++index;
  }
  return true;
}

// Lit les options de toutes les constructions, ou rend faux sur un `--serveur`
// sans valeur reconnue.
bool ParseShippedOptions(std::span<const std::string_view> args, Launch& launch) {
  for (std::size_t index = 0; index < args.size(); ++index) {
    if (args[index] == kNoPatchMarker) {
      launch.skip_patch = true;
      continue;
    }
    if (args[index] != kServerMarker) {
      continue;
    }
    const std::string_view value = index + 1 < args.size() ? args[index + 1] : std::string_view();
    if (value == kLiveServerValue) {
      launch.server_target = ServerTarget::kLive;
    } else if (value == kTestServerValue) {
      launch.server_target = ServerTarget::kTest;
    } else {
      return false;
    }
    ++index;
  }
  return true;
}

}  // namespace

int Usage() {
  std::fputs(
      "Moonlight-Destiny — client Ragnarok\n"
      "\n"
      "Jouer :\n"
      "  MoonClient\n"
      "\n"
      "  Le dossier du jeu est celui de l'exécutable, et le serveur celui\n"
      "  que moonclient.yml, à côté de lui, déclare en PREMIER.\n"
      "\n"
      "Options d'essai :\n"
      "  --no-patch           démarre sans mise à jour : ni miroir interrogé,\n"
      "                       ni fichier du jeu réécrit\n"
      "  --serveur live|test  l'écran de connexion présélectionne la\n"
      "                       production, ou le serveur test même muet\n"
      "\n"
      "Options d'essai, construction Debug seulement :\n"
      "  --dossier <chemin>   le dossier du jeu : moonclient.yml, réglages,\n"
      "                       skin déposé ; l'exécutable n'y est pas\n"
      "  --archives <chemin>  où lire les archives que moonclient.yml nomme,\n"
      "                       sans rien y écrire\n"
      "  --capture <fichier>  enregistre le flux du serveur de zone, que\n"
      "                       roc-cli net frames redécoupe hors du jeu\n",
      stderr);
  return kUsageExitCode;
}

std::optional<Launch> ParseLaunch([[maybe_unused]] std::span<const std::string_view> args) {
  Launch launch;
  // ⚠ `--no-patch` ET `--serveur` SE LISENT DANS TOUTES LES CONSTRUCTIONS : on
  // essaie le binaire livré dans l'installation même, sans que la mise à jour
  // n'y remette les fichiers du miroir, sur le serveur voulu. Ni l'une ni
  // l'autre n'ouvre rien que l'écran de connexion n'offre déjà : la première
  // retranche une étape, la seconde présélectionne.
  if (!ParseShippedOptions(args, launch)) {
    return std::nullopt;
  }
  // 🔴 LA CONSTRUCTION LIVRÉE NE LIT AUCUNE AUTRE OPTION. Le joueur lance par
  // un double-clic ; ce qu'un raccourci ajouterait ne doit rien changer à ce
  // qu'il obtient.
  if constexpr (ro::core::kDevTools) {
    if (!ParseDevOptions(args, launch)) {
      return std::nullopt;
    }
  }
  return launch;
}

}  // namespace moonclient
