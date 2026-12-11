#pragma once

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>

#include "patcher/background_fetch.h"
#include "patcher/patch_fetcher.h"
#include "patcher/patch_run.h"

namespace moonclient::patcher {

// LE FIL DU TÉLÉCHARGEMENT EN ARRIÈRE-PLAN, pendant que l'on joue.
//
// Séparé de la passe (`background_fetch.h`) parce qu'il prend un verrou du
// système : la passe s'éprouve partout sans lui.
//
// Il tient le verrou du dossier de téléchargement : un second client lancé du
// même dossier ne télécharge pas en même temps. Une passe qui échoue se
// retente après `retry_period` ; le fil s'arrête quand tout est en place ou
// prêt.
class BackgroundDownload {
 public:
  BackgroundDownload(PatchRunSettings settings, std::unique_ptr<PatchFetcher> fetcher,
                     std::chrono::milliseconds retry_period);
  BackgroundDownload(const BackgroundDownload&) = delete;
  BackgroundDownload& operator=(const BackgroundDownload&) = delete;
  BackgroundDownload(BackgroundDownload&&) = delete;
  BackgroundDownload& operator=(BackgroundDownload&&) = delete;
  // Arrête le fil, attente comprise ; un morceau en cours va au bout de sa
  // borne de temps.
  ~BackgroundDownload();

  // Où en est le téléchargement : une copie, lisible depuis la boucle.
  [[nodiscard]] BackgroundProgress progress() const { return board_.Snapshot(); }

 private:
  void Work(std::stop_token stop);
  void Pause(std::chrono::milliseconds duration, std::stop_token stop);

  PatchRunSettings settings_;
  std::unique_ptr<PatchFetcher> fetcher_;
  std::chrono::milliseconds retry_period_;
  BackgroundProgressBoard board_;
  std::mutex wait_lock_;
  std::condition_variable_any wake_;
  // ⚠ EN DERNIER : le fil lit tout ce qui précède, qui doit naître avant lui
  // et mourir après.
  std::jthread worker_;
};

}  // namespace moonclient::patcher
