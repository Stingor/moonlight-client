#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"

#include "patcher/background_manifest.h"

namespace moonclient::patcher {

// LE REGISTRE DES REMPLACEMENTS, à la racine du jeu : une ligne
// `<archive> <remplacée> ...` par archive mise en place (ADR 0165).
inline constexpr std::string_view kReplacementRegistryFileName = "moonclient-patch-replaced.txt";

// Les suffixes, dans `moonclient-patch-cache/`, d'une archive en cours de
// téléchargement, de celle qui attend le lancement suivant, et de la fiche qui
// accompagne chacune : sa ligne de manifeste.
inline constexpr std::string_view kBackgroundPartialSuffix = ".part";
inline constexpr std::string_view kBackgroundReadySuffix = ".ready";
inline constexpr std::string_view kBackgroundNoteSuffix = ".txt";

struct ArchiveReplacement {
  std::string archive;
  std::vector<std::string> replaced;

  [[nodiscard]] bool operator==(const ArchiveReplacement&) const = default;
};

using ReplacementRegistry = std::vector<ArchiveReplacement>;

// ⚠ UNE LIGNE ILLISIBLE EST IGNORÉE : le registre est un fichier du disque, et
// n'efface que ce qu'il nomme proprement (`IsPlainArchiveName`).
[[nodiscard]] ReplacementRegistry ParseReplacementRegistry(std::string_view text);
[[nodiscard]] std::string FormatReplacementRegistry(const ReplacementRegistry& registry);

[[nodiscard]] ReplacementRegistry ReadReplacementRegistry(
    const std::filesystem::path& install_root);

// LES REMPLACEMENTS EN VIGUEUR : ceux du registre dont l'archive nouvelle est
// sur le disque. Sans elle, monter la liste remplacée laisserait le jeu sans
// ses données.
[[nodiscard]] ReplacementRegistry ReplacementsInForce(const std::filesystem::path& install_root);

// LES ARCHIVES À MONTER : la liste de `moonclient.yml`, le registre appliqué.
//
// Si la liste nomme déjà l'archive nouvelle, les remplacées en sortent ;
// sinon, l'archive nouvelle prend la place de la PREMIÈRE remplacée, et les
// autres sortent. Une liste qui n'en nomme aucune ne change pas.
[[nodiscard]] std::vector<std::string> ArchivesToMount(std::vector<std::string> configured,
                                                       const ReplacementRegistry& registry);

// Vrai si une archive du registre remplace `name`.
[[nodiscard]] bool IsReplacedArchive(const ReplacementRegistry& registry, std::string_view name);

// LA LISTE `archives:` DE `moonclient.yml`, CORRIGÉE PAR LE REGISTRE : le texte
// où les lignes de la liste suivent `ArchivesToMount`, tout le reste intact
// (commentaires, autres sections, fins de ligne, guillemets d'un nom).
//
// nullopt quand rien ne change, ou quand la liste n'est pas une séquence en
// bloc dont chaque ligne se relit : on ne réécrit que ce qu'on sait relire, et
// le texte produit doit redonner exactement la liste montée.
[[nodiscard]] std::optional<std::string> ConfigWithArchivesReplaced(
    std::string_view config_text, const ReplacementRegistry& registry);

// CORRIGE `moonclient.yml` SUR LE DISQUE, par une écriture atomique : la
// configuration nomme alors les archives réellement montées. Rend vrai si le
// fichier a été réécrit, faux s'il n'y avait rien à corriger.
//
// ⚠ SEULS LES REMPLACEMENTS EN VIGUEUR (`ReplacementsInForce`) : tant que
// l'archive nouvelle n'est pas sur le disque, le fichier dit vrai tel qu'il est.
[[nodiscard]] ro::core::Result<bool> RewriteConfiguredArchives(
    const std::filesystem::path& config_path, const ReplacementRegistry& registry);

// LES CHEMINS DU DOSSIER DE TÉLÉCHARGEMENT pour l'archive `name`.
struct BackgroundPaths {
  std::filesystem::path partial;
  std::filesystem::path partial_note;
  std::filesystem::path ready;
  std::filesystem::path ready_note;
};
[[nodiscard]] BackgroundPaths BackgroundPathsOf(const std::filesystem::path& install_root,
                                                std::string_view name);

// La fiche d'un fichier : sa ligne de manifeste, ou une erreur.
[[nodiscard]] ro::core::Result<BackgroundFile> ReadBackgroundNote(const std::filesystem::path& note,
                                                                  std::string_view default_grf);
[[nodiscard]] ro::core::Result<void> WriteBackgroundNote(const std::filesystem::path& note,
                                                         const BackgroundFile& file);

// MET EN PLACE LES ARCHIVES TÉLÉCHARGÉES, au lancement, avant le montage.
//
// Un `.ready` dont la fiche se lit et dont la taille est celle de la fiche
// prend la place de son archive. L'archive doit ensuite S'OUVRIR : sinon elle
// s'efface, et rien d'autre ne bouge. Ouverte, elle entre au registre.
//
// ⚠ L'APPELANT TIENT LE VERROU DE L'INSTALLATION, et aucune archive n'est
// montée : on renomme par-dessus celle qui porte déjà ce nom.
//
// Rend le nombre d'archives mises en place.
std::size_t InstallReadyArchives(const std::filesystem::path& install_root,
                                 std::string_view default_grf);

// EFFACE LES ARCHIVES REMPLACÉES qui sont encore sur le disque, à chaque
// lancement. Un fichier qu'un autre client tient ouvert résiste : il
// s'effacera au lancement suivant.
//
// ⚠ RIEN NE S'EFFACE SI L'ARCHIVE QUI REMPLACE N'EST PAS LÀ : sans elle,
// l'installation perdrait ses données.
void RemoveReplacedArchives(const std::filesystem::path& install_root,
                            const ReplacementRegistry& registry);

}  // namespace moonclient::patcher
