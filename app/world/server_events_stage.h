#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/net/world_update.h"
#include "ro/sim/server_events.h"
#include "ro/ui/server_event_badges.h"
#include "ro/vfs/map_display_names.h"

namespace moonclient {

// ── LES ÉVÉNEMENTS EN COURS, VUS DE L'ÉCRAN ─────────────────────────────────
//
// Ce que le serveur dit être en cours (`ZC 0x0F71`), composé en pastilles sous
// la minimap : un titre et son ampleur, le château ou la carte, le compte à
// rebours, et ce que le survol explique.
//
// 🔴 LE COMPTE À REBOURS SE COMPOSE À CHAQUE IMAGE, sur l'horloge du client :
// le serveur ne redit l'état qu'aux changements.

// LES PIÈCES DE L'ÉTAGE dans les fenêtres de l'interface. Vide : rien ne se
// dessine.
struct ServerEventsWindows {
  std::span<const ro::ui::ServerEventBadgeView> badges;
};

// « 1 h 05 », « 42 min », « < 1 min ».
[[nodiscard]] std::string ServerEventCountdown(std::uint32_t seconds);

// L'ampleur dite en multiplicateur : 200 → « x2 », 150 → « x1,5 » ; vide pour 0.
[[nodiscard]] std::string ServerEventRate(std::uint16_t percent);

class ServerEventsStage {
 public:
  // UNE NOUVELLE PARTIE : rien n'est connu avant que le serveur parle.
  void StartSession() noexcept { events_.Clear(); }

  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms);

  // À CHAQUE IMAGE : les pastilles. `map_names` donne le nom affiché de la carte
  // envahie ; nul, ou sans nom pour elle, le nom de fichier reste.
  void Compose(ServerEventsWindows& windows, const ro::vfs::MapDisplayNames* map_names,
               std::uint32_t now_ms);

  [[nodiscard]] const ro::sim::ServerEvents& events() const noexcept { return events_; }

 private:
  struct Texts {
    std::string title;
    std::string detail;
    std::string countdown;
    std::string tooltip;
  };

  ro::sim::ServerEvents events_;
  std::vector<Texts> texts_;
  std::vector<ro::ui::ServerEventBadgeView> badges_;
};

}  // namespace moonclient
