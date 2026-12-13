#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string_view>

#include "ro/core/error.h"

#include "patcher/background_progress.h"
#include "patcher/patch_fetcher.h"
#include "patcher/patch_run.h"

namespace moonclient::patcher {

// CE QUE LE CLIENT SAIT DES ARCHIVES DÉJÀ EN PLACE, à la racine du jeu : leur
// empreinte avec leur taille et leur date, comme le cache du miroir.
inline constexpr std::string_view kBackgroundCacheFileName = "moonclient-patch-background.dat";

// Le rythme auquel une archive se relit pour vérifier son empreinte : la
// partie garde le disque et le processeur.
inline constexpr std::uint64_t kBackgroundHashBytesPerSecond = 64ULL * 1024U * 1024U;

// La place que le téléchargement laisse libre sur le disque, en plus du
// reste du fichier.
inline constexpr std::uint64_t kBackgroundSpaceMarginBytes = 1024ULL * 1024U * 1024U;

// Une attente que l'arrêt interrompt.
using PauseFor = std::function<void(std::chrono::milliseconds, std::stop_token)>;

// L'ATTENTE QUI TIENT UN DÉBIT : ce qu'il faut encore attendre pour que
// `moved_bytes`, commencés il y a `elapsed`, ne dépassent pas
// `bytes_per_second`. Zéro quand on est en retard sur le débit.
[[nodiscard]] std::chrono::milliseconds PaceDelay(std::uint64_t moved_bytes,
                                                  std::chrono::milliseconds elapsed,
                                                  std::uint64_t bytes_per_second);

// Ce qui est relu, en octets depuis le début du fichier, après chaque morceau.
using HashProgressSink = std::function<void(std::uint64_t read_bytes)>;

// L'empreinte SHA-256 d'un fichier, lue à `bytes_per_second` au plus.
// `on_progress`, s'il est donné, suit la relecture : une vérification de
// plusieurs gigaoctets dure près d'une minute, et doit se voir.
[[nodiscard]] ro::core::Result<std::string> PacedSha256OfFile(
    const std::filesystem::path& path, std::uint64_t bytes_per_second, const PauseFor& pause,
    std::stop_token stop, const HashProgressSink& on_progress = {});

struct BackgroundPassOutcome {
  // Les archives déjà en place, à l'empreinte du manifeste.
  std::size_t in_place = 0;
  // Celles qui attendent le lancement suivant pour prendre leur place.
  std::size_t ready = 0;
};

// UNE PASSE DU TÉLÉCHARGEMENT EN ARRIÈRE-PLAN (ADR 0165).
//
// Lit le manifeste d'arrière-plan du premier miroir qui en déclare un et
// répond, puis, pour chaque archive : rien si elle est déjà en place ou
// prête ; sinon, la télécharge, en reprenant ce qui est déjà reçu, la vérifie,
// et la laisse prête pour le lancement suivant.
//
// Un serveur qui ne connaît pas l'arrière-plan rend le manifeste ordinaire :
// la passe n'a alors rien à faire.
//
// ⚠ RIEN NE PREND PLACE PENDANT LA PARTIE : les archives sont montées. Voir
// `InstallReadyArchives`, au lancement suivant.
//
// La progression s'écrit sur `board` ; une passe finie y laisse `kReady` si
// une archive attend le lancement suivant, `kIdle` sinon.
[[nodiscard]] ro::core::Result<BackgroundPassOutcome> RunBackgroundPass(
    const PatchRunSettings& settings, PatchFetcher& fetcher, BackgroundProgressBoard& board,
    const PauseFor& pause, std::stop_token stop);

}  // namespace moonclient::patcher
