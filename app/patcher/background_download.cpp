#include "patcher/background_download.h"

#include <filesystem>
#include <system_error>
#include <utility>

#include "ro/core/log.h"

#include "patcher/install_lock.h"

namespace moonclient::patcher {

BackgroundDownload::BackgroundDownload(PatchRunSettings settings,
                                       std::unique_ptr<PatchFetcher> fetcher,
                                       std::chrono::milliseconds retry_period)
    : settings_(std::move(settings)),
      fetcher_(std::move(fetcher)),
      retry_period_(retry_period),
      worker_([this](std::stop_token stop) { Work(stop); }) {}

// `std::jthread` demande l'arrêt puis attend ; `wait_for` s'éveille de lui-même
// sur la demande.
BackgroundDownload::~BackgroundDownload() = default;

void BackgroundDownload::Pause(std::chrono::milliseconds duration, std::stop_token stop) {
  std::unique_lock<std::mutex> held(wait_lock_);
  static_cast<void>(wake_.wait_for(held, stop, duration, [] { return false; }));
}

void BackgroundDownload::Work(std::stop_token stop) {
  const std::filesystem::path download_folder = settings_.install_root / kDownloadFolderName;
  std::error_code ignored;
  std::filesystem::create_directories(download_folder, ignored);
  auto lock = InstallLock::Take(download_folder);
  if (!lock) {
    ro::core::LogInfo("arrière-plan : un autre client du même dossier télécharge déjà");
    return;
  }
  const PauseFor pause = [this](std::chrono::milliseconds duration, std::stop_token held_stop) {
    Pause(duration, held_stop);
  };
  while (!stop.stop_requested()) {
    auto pass = RunBackgroundPass(settings_, *fetcher_, board_, pause, stop);
    if (pass) {
      ro::core::LogInfo("arrière-plan : {} archive(s) en place, {} prête(s) pour le lancement",
                        pass->in_place, pass->ready);
      return;
    }
    if (stop.stop_requested()) {
      return;
    }
    ro::core::LogWarning("arrière-plan : nouvel essai plus tard — {}",
                         ro::core::Describe(pass.error()));
    Pause(retry_period_, stop);
  }
}

}  // namespace moonclient::patcher
