#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace moonclient::patcher {

// CE QUE FAIT LE TÉLÉCHARGEMENT EN ARRIÈRE-PLAN (ADR 0165).
enum class BackgroundPhase : std::uint8_t {
  kIdle,         // rien à montrer : rien à faire, ou un essai a échoué
  kDownloading,  // une archive arrive
  kVerifying,    // elle est reçue, et se relit pour vérifier son empreinte
  kReady,        // elle attend le lancement suivant pour prendre sa place
};

struct BackgroundProgress {
  BackgroundPhase phase = BackgroundPhase::kIdle;
  std::string archive_name;
  // Ce que le disque tient déjà de l'archive, reprise comprise.
  std::uint64_t held_bytes = 0;
  std::uint64_t total_bytes = 0;

  [[nodiscard]] bool operator==(const BackgroundProgress&) const = default;
};

// LA PART REÇUE, en pour cent entiers, quand une archive arrive ou se relit.
[[nodiscard]] inline std::optional<int> BackgroundPercent(const BackgroundProgress& progress) {
  constexpr std::uint64_t kWhole = 100;
  if ((progress.phase != BackgroundPhase::kDownloading &&
       progress.phase != BackgroundPhase::kVerifying) ||
      progress.total_bytes == 0) {
    return std::nullopt;
  }
  return static_cast<int>((progress.held_bytes * kWhole) / progress.total_bytes);
}

// LE TABLEAU où le fil d'arrière-plan écrit, et que la boucle du client lit.
//
// ⚠ UNE COPIE À CHAQUE LECTURE : le fil écrit pendant que la boucle dessine,
// et une vue sur l'état partagé se déchirerait entre deux champs.
class BackgroundProgressBoard {
 public:
  void Publish(BackgroundProgress progress) {
    const std::lock_guard<std::mutex> held(lock_);
    progress_ = std::move(progress);
  }
  [[nodiscard]] BackgroundProgress Snapshot() const {
    const std::lock_guard<std::mutex> held(lock_);
    return progress_;
  }

 private:
  mutable std::mutex lock_;
  BackgroundProgress progress_;
};

}  // namespace moonclient::patcher
