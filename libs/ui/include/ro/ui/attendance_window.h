#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "ro/ui/skin_art.h"
#include "ro/ui/trade_widgets.h"

namespace ro::ui {

// ── LA PRÉSENCE ─────────────────────────────────────────────────────────────
//
// Le calendrier d'un cycle de présence en grille de sept jours sur quatre
// rangs : ce que chaque jour donne, ce qui est pris (en jeu ou sur le site), la
// case du jour, et ce que les jours manqués ont mis hors d'atteinte. Dessous,
// le bouton qui réclame, le temps jusqu'au jour suivant et les charges du site.
//
// ⚠ ELLE NE POSSÈDE RIEN : `app` compose la vue et envoie la réclamation.

inline constexpr const char* kAttendanceWindowId = "attendance";

// Ce qu'une case montre.
enum class AttendanceDayLook : std::uint8_t {
  kClaimedInGame,
  kClaimedOnWeb,
  // Réclamée sur le site, à récupérer en jeu.
  kToCollect,
  kToday,
  kAhead,
  kOutOfReach,
};

struct AttendanceRewardView {
  TradeItemView item;
  int amount = 0;
};

struct AttendanceDayView {
  int day = 0;
  AttendanceDayLook look = AttendanceDayLook::kAhead;
  bool milestone = false;
  // Les points d'event que le jour crédite au compte ; zéro sans.
  int event_points = 0;
  std::span<const AttendanceRewardView> rewards;
};

struct AttendanceView {
  // L'état du serveur est arrivé.
  bool known = false;
  // La présence est fermée sur ce serveur.
  bool closed = false;
  // Fermée parce qu'elle n'a pas encore ouvert : `opens_on` dit quand, déjà
  // écrit, et `days` montre l'édition à venir, en aperçu.
  bool preview = false;
  std::string_view opens_on;
  std::span<const AttendanceDayView> days;
  // Le bonus de la date d'aujourd'hui (Noël…), que la réclamation du jour
  // donne en plus : ses items et ses points d'event. Vides sans bonus.
  std::span<const AttendanceRewardView> bonus;
  int bonus_event_points = 0;
  int claimed_days = 0;
  int cycle_length = 0;
  // Le dernier jour encore atteignable.
  int reachable_days = 0;
  bool claimed_today = false;
  bool can_claim = false;
  // Les récompenses du site qui attendent d'être récupérées ici.
  int web_pending = 0;
  bool can_collect = false;
  // La réclamation est partie, la réponse n'est pas venue.
  bool waiting = false;
  int web_charges_left = 0;
  int web_charges_max = 0;
  // Déjà écrits : la fenêtre du cycle, et le temps jusqu'au jour suivant.
  std::string_view cycle_dates;
  std::string_view countdown;
  // Le dernier mot du serveur, déjà écrit ; vert pour une réclamation.
  std::string_view notice;
  bool notice_good = false;
};

struct AttendanceWindowState {
  bool open = false;
};

struct AttendanceWindowAction {
  bool claim = false;
  // Récupérer ici ce que le site a réclamé.
  bool collect = false;
  // Clic droit sur une récompense : sa description.
  std::uint32_t describe_item_id = 0;
};

[[nodiscard]] AttendanceWindowAction DrawAttendanceWindow(AttendanceWindowState& state,
                                                          const AttendanceView& view,
                                                          const SkinArt& art);

}  // namespace ro::ui
