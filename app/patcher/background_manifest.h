#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"

namespace moonclient::patcher {

// La première ligne du manifeste d'arrière-plan (ADR 0165).
inline constexpr std::string_view kBackgroundManifestHeader = "moonclient-background 1";

// UNE ARCHIVE QUE LE CLIENT TÉLÉCHARGE PENDANT QUE L'ON JOUE.
struct BackgroundFile {
  // Un fichier de la racine du jeu : un seul segment (`IsPlainArchiveName`).
  std::string name;
  std::uint64_t size_bytes = 0;
  // SHA-256 du contenu, en hexadécimal minuscule.
  std::string sha256_hex;
  // Les archives qu'elle remplace, une fois en place.
  std::vector<std::string> replaced;

  [[nodiscard]] bool operator==(const BackgroundFile&) const = default;
};

// UN NOM D'ARCHIVE de la racine du jeu, sûr à recevoir du réseau : un seul
// segment de lettres ASCII, chiffres, `.`, `_` et `-`, qui ne commence ni par
// un point ni par `moonclient-`, le préfixe des fichiers du patcher, et qui
// finit par `.grf` ou `.moon`.
//
// ⚠ UNE ARCHIVE, ET RIEN D'AUTRE : l'arrière-plan met en place et efface des
// fichiers, et ne doit atteindre ni l'exécutable, ni une bibliothèque, ni la
// configuration.
[[nodiscard]] bool IsPlainArchiveName(std::string_view name);

// Vrai si deux noms désignent le même fichier sur un disque qui ignore la casse.
[[nodiscard]] bool SameArchiveName(std::string_view left, std::string_view right);

// LIT UNE LIGNE `<sha256> <taille> <nom> [<nom remplacé> ...]`, celle du
// manifeste comme celle des fiches que le client garde à côté d'un fichier
// téléchargé.
//
// ⚠ `default_grf` NE SE REMPLACE JAMAIS : c'est l'archive que la chaîne THOR
// enrichit. Une ligne qui le désigne, comme archive ou comme remplacée, est
// une erreur. Une archive ne se remplace pas elle-même.
[[nodiscard]] ro::core::Result<BackgroundFile> ParseBackgroundLine(std::string_view line,
                                                                   std::string_view default_grf);

// L'inverse de `ParseBackgroundLine`, sans saut de ligne.
[[nodiscard]] std::string FormatBackgroundLine(const BackgroundFile& file);

// LIT LE MANIFESTE D'ARRIÈRE-PLAN : l'en-tête, puis une ligne par archive.
//
// ⚠ UNE LIGNE MAL FORMÉE REFUSE TOUT LE MANIFESTE, et l'erreur la nomme, de
// même qu'un nom publié deux fois, à la casse près.
[[nodiscard]] ro::core::Result<std::vector<BackgroundFile>> ParseBackgroundManifest(
    std::string_view text, std::string_view default_grf);

// L'ADRESSE DU MANIFESTE D'ARRIÈRE-PLAN : celle du manifeste du miroir, avec le
// paramètre `fond=1`. Un serveur qui ne le connaît pas rend le manifeste
// ordinaire, qu'un ancien client lit seul.
[[nodiscard]] std::string BackgroundManifestUrl(std::string_view manifest_url);

// L'ADRESSE D'UNE ARCHIVE : `fond/<nom>` dans le dossier du manifeste.
[[nodiscard]] std::string BackgroundFileUrl(std::string_view manifest_url, std::string_view name);

}  // namespace moonclient::patcher
