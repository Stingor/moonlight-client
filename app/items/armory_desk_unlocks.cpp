// LE BUREAU DE L'ARMURERIE, sa part du déblocage groupé : « Débloquer les
// looks rangés » lie au compte, un par un, chaque costume rangé qui débloque un
// look manquant. Voir `items/armory_desk.h`.
//
// UN DÉBLOCAGE À LA FOIS : le suivant part au verdict du précédent, comme le
// ferait le joueur vignette après vignette. Le serveur range les commandes en
// file ; il n'en refuse que pour qui l'inonde, et ce refus fait attendre la
// file avant de rejouer le même costume.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>

#include "ro/core/i18n.h"
#include "ro/net/armory.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;

// L'attente de la file après un refus pour la vitesse.
constexpr std::uint32_t kUnlockRetryMs = 1000;

// L'INSTANT EST-IL ATTEINT ? Les horloges du client tournent sur 32 bits :
// la différence se lit signée.
[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

}  // namespace

void ArmoryDesk::QueueUnlocks(std::span<const std::uint32_t> pieces) {
  // UN SEUL LOT À LA FOIS : le bouton est fermé tant qu'il court.
  if (UnlocksWaiting() > 0) {
    return;
  }
  unlocks_ = {};
  unlocks_.queue.assign(pieces.begin(), pieces.end());
}

void ArmoryDesk::SendQueuedUnlock(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                                  const ro::sim::World& world, std::uint32_t now_ms) {
  if (UnlocksWaiting() == 0) {
    return;
  }
  // LA FENÊTRE FERMÉE OU L'ARMURERIE RENDUE : le reste ne part pas, et le
  // bilan dit ce qui a été fait.
  if (!state.open || !Held()) {
    ReportUnlockSummary(true, now_ms);
    unlocks_ = {};
    return;
  }
  if (unlocks_.in_flight != 0 || unlocks_.queue.empty() || !Reached(now_ms, unlocks_.resume_ms)) {
    return;
  }
  // UN GESTE DE LA GARDE-ROBE PART SEUL : celui du joueur passe d'abord.
  if (std::ranges::any_of(
          sent_, [](const Sent& sent) { return ro::net::ArmoryIsWardrobeCommand(sent.command); })) {
    return;
  }
  const std::uint32_t piece_no = unlocks_.queue.front();
  if (!Send(ArmoryCommand::kLookUnlock, piece_no, PieceName(piece_no), link, world, now_ms)) {
    ReportUnlockSummary(true, now_ms);
    unlocks_ = {};
    return;
  }
  unlocks_.queue.pop_front();
  unlocks_.in_flight = piece_no;
}

bool ArmoryDesk::NoteUnlockVerdict(const ro::sim::ArmoryVerdict& verdict,
                                   const ArmorySubject& subject, std::uint32_t now_ms) {
  if (verdict.command != ArmoryCommand::kLookUnlock || unlocks_.in_flight == 0 ||
      verdict.arg != unlocks_.in_flight) {
    return false;
  }
  const std::uint32_t piece_no = unlocks_.in_flight;
  unlocks_.in_flight = 0;
  if (verdict.result == ArmoryResult::kTooFast) {
    unlocks_.queue.push_front(piece_no);
    unlocks_.resume_ms = now_ms + kUnlockRetryMs;
    return true;
  }
  // UN DÉBLOCAGE FAIT SE TAIT : le panneau de révélation le montre, et le
  // bilan le compte. Un refus se dit, avec le costume qu'il nomme.
  if (verdict.result == ArmoryResult::kOk) {
    ++unlocks_.unlocked;
  } else {
    ++unlocks_.refused;
    Report(ArmoryVerdictNotice(verdict, subject), now_ms);
  }
  if (unlocks_.queue.empty()) {
    ReportUnlockSummary(false, now_ms);
    unlocks_ = {};
  }
  return true;
}

void ArmoryDesk::ReportUnlockSummary(bool interrupted, std::uint32_t now_ms) {
  std::array<char, 256> line = {};
  if (interrupted) {
    std::snprintf(line.data(), line.size(),
                  ro::core::Tr("Déblocage interrompu : %d look(s) débloqué(s), %zu non tenté(s)."),
                  unlocks_.unlocked, UnlocksWaiting());
  } else if (unlocks_.refused > 0) {
    std::snprintf(line.data(), line.size(),
                  ro::core::Tr("Déblocage terminé : %d look(s) débloqué(s), %d refusé(s)."),
                  unlocks_.unlocked, unlocks_.refused);
  } else {
    std::snprintf(line.data(), line.size(),
                  ro::core::Tr("Déblocage terminé : %d look(s) débloqué(s)."), unlocks_.unlocked);
  }
  Report(ArmoryNotice{.text = line.data(),
                      .tone = interrupted || unlocks_.refused > 0 ? ro::ui::ArmoryTone::kRefusal
                                                                  : ro::ui::ArmoryTone::kDone},
         now_ms);
}

}  // namespace moonclient
