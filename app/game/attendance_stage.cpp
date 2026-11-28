// L'étage de la présence. Voir l'en-tête.

#include "game/attendance_stage.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "ro/core/error.h"
#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/core/printed.h"
#include "ro/net/attendance.h"

namespace moonclient {
namespace {

constexpr std::uint32_t kDateYearScale = 10000;
constexpr std::uint32_t kDateMonthScale = 100;
constexpr std::uint32_t kSecondsPerMinute = 60;
constexpr std::uint32_t kSecondsPerHour = 3600;

[[nodiscard]] ro::ui::AttendanceDayLook LookOf(ro::sim::AttendanceDayState state) {
  switch (state) {
    case ro::sim::AttendanceDayState::kClaimedInGame:
      return ro::ui::AttendanceDayLook::kClaimedInGame;
    case ro::sim::AttendanceDayState::kClaimedOnWeb:
      return ro::ui::AttendanceDayLook::kClaimedOnWeb;
    case ro::sim::AttendanceDayState::kToCollect:
      return ro::ui::AttendanceDayLook::kToCollect;
    case ro::sim::AttendanceDayState::kToday:
      return ro::ui::AttendanceDayLook::kToday;
    case ro::sim::AttendanceDayState::kAhead:
      return ro::ui::AttendanceDayLook::kAhead;
    case ro::sim::AttendanceDayState::kOutOfReach:
      return ro::ui::AttendanceDayLook::kOutOfReach;
  }
  return ro::ui::AttendanceDayLook::kAhead;
}

// LES BLOCS D'UN JOUR : ses items, contigus dans le calendrier, et ses points
// d'event, un bloc sans item, comptés à part. Le jour 0 est le bonus de la
// date d'aujourd'hui.
struct DayBlocks {
  std::size_t first = 0;
  std::size_t count = 0;
  bool milestone = false;
  int event_points = 0;
};

[[nodiscard]] DayBlocks BlocksOf(const ro::sim::AttendanceSnapshot& state, int day) {
  DayBlocks blocks{.first = state.rewards.size()};
  for (std::size_t i = 0; i < state.rewards.size(); ++i) {
    const ro::sim::AttendanceReward& reward = state.rewards[i];
    if (reward.day != day) {
      continue;
    }
    blocks.milestone = blocks.milestone || reward.milestone;
    if (reward.event_points) {
      blocks.event_points += reward.amount;
      continue;
    }
    if (blocks.count == 0) {
      blocks.first = i;
    }
    ++blocks.count;
  }
  return blocks;
}

// Le jour des blocs du bonus de date dans le calendrier du serveur.
constexpr int kBonusDay = 0;

[[nodiscard]] bool GoodResult(ro::sim::AttendanceResult result) {
  return result == ro::sim::AttendanceResult::kClaimed ||
         result == ro::sim::AttendanceResult::kClaimedByMail ||
         result == ro::sim::AttendanceResult::kCollected ||
         result == ro::sim::AttendanceResult::kCollectedByMail;
}

}  // namespace

std::string AttendanceResultText(ro::sim::AttendanceResult result, int day) {
  switch (result) {
    case ro::sim::AttendanceResult::kState:
      return {};
    case ro::sim::AttendanceResult::kClaimed:
      return ro::core::Printed(ro::core::Tr("Récompense du jour %d reçue."), day);
    case ro::sim::AttendanceResult::kClaimedByMail:
      return ro::core::Printed(
          ro::core::Tr(
              "Récompense du jour %d envoyée par RODEX : l'inventory n'avait pas la place."),
          day);
    case ro::sim::AttendanceResult::kAlreadyClaimed:
      return ro::core::Tr("Le jour est déjà réclamé.");
    case ro::sim::AttendanceResult::kClosed:
      return ro::core::Tr("La présence n'est pas ouverte sur ce serveur.");
    case ro::sim::AttendanceResult::kCollected:
      return ro::core::Tr("Récompenses du site récupérées par ce personnage.");
    case ro::sim::AttendanceResult::kCollectedByMail:
      return ro::core::Tr(
          "Récompenses du site récupérées ; une partie est partie par RODEX, faute de place.");
  }
  return {};
}

std::string AttendanceCycleDates(std::uint32_t cycle_start_yyyymmdd, int cycle_length) {
  if (cycle_start_yyyymmdd == 0) {
    return ro::core::Tr("Le cycle s'ouvrira à la première réclamation.");
  }
  using std::chrono::day;
  using std::chrono::month;
  using std::chrono::sys_days;
  using std::chrono::year;
  using std::chrono::year_month_day;
  const year_month_day start{
      year{static_cast<int>(cycle_start_yyyymmdd / kDateYearScale)},
      month{static_cast<unsigned>(cycle_start_yyyymmdd % kDateYearScale / kDateMonthScale)},
      day{static_cast<unsigned>(cycle_start_yyyymmdd % kDateMonthScale)}};
  if (!start.ok() || cycle_length <= 0) {
    return {};
  }
  const year_month_day last{sys_days{start} + std::chrono::days{cycle_length - 1}};
  return ro::core::Printed(ro::core::Tr("Cycle du %02u/%02u au %02u/%02u"),
                           static_cast<unsigned>(start.day()), static_cast<unsigned>(start.month()),
                           static_cast<unsigned>(last.day()), static_cast<unsigned>(last.month()));
}

std::string AttendanceOpening(std::uint32_t opens_on_yyyymmdd) {
  const std::uint32_t month = opens_on_yyyymmdd % kDateYearScale / kDateMonthScale;
  const std::uint32_t day = opens_on_yyyymmdd % kDateMonthScale;
  if (opens_on_yyyymmdd == 0 || month == 0 || day == 0) {
    return {};
  }
  return ro::core::Printed(ro::core::Tr("La présence ouvre le %02u/%02u."), day, month);
}

std::string AttendanceCountdown(std::uint32_t seconds) {
  const std::uint32_t hours = seconds / kSecondsPerHour;
  const std::uint32_t minutes = seconds % kSecondsPerHour / kSecondsPerMinute;
  if (hours > 0) {
    return ro::core::Printed(ro::core::Tr("Jour suivant dans %u h %02u min"), hours, minutes);
  }
  return ro::core::Printed(ro::core::Tr("Jour suivant dans %u min"), minutes);
}

void AttendanceStage::StartSession(AttendanceWindows& windows) {
  attendance_.Reset();
  windows.window.open = false;
  windows.answer = {};
  windows.toggle_asked = false;
  reset_asked_for_ = 0;
  notice_.clear();
}

ro::net::FrameOutcome AttendanceStage::ApplyFrame(const ro::net::Frame& frame,
                                                  std::uint32_t now_ms) {
  return ro::net::ApplyAttendanceFrame(frame, attendance_, now_ms);
}

std::uint32_t AttendanceStage::TakeDescribed() noexcept { return std::exchange(described_, 0); }

void AttendanceStage::Request(ro::net::Connection& link, bool link_ready) {
  if (!link_ready) {
    return;
  }
  if (const auto sent = ro::net::RequestAttendance(link); !sent) {
    ro::core::LogError("demande de présence refusée : {}", ro::core::Describe(sent.error()));
  }
}

void AttendanceStage::FollowState() {
  if (attendance_.state_seq() == seen_state_) {
    return;
  }
  seen_state_ = attendance_.state_seq();
  const ro::sim::AttendanceSnapshot& state = *attendance_.state();
  const std::string text = AttendanceResultText(state.result, state.claimed_days);
  // UN SIMPLE ÉTAT garde le dernier mot : il n'en dit pas de nouveau.
  if (!text.empty()) {
    notice_ = text;
    notice_good_ = GoodResult(state.result);
  }
}

void AttendanceStage::Advance(AttendanceWindows& windows, ro::net::Connection& link,
                              bool link_ready, const AttendanceLooks& looks, std::uint32_t now_ms) {
  ro::ui::AttendanceWindowAction answer = std::exchange(windows.answer, {});
  if (std::exchange(windows.toggle_asked, false)) {
    windows.window.open = !windows.window.open;
    if (windows.window.open) {
      Request(link, link_ready);
    }
  }
  if (attendance_.opening_seq() != seen_opening_) {
    seen_opening_ = attendance_.opening_seq();
    windows.window.open = true;
  }
  FollowState();
  if (answer.claim && link_ready) {
    if (const auto sent = ro::net::ClaimAttendance(link, attendance_); !sent) {
      ro::core::LogError("réclamation de présence refusée : {}", ro::core::Describe(sent.error()));
    }
  }
  if (answer.collect && link_ready) {
    if (const auto sent = ro::net::CollectAttendance(link, attendance_); !sent) {
      ro::core::LogError("récupération de présence refusée : {}", ro::core::Describe(sent.error()));
    }
  }
  if (answer.describe_item_id != 0) {
    described_ = answer.describe_item_id;
  }
  // MINUIT, FENÊTRE OUVERTE : une seule redemande par état reçu.
  //
  // 🔴 SEULEMENT UN COMPTE À REBOURS QUI A COURU : une présence fermée en
  // annonce zéro, et la redemander à chaque réponse bouclait. Le serveur
  // répond fenêtre à ouvrir : elle se rouvrait sous la croix et sous Échap.
  const std::optional<ro::sim::AttendanceSnapshot>& known = attendance_.state();
  const bool countdown_ran = known.has_value() && known->seconds_until_reset > 0 &&
                             known->result != ro::sim::AttendanceResult::kClosed;
  if (windows.window.open && countdown_ran && attendance_.SecondsUntilReset(now_ms) == 0 &&
      reset_asked_for_ != attendance_.state_seq()) {
    reset_asked_for_ = attendance_.state_seq();
    Request(link, link_ready);
  }
  if (windows.window.open) {
    Compose(windows.view, looks, now_ms);
  }
}

void AttendanceStage::Compose(ro::ui::AttendanceView& view, const AttendanceLooks& looks,
                              std::uint32_t now_ms) {
  view = ro::ui::AttendanceView{};
  const std::optional<ro::sim::AttendanceSnapshot>& known = attendance_.state();
  if (!known.has_value()) {
    return;
  }
  const ro::sim::AttendanceSnapshot& state = *known;
  view.known = true;
  view.closed = state.result == ro::sim::AttendanceResult::kClosed;
  // FERMÉE AVANT L'OUVERTURE, le serveur envoie la date et l'édition à venir.
  opens_on_ = view.closed ? AttendanceOpening(state.cycle_start_yyyymmdd) : std::string();
  view.preview = view.closed && !opens_on_.empty() && !state.rewards.empty();
  view.opens_on = opens_on_;
  // 🔴 LES NOMS D'ABORD, EN UNE FOIS : les vues d'item les pointent, et un
  // vecteur qui grandirait les laisserait pendre.
  names_.clear();
  names_.reserve(state.rewards.size());
  rewards_.clear();
  rewards_.reserve(state.rewards.size());
  for (const ro::sim::AttendanceReward& reward : state.rewards) {
    names_.push_back(looks.name_of ? looks.name_of(reward.item_id) : std::string());
    rewards_.push_back(ro::ui::AttendanceRewardView{
        .item = ro::ui::TradeItemView{.item_id = reward.item_id,
                                      .name = names_.back(),
                                      .icon = looks.icon_of ? looks.icon_of(reward.item_id)
                                                            : ro::ui::SkinImage{}},
        .amount = reward.amount});
  }
  const std::span<const ro::ui::AttendanceRewardView> all(rewards_);
  // UNE CASE PAR JOUR DU CYCLE.
  days_.clear();
  for (int day = 1; day <= state.cycle_length; ++day) {
    const DayBlocks blocks = BlocksOf(state, day);
    days_.push_back(ro::ui::AttendanceDayView{
        .day = day,
        // EN APERÇU, rien n'est pris ni réclamable : tout est à venir.
        .look = view.preview ? ro::ui::AttendanceDayLook::kAhead
                             : LookOf(ro::sim::DayStateOf(state, static_cast<std::uint8_t>(day))),
        .milestone = blocks.milestone,
        .event_points = blocks.event_points,
        .rewards = all.subspan(blocks.first, blocks.count)});
  }
  // LE BONUS DE LA DATE, que la réclamation du jour donne en plus.
  const DayBlocks bonus = BlocksOf(state, kBonusDay);
  view.bonus = all.subspan(bonus.first, bonus.count);
  view.bonus_event_points = bonus.event_points;
  cycle_dates_ = AttendanceCycleDates(state.cycle_start_yyyymmdd, state.cycle_length);
  countdown_ = AttendanceCountdown(attendance_.SecondsUntilReset(now_ms));
  view.days = days_;
  view.claimed_days = state.claimed_days;
  view.cycle_length = state.cycle_length;
  view.reachable_days = ro::sim::ReachableDays(state);
  view.claimed_today = state.claimed_today;
  view.can_claim = attendance_.CanClaim();
  view.web_pending = state.web_pending_count;
  view.can_collect = attendance_.CanCollect();
  view.waiting = attendance_.waiting();
  view.web_charges_left = state.web_charges_left;
  view.web_charges_max = state.web_charges_max;
  view.cycle_dates = cycle_dates_;
  view.countdown = countdown_;
  view.notice = notice_;
  view.notice_good = notice_good_;
}

}  // namespace moonclient
