#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace ro::sim {

// ── LA PRÉSENCE ─────────────────────────────────────────────────────────────
//
// Un cycle glissant (ADR 0156) : il s'ouvre à la première réclamation et dure
// `cycle_length` jours de calendrier ; la Ne réclamation donne la récompense du
// jour N, et un jour manqué est perdu. Le joueur peut aussi réclamer sur le
// site, quelques fois par cycle ; la récompense l'attend alors à la connexion.
//
// 🔴 LE SERVEUR TIENT TOUT : le cycle, le calendrier, les charges du site et le
// jour courant (l'horloge de sa base). Le client ne déduit que ce qui se montre :
// l'état de chaque case et le compte à rebours.

// Ce que le serveur dit de la dernière demande (`e_moonlight_attendance_result`).
enum class AttendanceResult : std::uint8_t {
  kState = 0,
  kClaimed = 1,
  kAlreadyClaimed = 2,
  kClosed = 3,
  // Réclamé, mais le sac n'avait pas la place : parti par RODEX.
  kClaimedByMail = 4,
  // Ce que le site avait réclamé est récupéré par ce personnage ; une part
  // est partie par RODEX faute de place, ou non.
  kCollected = 5,
  kCollectedByMail = 6,
};

// UN BLOC DU CALENDRIER : un item, ou des points d'event crédités au
// compte de jeu (`item_id` nul, `amount` points). Un jour en a un par récompense.
struct AttendanceReward {
  std::uint8_t day = 0;
  bool milestone = false;
  bool event_points = false;
  std::uint32_t item_id = 0;
  std::uint16_t amount = 0;
};

// L'ÉTAT QUE LE SERVEUR ENVOIE, tel quel.
struct AttendanceSnapshot {
  // Le serveur demande que la fenêtre s'ouvre.
  bool open_asked = false;
  AttendanceResult result = AttendanceResult::kState;
  std::uint8_t cycle_length = 0;
  std::uint8_t claimed_days = 0;
  bool claimed_today = false;
  // Jours de calendrier restant dans la fenêtre du cycle, aujourd'hui compris.
  std::uint8_t days_left = 0;
  std::uint8_t web_charges_left = 0;
  std::uint8_t web_charges_max = 0;
  // Bit `d - 1` : la récompense du jour `d` a été réclamée sur le site.
  std::uint32_t web_claimed_mask = 0;
  // Bit `d - 1` : la récompense du jour `d`, réclamée sur le site, attend
  // d'être récupérée en jeu.
  std::uint32_t web_pending_mask = 0;
  // Toutes les récompenses du site qui attendent, cycles passés compris.
  std::uint8_t web_pending_count = 0;
  std::uint32_t seconds_until_reset = 0;
  // AAAAMMJJ ; zéro sans cycle ouvert.
  std::uint32_t cycle_start_yyyymmdd = 0;
  std::vector<AttendanceReward> rewards;
};

// CE QU'UNE CASE MONTRE.
enum class AttendanceDayState : std::uint8_t {
  kClaimedInGame,
  kClaimedOnWeb,
  // Réclamée sur le site, elle attend d'être récupérée en jeu.
  kToCollect,
  // La prochaine, réclamable maintenant.
  kToday,
  // Encore atteignable dans la fenêtre du cycle.
  kAhead,
  // Les jours qui restent ne suffisent plus à l'atteindre.
  kOutOfReach,
};

// Le dernier jour que le cycle peut encore atteindre : les récompenses prises,
// plus un par jour de calendrier encore réclamable.
[[nodiscard]] std::uint8_t ReachableDays(const AttendanceSnapshot& state) noexcept;

// L'état de la case `day` (à partir de 1).
[[nodiscard]] AttendanceDayState DayStateOf(const AttendanceSnapshot& state,
                                            std::uint8_t day) noexcept;

class Attendance {
 public:
  // Le paquet du serveur. `now_ms` date le compte à rebours.
  void TellState(AttendanceSnapshot state, std::uint32_t now_ms);

  [[nodiscard]] const std::optional<AttendanceSnapshot>& state() const noexcept { return state_; }
  // Change à chaque état reçu.
  [[nodiscard]] std::uint32_t state_seq() const noexcept { return state_seq_; }
  // Change à chaque état qui demande l'ouverture.
  [[nodiscard]] std::uint32_t opening_seq() const noexcept { return opening_seq_; }

  // Vrai si un clic peut réclamer : un état connu, le jour pas encore pris, le
  // cycle pas fini, et aucune demande en attente.
  [[nodiscard]] bool CanClaim() const noexcept;
  [[nodiscard]] bool waiting() const noexcept { return waiting_; }
  void MarkClaimSent() noexcept { waiting_ = true; }
  // Vrai si un clic peut récupérer ce que le site a réclamé.
  [[nodiscard]] bool CanCollect() const noexcept;

  // Les secondes jusqu'au jour suivant, décomptées depuis la réception.
  [[nodiscard]] std::uint32_t SecondsUntilReset(std::uint32_t now_ms) const noexcept;

  // Une nouvelle partie : rien de connu.
  void Reset() noexcept;

 private:
  std::optional<AttendanceSnapshot> state_;
  std::uint32_t received_at_ms_ = 0;
  std::uint32_t state_seq_ = 0;
  std::uint32_t opening_seq_ = 0;
  bool waiting_ = false;
};

}  // namespace ro::sim
