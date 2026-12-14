#pragma once

#include <cstddef>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "ro/core/error.h"

#include "game/client_config.h"
#include "patcher/grf_folder_manifest.h"
#include "patcher/patch_fetcher.h"
#include "patcher/patch_run.h"

namespace moonclient::patcher {

// CE QUE LE CLIENT SAIT DÉJÀ DE SA GRF, dans le dossier du jeu : pour chaque
// fichier du dossier GRF, l'empreinte qu'il a dans l'archive, avec la taille
// et la date QU'AVAIT L'ARCHIVE quand on l'a vérifiée. Tant que l'archive les
// garde, l'empreinte retenue vaut, et rien ne se décompresse.
//
// Le format est celui du cache du miroir (`mirror_cache.h`). Un chemin retiré
// dont l'archive est vérifiée sans lui porte `kGrfFolderAbsentDigest` au lieu
// d'une empreinte.
inline constexpr std::string_view kGrfFolderCacheFileName = "moonclient-patch-grf.dat";
inline constexpr std::string_view kGrfFolderAbsentDigest = "-";

struct GrfFolderOutcome {
  // Les fichiers rangés et les chemins retirés de la GRF.
  std::size_t packed_files = 0;
  std::size_t removed_files = 0;
};

// LE MANIFESTE DU DOSSIER GRF du premier miroir qui répond, et dans
// `chosen_manifest_url` l'adresse de son manifeste. Vide quand ce serveur ne
// connaît pas le dossier GRF : il a rendu le manifeste ordinaire.
[[nodiscard]] ro::core::Result<std::vector<GrfFolderEntry>> FetchGrfFolderManifest(
    const PatcherConfig& config, PatchFetcher& fetcher, std::string& chosen_manifest_url,
    std::stop_token stop);

// LE DOSSIER GRF PUBLIE-T-IL SÛREMENT AUTRE CHOSE QUE LA GRF ? Vrai quand le
// cache, encore valable pour l'archive telle qu'elle est sur le disque, ne
// retient pas l'empreinte que le manifeste publie, ou ne sait pas un chemin
// retiré absent.
//
// 🔴 RIEN NE S'OUVRE NI NE SE DÉCOMPRESSE : c'est le guet d'une partie en
// cours. Une archive que le cache ne décrit plus ne se tranche pas.
[[nodiscard]] bool GrfFolderHasNewer(const std::vector<GrfFolderEntry>& entries,
                                     const PatchRunSettings& settings);

// MET LA GRF (`default_grf`) EN ACCORD AVEC LE DOSSIER GRF DU SERVEUR
// (ADR 0169).
//
// Le serveur publie ce que la GRF doit contenir (`grf_folder_manifest.h`). Un
// fichier absent de l'archive, ou d'un autre contenu, se télécharge et se
// vérifie ; un chemin déclaré retiré et présent dans l'archive en sort. Tout
// se range ensuite en UNE réécriture de l'archive, à côté, puis d'un
// renommage : un arrêt en route laisse l'ancienne intacte.
//
// ⚠ L'ARCHIVE EST LA VÉRITÉ, PAS UN REGISTRE : un patch THOR qui réécrit un
// fichier du dossier GRF change l'archive, et la passe suivante le remet.
//
// ⚠ UNE ARCHIVE ABSENTE NE SE CRÉE QUE SOUS `create_grf`, comme pour la
// chaîne : elle renaîtrait sinon avec le seul contenu du dossier.
//
// Sans serveur qui déclare de manifeste, ou face à un serveur qui ne connaît
// pas le dossier GRF, ne fait rien.
[[nodiscard]] ro::core::Result<GrfFolderOutcome> SyncGrfFolder(const PatchRunSettings& settings,
                                                               PatchFetcher& fetcher,
                                                               PatchProgressBoard& board,
                                                               PatchProgress& progress,
                                                               std::stop_token stop);

}  // namespace moonclient::patcher
