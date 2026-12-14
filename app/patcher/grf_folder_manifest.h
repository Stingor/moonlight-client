#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"

namespace moonclient::patcher {

// La première ligne du manifeste du dossier GRF (ADR 0169).
inline constexpr std::string_view kGrfFolderManifestHeader = "moonclient-grf 1";

// UN CHEMIN QUE LE DOSSIER GRF PUBLIE : un fichier à ranger dans la GRF, ou un
// chemin à en retirer.
struct GrfFolderEntry {
  // Tel que le manifeste l'écrit : UTF-8, séparé par `/`, sous `data/`. C'est
  // aussi son adresse dans le dossier du serveur.
  std::string relative_path;
  // Le même chemin dans la table de la GRF : des octets CP949, séparés par des
  // antislashs.
  std::string grf_path;
  // Vrai : le chemin se retire de la GRF ; la taille et l'empreinte sont vides.
  bool is_removed = false;
  std::uint64_t size_bytes = 0;
  // SHA-256 du contenu, en hexadécimal minuscule.
  std::string sha256_hex;
};

// LIT LE MANIFESTE DU DOSSIER GRF : l'en-tête, puis une ligne par chemin,
// `<sha256> <taille> <chemin>` pour un fichier à ranger, `- <chemin>` pour un
// chemin à retirer. Le chemin est le reste de la ligne, espaces compris.
//
// ⚠ UNE LIGNE MAL FORMÉE REFUSE TOUT LE MANIFESTE, et l'erreur la nomme :
// l'ignorer laisserait le joueur persuadé d'être à jour.
//
// ⚠ UN CHEMIN HORS DE `data/` EST REFUSÉ, de même qu'un segment vide, `.` ou
// `..`, un antislash, un nom que le CP949 n'écrit pas, et un chemin qui revient
// sous la forme où la GRF le cherche (casse ASCII comprise), qu'il soit rangé
// ou retiré.
[[nodiscard]] ro::core::Result<std::vector<GrfFolderEntry>> ParseGrfFolderManifest(
    std::string_view text);

// L'ADRESSE DU MANIFESTE DU DOSSIER GRF : celle du manifeste du miroir, avec le
// paramètre `grf=1`. Un serveur qui ne le connaît pas rend le manifeste
// ordinaire, que l'en-tête distingue.
[[nodiscard]] std::string GrfFolderManifestUrl(std::string_view manifest_url);

// L'ADRESSE D'UN FICHIER DU DOSSIER GRF : `grf/<chemin>` dans le dossier du
// manifeste, chaque octet hors des caractères sûrs d'une URL écrit en `%XX`.
[[nodiscard]] std::string GrfFolderFileUrl(std::string_view manifest_url,
                                           std::string_view relative_path);

}  // namespace moonclient::patcher
