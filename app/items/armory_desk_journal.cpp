// LE JOURNAL DE L'ARMURERIE DEPUIS LE BUREAU : ses pages demandées, et sa vue.
// Voir `armory_desk.h`.

#include <cstdint>
#include <ctime>

#include "ro/net/armory.h"
#include "ro/sim/armory.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "items/armory_log_words.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;

// UNE PAGE REFUSÉE POUR SA VITESSE se redemande après ce délai.
constexpr std::uint32_t kJournalRetryMs = 1000;

[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) noexcept {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

}  // namespace

void ArmoryDesk::AskJournal(std::uint64_t before, ro::net::Connection& link,
                            const ro::sim::World& world, std::uint32_t now_ms) {
  journal_retry_before_ = before;
  journal_due_ms_.reset();
  static_cast<void>(Send(ro::net::ArmoryRequest{.command = ArmoryCommand::kLog,
                                                .arg = armory_.journal().next_limit(),
                                                .log_before = before},
                         ArmorySubject{}, link, world, now_ms));
}

bool ArmoryDesk::NoteJournalVerdict(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms) {
  if (verdict.command != ArmoryCommand::kLog) {
    // UN GESTE FAIT S'ÉCRIT AU JOURNAL : il se relira. Fait en partie aussi :
    // un geste groupé rend son premier refus avec le compte de ce qu'il a fait.
    if ((verdict.result == ArmoryResult::kOk || verdict.count > 0) &&
        verdict.command != ArmoryCommand::kOpen && verdict.command != ArmoryCommand::kLooks) {
      journal_stale_ = true;
    }
    return false;
  }
  // LA RÉPONSE EN RETARD D'UNE DEMANDE EXPIRÉE ne se lit ni ne se dit.
  if (verdict.arg != armory_.journal().asked_limit()) {
    return true;
  }
  if (verdict.result == ArmoryResult::kTooFast) {
    journal_due_ms_ = now_ms + kJournalRetryMs;
    return true;
  }
  // LA PAGE ARRIVÉE SANS SES LIGNES se dit : l'onglet garde ce qu'il montrait.
  if (verdict.result == ArmoryResult::kOk && armory_.journal().unreadable()) {
    Refuse(ArmoryLocalRefusal::kUnreadableJournal, now_ms);
    return true;
  }
  // LA PAGE LUE SE VOIT À L'ONGLET ; un refus se dit.
  return verdict.result == ArmoryResult::kOk;
}

void ArmoryDesk::PumpJournal(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                             const ro::sim::World& world, std::uint32_t now_ms) {
  const bool shown = state.open && state.tab == ro::ui::ArmoryTab::kJournal &&
                     world.session().armory_organize_served && armory_.open();
  // L'ONGLET QUI S'OUVRE relit les plus récentes.
  if (shown && !journal_tab_shown_) {
    journal_stale_ = true;
  }
  journal_tab_shown_ = shown;
  if (!shown || armory_.journal().asking()) {
    return;
  }
  if (journal_due_ms_.has_value()) {
    if (Reached(now_ms, *journal_due_ms_)) {
      AskJournal(journal_retry_before_, link, world, now_ms);
    }
    return;
  }
  // 🔴 JAMAIS PENDANT QU'UNE COMMANDE ATTEND : un geste groupé ou les lots de
  // l'équipement non porté reliraient le journal à chacune de leurs commandes.
  // Il se relit une fois, quand tout s'est tu.
  if (journal_stale_ && armory_.orders().empty() && !armory_.batch().running() &&
      !armory_.unworn_running()) {
    journal_stale_ = false;
    AskJournal(0, link, world, now_ms);
  }
}

void ArmoryDesk::ComposeJournalView(const ArmoryTables& tables) {
  const ro::sim::ArmoryJournal& journal = armory_.journal();
  if (journal_composed_ != journal.revision()) {
    journal_composed_ = journal.revision();
    journal_view_.lines.clear();
    journal_view_.lines.reserve(journal.lines().size());
    const std::time_t now_s = std::time(nullptr);
    for (const ro::sim::ArmoryLogLine& line : journal.lines()) {
      journal_view_.lines.push_back(ArmoryLogLineViewOf(line, tables, now_s));
    }
  }
  journal_view_.asking = journal.asking() || journal_due_ms_.has_value();
  journal_view_.read = journal.read();
  journal_view_.more = journal.more();
}

void ArmoryDesk::ForgetJournal() {
  journal_view_ = {};
  journal_composed_.reset();
  journal_due_ms_.reset();
  journal_retry_before_ = 0;
  journal_stale_ = false;
  journal_tab_shown_ = false;
}

}  // namespace moonclient
