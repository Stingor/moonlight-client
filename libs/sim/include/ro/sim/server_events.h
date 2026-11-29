#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ro::sim {

// ── LES ÉVÉNEMENTS EN COURS SUR LE SERVEUR ──────────────────────────────────
//
// WoE, event exp, event drop, invasion, Happy Hour du champ de bataille : ce
// que le serveur dit être en cours, montré en pastilles sous la minimap.
//
// 🔴 LE SERVEUR DIT TOUJOURS L'ÉTAT ENTIER : à l'arrivée sur une carte, puis à
// chaque changement. Il n'y a ni différence à appliquer, ni fin à deviner —
// une liste vide dit qu'il n'y a plus rien.

// 🔴 LES NUMÉROS DU FIL (`e_moonlight_event` du serveur).
enum class ServerEventKind : std::uint8_t {
  kWoe = 1,
  kExp = 2,
  kDrop = 3,
  kInvasion = 4,
  kBgHappyHour = 5,
};

// Vrai pour un numéro de genre que ce client sait montrer.
[[nodiscard]] bool IsKnownServerEvent(std::uint8_t kind) noexcept;

struct ServerEvent {
  ServerEventKind kind = ServerEventKind::kWoe;
  // L'instant de la fin, sur l'horloge du client ; absent : inconnue.
  std::optional<std::uint32_t> ends_at_ms;
  // L'ampleur en pourcent (x2 = 200) ; 0 : elle ne se dit pas.
  std::uint16_t percent = 0;
  // En UTF-8 : le château en jeu pour la WoE, le nom de carte (sans
  // extension) pour l'invasion ; vide sinon.
  std::string detail;
};

class ServerEvents {
 public:
  // L'ÉTAT ENTIER que le serveur vient de dire. Il remplace le précédent.
  void Tell(std::vector<ServerEvent> events);
  // Une nouvelle partie : rien n'est connu avant que le serveur parle.
  void Clear() noexcept { events_.clear(); }

  [[nodiscard]] const std::vector<ServerEvent>& events() const noexcept { return events_; }

 private:
  std::vector<ServerEvent> events_;
};

// Les secondes qui restent à `now_ms` ; absent quand la fin n'est pas connue.
// ⚠ UNE FIN DÉPASSÉE VAUT ZÉRO, et non un compte négatif : c'est le serveur
// qui éteint l'événement, et il peut avoir quelques secondes de retard.
[[nodiscard]] std::optional<std::uint32_t> ServerEventSecondsLeft(const ServerEvent& event,
                                                                  std::uint32_t now_ms) noexcept;

}  // namespace ro::sim
