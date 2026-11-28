#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/sim/attendance.h"
#include "ro/ui/attendance_window.h"
#include "ro/ui/skin_art.h"

namespace moonclient {

// ── L'ÉTAGE DE LA PRÉSENCE ──────────────────────────────────────────────────
//
// Le cycle que le serveur décrit (`sim::Attendance`), la vue que sa fenêtre
// dessine, et la réclamation qu'elle demande. Voir l'ADR 0156.
//
// 🔴 LA FENÊTRE S'OUVRE D'ELLE-MÊME quand le serveur le demande : à la
// connexion, tant que le jour n'est pas pris. L'icône du menu l'ouvre en
// redemandant l'état, et la referme.
//
// À MINUIT (l'horloge du serveur), fenêtre ouverte, l'état se redemande : la
// case du jour suivant devient réclamable sans fermer la fenêtre.

// LES PIÈCES DE L'ÉTAGE dans les fenêtres de l'interface.
struct AttendanceWindows {
  ro::ui::AttendanceWindowState window;
  // Composée à chaque avancée ; ses textes vivent dans l'étage.
  ro::ui::AttendanceView view;
  // Ce que la fenêtre a demandé, lu à l'avancée suivante.
  ro::ui::AttendanceWindowAction answer;
  // L'icône du menu, lue à l'avancée suivante.
  bool toggle_asked = false;
};

// D'où viennent les noms et les icônes des récompenses.
struct AttendanceLooks {
  std::function<std::string(std::uint32_t)> name_of;
  std::function<ro::ui::SkinImage(std::uint32_t)> icon_of;
};

// Le texte d'un résultat du serveur ; vide pour un simple état. `day` est le
// rang de la récompense prise.
[[nodiscard]] std::string AttendanceResultText(ro::sim::AttendanceResult result, int day);

// « Cycle du 28/11 au 25/12 », ou ce qu'un cycle à ouvrir attend.
[[nodiscard]] std::string AttendanceCycleDates(std::uint32_t cycle_start_yyyymmdd,
                                               int cycle_length);

// « La présence ouvre le 01/12 » ; vide pour une date nulle ou fausse.
[[nodiscard]] std::string AttendanceOpening(std::uint32_t opens_on_yyyymmdd);

// « Jour suivant dans 3 h 12 min ».
[[nodiscard]] std::string AttendanceCountdown(std::uint32_t seconds);

class AttendanceStage {
 public:
  // UNE NOUVELLE PARTIE : rien de connu, fenêtre fermée. Le serveur redit
  // l'état à la connexion quand le jour n'est pas pris.
  void StartSession(AttendanceWindows& windows);

  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms);

  // À CHAQUE IMAGE : l'icône, l'ouverture demandée par le serveur, la
  // réclamation, la redemande de minuit, puis la vue.
  void Advance(AttendanceWindows& windows, ro::net::Connection& link, bool link_ready,
               const AttendanceLooks& looks, std::uint32_t now_ms);

  // L'item dont le joueur a demandé la description ; zéro sinon. Consommé.
  [[nodiscard]] std::uint32_t TakeDescribed() noexcept;

  [[nodiscard]] const ro::sim::Attendance& attendance() const noexcept { return attendance_; }

 private:
  void Request(ro::net::Connection& link, bool link_ready);
  void FollowState();
  void Compose(ro::ui::AttendanceView& view, const AttendanceLooks& looks, std::uint32_t now_ms);

  ro::sim::Attendance attendance_;
  std::uint32_t seen_opening_ = 0;
  std::uint32_t seen_state_ = 0;
  // Le rang d'état pour lequel minuit a déjà été redemandé.
  std::uint32_t reset_asked_for_ = 0;
  std::uint32_t described_ = 0;
  // LA COMPOSITION : ce que la vue pointe.
  std::vector<std::string> names_;
  std::vector<ro::ui::AttendanceRewardView> rewards_;
  std::vector<ro::ui::AttendanceDayView> days_;
  std::string cycle_dates_;
  std::string opens_on_;
  std::string countdown_;
  std::string notice_;
  bool notice_good_ = false;
};

}  // namespace moonclient
