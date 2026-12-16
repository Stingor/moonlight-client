#include "survivors/survivors_ranking_session.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ro/net/survivors_ranking.h"
#include "ro/sim/survivors_ranked.h"
#include "ro/sim/survivors_score.h"

#include "survivors/survivors_save.h"

namespace moonclient {
namespace {

namespace rn = ro::net;

[[nodiscard]] std::string BoardKeyOf(rn::SurvivorsBoardKind board) {
  switch (board) {
    case rn::SurvivorsBoardKind::kChallenge:
      return std::string(kChallengeBoardKey);
    case rn::SurvivorsBoardKind::kNight:
      return std::string(kNightBoardKey);
    case rn::SurvivorsBoardKind::kRanked:
    case rn::SurvivorsBoardKind::kUnknown:
      break;
  }
  return std::string(kRankedBoardKey);
}

[[nodiscard]] rn::SurvivorsEndReport EndReportOf(const SurvivorsPendingResult& entry) {
  const ro::sim::SurvivorsEndComponents& parts = entry.components;
  return rn::SurvivorsEndReport{.ticket = entry.ticket,
                                .survived_steps = parts.survived_steps,
                                .kill_points = parts.kill_points,
                                .kills = parts.kills,
                                .boss_kills = parts.boss_kills,
                                .level = parts.level,
                                .outcome = static_cast<std::uint8_t>(parts.outcome),
                                .journal_bytes = parts.journal_bytes};
}

// Le tableau que nomme la clé d'une entrée en attente.
[[nodiscard]] rn::SurvivorsBoardKind BoardOfKey(std::string_view board_key) noexcept {
  if (board_key == kChallengeBoardKey) return rn::SurvivorsBoardKind::kChallenge;
  if (board_key == kNightBoardKey) return rn::SurvivorsBoardKind::kNight;
  return rn::SurvivorsBoardKind::kRanked;
}

}  // namespace

SurvivorsRankingSession::SurvivorsRankingSession(std::uint16_t ruleset) : ruleset_(ruleset) {}

void SurvivorsRankingSession::LoadPending(std::vector<SurvivorsPendingResult> entries) {
  pending_ = std::move(entries);
  journals_.clear();
  resend_.clear();
}

void SurvivorsRankingSession::HoldJournal(const SurvivorsPendingResult& entry,
                                          std::vector<std::uint8_t> journal) {
  const bool held = std::ranges::any_of(pending_, [&](const SurvivorsPendingResult& kept) {
    return IsPendingResultOf(kept, entry.server_key, entry.character_id, entry.ticket);
  });
  if (!held || journal_of(entry) != nullptr) return;
  journals_.push_back(HeldJournal{.server_key = entry.server_key,
                                  .character_id = entry.character_id,
                                  .ticket = entry.ticket,
                                  .bytes = std::move(journal)});
}

const std::vector<std::uint8_t>* SurvivorsRankingSession::journal_of(
    const SurvivorsPendingResult& entry) const noexcept {
  for (const HeldJournal& held : journals_) {
    if (held.IsOf(entry)) return &held.bytes;
  }
  return nullptr;
}

void SurvivorsRankingSession::NoteCharacter(std::string server_key, std::uint32_t character_id,
                                            std::string character_name) {
  server_key_ = std::move(server_key);
  character_id_ = character_id;
  character_name_ = std::move(character_name);
  resend_.clear();
}

void SurvivorsRankingSession::NoteHandshakeVerified() {
  // Une liaison neuve : le service se tait jusqu'à la prochaine annonce.
  service_open_ = false;
  DropOutgoing();
  tickets_owed_ = 0;
  ArmResend();
}

void SurvivorsRankingSession::NoteHandshakeLost() {
  service_open_ = false;
  DropOutgoing();
  tickets_owed_ = 0;
  // Le jeton de Nuit demandé ne viendra plus.
  if (night_state_ == SurvivorsRunRanking::kAwaiting) night_state_ = SurvivorsRunRanking::kFree;
}

void SurvivorsRankingSession::NoteMapEntered() { ArmResend(); }

void SurvivorsRankingSession::NoteService(const rn::SurvivorsService& service) {
  service_seen_ = true;
  server_offset_s_ = service.server_utc_s - now_.utc_s;
  const bool served = ro::sim::RulesetServed(
      ro::sim::SurvivorsRulesetRange{.low = service.ruleset_low, .high = service.ruleset_high},
      ruleset_);
  service_open_ = served;
  // L'annonce se redit à chaque entrée en carte : la ligne ne se dit qu'une fois.
  if (!served && !told_unserved_) {
    told_unserved_ = true;
    Say({.kind = SurvivorsRankingNoticeKind::kRulesetNotServed});
  }
}

void SurvivorsRankingSession::NoteFrame(const rn::SurvivorsTicket& ticket) {
  // Un jeton que rien n'a demandé, ou qui répond à une demande plus ancienne,
  // s'ignore ; de même un jeton que rien n'attend plus.
  if (tickets_owed_ == 0) return;
  --tickets_owed_;
  if (tickets_owed_ != 0) return;
  if (night_state_ == SurvivorsRunRanking::kAwaiting) {
    NoteNightTicket(ticket);
    return;
  }
  if (run_state_ != SurvivorsRunRanking::kAwaiting) return;
  // L'échéance se juge à l'arrivée : un jeton tardif fait une partie libre.
  if (now_.steady_ms >= run_deadline_ms_) {
    FreeRun({.kind = SurvivorsRankingNoticeKind::kTicketSilent});
    return;
  }
  if (ticket.result != rn::SurvivorsTicketResult::kGranted) {
    FreeRun({.kind = SurvivorsRankingNoticeKind::kTicketRefused, .ticket_result = ticket.result});
    return;
  }
  if (run_request_.board == rn::SurvivorsBoardKind::kChallenge &&
      !ro::sim::ChallengeTicketMatches(ticket.seed, ticket.issued_at_utc_s)) {
    FreeRun({.kind = SurvivorsRankingNoticeKind::kChallengeSeedMismatch});
    return;
  }
  run_ticket_ = ticket;
  run_state_ = SurvivorsRunRanking::kRanked;
}

void SurvivorsRankingSession::NoteFrame(const rn::SurvivorsResult& result) {
  const auto found =
      std::find_if(pending_.begin(), pending_.end(), [&](const SurvivorsPendingResult& entry) {
        return IsPendingResultOf(entry, server_key_, character_id_, result.ticket);
      });
  if (found == pending_.end()) return;
  const SurvivorsPendingResult entry = *found;
  Remove(static_cast<std::size_t>(found - pending_.begin()));
  if (submitted_ticket_ == result.ticket) run_result_ = result;
  if (submitted_night_ == result.ticket) night_result_ = result;

  SurvivorsRankingNotice notice{.result = result,
                                .local_score = entry.local_score,
                                .ended_at_utc_s = entry.ended_at_utc_s,
                                .board = BoardOfKey(entry.board_key)};
  if (result.verdict == rn::SurvivorsVerdict::kUnknownTicket) {
    notice.kind = SurvivorsRankingNoticeKind::kResultLost;
    Say(notice);
    return;
  }
  notice.kind = SurvivorsRankingNoticeKind::kVerdict;
  Say(notice);
  const bool accepted = result.verdict == rn::SurvivorsVerdict::kAccepted ||
                        result.verdict == rn::SurvivorsVerdict::kPersonalBest;
  if (accepted && result.score != entry.local_score) {
    notice.kind = SurvivorsRankingNoticeKind::kScoreMismatch;
    Say(notice);
  }
}

void SurvivorsRankingSession::NoteFrame(const rn::SurvivorsBoardPage& page) {
  SurvivorsHeldPage held{.page = page, .received_at_ms = now_.steady_ms};
  switch (page.key.board) {
    case rn::SurvivorsBoardKind::kRanked:
      if (ranked_asked_ == page.key) ranked_page_ = std::move(held);
      break;
    case rn::SurvivorsBoardKind::kChallenge:
      if (challenge_asked_ == page.key) challenge_page_ = std::move(held);
      break;
    case rn::SurvivorsBoardKind::kNight:
      if (night_asked_ == page.key) night_page_ = std::move(held);
      break;
    case rn::SurvivorsBoardKind::kUnknown:
      break;
  }
}

void SurvivorsRankingSession::Tick(const SurvivorsRankingNow& now) {
  now_ = now;
  if (run_state_ == SurvivorsRunRanking::kAwaiting && now_.steady_ms >= run_deadline_ms_) {
    FreeRun({.kind = SurvivorsRankingNoticeKind::kTicketSilent});
  }
  if (!service_open_) return;
  if (begin_due_ms_ && run_state_ == SurvivorsRunRanking::kAwaiting &&
      now_.steady_ms >= *begin_due_ms_) {
    SendRunBegin();
  }
  // Un renvoi au plus par image ; une entrée morte s'oublie sans partir.
  while (!resend_.empty()) {
    const std::uint32_t ticket = resend_.front();
    resend_.erase(resend_.begin());
    const auto found =
        std::find_if(pending_.begin(), pending_.end(), [&](const SurvivorsPendingResult& entry) {
          return IsPendingResultOf(entry, server_key_, character_id_, ticket);
        });
    if (found == pending_.end()) continue;
    const std::int64_t server_now_s = now_.utc_s + server_offset_s_;
    if (found->issued_at_utc_s + kSurvivorsTicketLifetimeS <= server_now_s) {
      const SurvivorsPendingResult entry = *found;
      Remove(static_cast<std::size_t>(found - pending_.begin()));
      Say({.kind = SurvivorsRankingNoticeKind::kResultExpired,
           .local_score = entry.local_score,
           .ended_at_utc_s = entry.ended_at_utc_s,
           .board = BoardOfKey(entry.board_key)});
      continue;
    }
    Send(*found);
    return;
  }
}

SurvivorsRunRanking SurvivorsRankingSession::AskTicket(const SurvivorsTicketRequest& request) {
  run_request_ = request;
  begin_due_ms_.reset();
  run_ticket_.reset();
  submitted_ticket_.reset();
  run_result_.reset();
  ForgetNight();
  if (!request.neutral_start || request.board == rn::SurvivorsBoardKind::kUnknown) {
    run_state_ = SurvivorsRunRanking::kFree;
    return run_state_;
  }
  if (!service_open_) {
    run_state_ = SurvivorsRunRanking::kFree;
    if (!service_seen_ && !told_absent_) {
      told_absent_ = true;
      Say({.kind = SurvivorsRankingNoticeKind::kServiceAbsent});
    }
    return run_state_;
  }
  run_state_ = SurvivorsRunRanking::kAwaiting;
  const std::int64_t ready_ms =
      night_asked_ms_ ? *night_asked_ms_ + kSurvivorsTicketCadenceMs : now_.steady_ms;
  run_deadline_ms_ = std::max(now_.steady_ms, ready_ms) + kSurvivorsTicketWaitMs;
  if (ready_ms > now_.steady_ms) {
    begin_due_ms_ = ready_ms;
    return run_state_;
  }
  SendRunBegin();
  return run_state_;
}

void SurvivorsRankingSession::SendRunBegin() {
  begin_due_ms_.reset();
  if (Push(rn::EncodeSurvivorsBegin(rn::SurvivorsTicketAsk{.ruleset = ruleset_,
                                                           .arena_id = run_request_.arena_id,
                                                           .class_id = run_request_.class_id,
                                                           .board = run_request_.board}))) {
    ++begins_queued_;
  }
}

void SurvivorsRankingSession::ForgetRun() noexcept {
  begin_due_ms_.reset();
  run_state_ = SurvivorsRunRanking::kNotAsked;
  run_ticket_.reset();
  // L'écran de fin de la partie suivante ne montre pas le verdict de celle-ci.
  submitted_ticket_.reset();
  run_result_.reset();
  ForgetNight();
}

void SurvivorsRankingSession::ForgetNight() noexcept {
  won_ticket_.reset();
  night_state_ = SurvivorsRunRanking::kNotAsked;
  night_ticket_.reset();
  submitted_night_.reset();
  night_result_.reset();
}

void SurvivorsRankingSession::AskNight() {
  if (night_state_ != SurvivorsRunRanking::kNotAsked) return;
  night_state_ = SurvivorsRunRanking::kFree;
  if (!won_ticket_ || run_request_.board != rn::SurvivorsBoardKind::kRanked) return;
  // La victoire refusée n'a pas de Nuit ; celle dont le verdict tarde la demande
  // quand même : le serveur lit les trames dans l'ordre, et aura déjà jugé.
  const bool refused = run_result_ && run_result_->verdict != rn::SurvivorsVerdict::kAccepted &&
                       run_result_->verdict != rn::SurvivorsVerdict::kPersonalBest;
  if (refused) return;
  if (!Push(rn::EncodeSurvivorsBegin(
          rn::SurvivorsTicketAsk{.ruleset = ruleset_,
                                 .arena_id = run_request_.arena_id,
                                 .class_id = run_request_.class_id,
                                 .board = rn::SurvivorsBoardKind::kNight}))) {
    return;
  }
  ++begins_queued_;
  night_asked_ms_ = now_.steady_ms;
  night_state_ = SurvivorsRunRanking::kAwaiting;
}

void SurvivorsRankingSession::NoteNightTicket(const rn::SurvivorsTicket& ticket) {
  // LA NUIT EST CELLE DE LA PARTIE GAGNÉE, ou n'est pas classée : le journal se
  // rejouera sous cette graine.
  const bool same_run = won_ticket_ && ticket.seed == won_ticket_->seed &&
                        ticket.issued_at_utc_s == won_ticket_->issued_at_utc_s;
  if (ticket.result == rn::SurvivorsTicketResult::kGranted && same_run) {
    night_ticket_ = ticket;
    night_state_ = SurvivorsRunRanking::kRanked;
    return;
  }
  night_state_ = SurvivorsRunRanking::kFree;
  Say({.kind = SurvivorsRankingNoticeKind::kTicketRefused,
       .ticket_result = ticket.result,
       .board = rn::SurvivorsBoardKind::kNight});
}

void SurvivorsRankingSession::ReportNight(const SurvivorsRunEnd& end) {
  if (night_state_ != SurvivorsRunRanking::kRanked || !night_ticket_) return;
  const rn::SurvivorsTicket ticket = *night_ticket_;
  night_state_ = SurvivorsRunRanking::kFree;
  night_ticket_.reset();
  const std::uint32_t night_steps = ro::sim::NightStepsOf(end.tally);
  if (night_steps == 0) return;
  std::optional<SurvivorsPendingResult> entry =
      EntryOf(end, ticket, rn::SurvivorsBoardKind::kNight, night_steps);
  if (!entry) return;
  // Une Nuit figée est une Nuit finie : elle repart avec la prochaine connexion.
  if (Submit(std::move(*entry), end.journal, service_open_ && !end.frozen_by_link_loss)) {
    submitted_night_ = ticket.ticket;
  }
}

void SurvivorsRankingSession::ReportEnd(const SurvivorsRunEnd& end) {
  if (run_state_ != SurvivorsRunRanking::kRanked || !run_ticket_) return;
  const rn::SurvivorsTicket ticket = *run_ticket_;
  run_state_ = SurvivorsRunRanking::kNotAsked;
  run_ticket_.reset();
  if (end.frozen_by_link_loss) return;
  std::optional<SurvivorsPendingResult> entry =
      EntryOf(end, ticket, run_request_.board, ro::sim::SurvivorsScore(end.tally));
  if (!entry || !Submit(std::move(*entry), end.journal, service_open_)) return;
  submitted_ticket_ = ticket.ticket;
  won_ticket_ = ticket;
}

std::optional<SurvivorsPendingResult> SurvivorsRankingSession::EntryOf(
    const SurvivorsRunEnd& end, const rn::SurvivorsTicket& ticket, rn::SurvivorsBoardKind board,
    std::uint64_t local_score) const {
  const auto journal_bytes = static_cast<std::uint32_t>(
      std::min<std::size_t>(end.journal.size(), std::numeric_limits<std::uint32_t>::max()));
  const std::optional<ro::sim::SurvivorsEndComponents> components =
      ro::sim::EndComponentsOf(end.tally, journal_bytes);
  if (!components) return std::nullopt;
  return SurvivorsPendingResult{.server_key = server_key_,
                                .character_id = character_id_,
                                .character_name = character_name_,
                                .ticket = ticket.ticket,
                                .issued_at_utc_s = ticket.issued_at_utc_s,
                                .ruleset = ruleset_,
                                .arena_key = run_request_.arena_key,
                                .class_key = run_request_.class_key,
                                .board_key = BoardKeyOf(board),
                                .seed = ticket.seed,
                                .components = *components,
                                .local_score = local_score,
                                .ended_at_utc_s = now_.utc_s};
}

bool SurvivorsRankingSession::Submit(SurvivorsPendingResult entry,
                                     const std::vector<std::uint8_t>& journal, bool now_open) {
  if (!IsSendablePendingResult(entry)) return false;
  pending_.push_back(entry);
  if (ro::sim::RulesetSendsJournal(entry.ruleset)) HoldJournal(entry, journal);
  if (now_open) {
    Send(pending_.back());
    return true;
  }
  // Service fermé : l'entrée part à la prochaine annonce.
  resend_.push_back(entry.ticket);
  changes_.push_back({.kind = SurvivorsPendingChangeKind::kAdd, .entry = std::move(entry)});
  return true;
}

bool SurvivorsRankingSession::AskBoard(const rn::SurvivorsBoardAsk& ask) {
  if (!service_open_ || ask.ruleset != ruleset_) return false;
  if (last_board_ask_ms_ && now_.steady_ms < board_ready_at_ms()) return false;
  std::optional<std::vector<std::uint8_t>> frame = rn::EncodeSurvivorsBoardAsk(ask);
  if (!frame) return false;
  last_board_ask_ms_ = now_.steady_ms;
  if (ask.board == rn::SurvivorsBoardKind::kRanked) ranked_asked_ = ask;
  if (ask.board == rn::SurvivorsBoardKind::kChallenge) challenge_asked_ = ask;
  if (ask.board == rn::SurvivorsBoardKind::kNight) night_asked_ = ask;
  Push(std::move(frame));
  return true;
}

std::vector<std::vector<std::uint8_t>> SurvivorsRankingSession::TakeOutgoing() {
  if (!service_open_) DropOutgoing();
  tickets_owed_ += std::exchange(begins_queued_, 0);
  return std::exchange(outgoing_, {});
}

std::vector<SurvivorsPendingChange> SurvivorsRankingSession::TakePendingChanges() {
  return std::exchange(changes_, {});
}

std::vector<SurvivorsRankingNotice> SurvivorsRankingSession::TakeNotices() {
  return std::exchange(notices_, {});
}

std::optional<std::uint64_t> SurvivorsRankingSession::ranked_seed() const noexcept {
  if (run_state_ != SurvivorsRunRanking::kRanked || !run_ticket_) return std::nullopt;
  return run_ticket_->seed;
}

const rn::SurvivorsTicket* SurvivorsRankingSession::ranked_ticket() const noexcept {
  if (run_state_ != SurvivorsRunRanking::kRanked || !run_ticket_) return nullptr;
  return &*run_ticket_;
}

const SurvivorsHeldPage* SurvivorsRankingSession::page(
    rn::SurvivorsBoardKind board, const SurvivorsBoardShown& shown) const noexcept {
  const std::optional<SurvivorsHeldPage>& held =
      board == rn::SurvivorsBoardKind::kChallenge ? challenge_page_
      : board == rn::SurvivorsBoardKind::kNight   ? night_page_
                                                  : ranked_page_;
  if (board == rn::SurvivorsBoardKind::kUnknown || !held ||
      held->page.key.arena_id != shown.arena_id || held->page.key.class_id != shown.class_id) {
    return nullptr;
  }
  return &*held;
}

std::int64_t SurvivorsRankingSession::board_ready_at_ms() const noexcept {
  return last_board_ask_ms_ ? *last_board_ask_ms_ + kSurvivorsBoardCadenceMs : 0;
}

bool SurvivorsRankingSession::IsOurs(const SurvivorsPendingResult& entry) const {
  return entry.server_key == server_key_ && entry.character_id == character_id_;
}

bool SurvivorsRankingSession::Push(std::optional<std::vector<std::uint8_t>> frame) {
  if (!service_open_ || !frame) return false;
  outgoing_.push_back(std::move(*frame));
  return true;
}

void SurvivorsRankingSession::DropOutgoing() noexcept {
  outgoing_.clear();
  begins_queued_ = 0;
}

void SurvivorsRankingSession::Say(SurvivorsRankingNotice notice) {
  notices_.push_back(std::move(notice));
}

void SurvivorsRankingSession::FreeRun(SurvivorsRankingNotice notice) {
  run_state_ = SurvivorsRunRanking::kFree;
  run_ticket_.reset();
  notice.board = run_request_.board;
  Say(std::move(notice));
}

void SurvivorsRankingSession::ArmResend() {
  resend_.clear();
  for (const SurvivorsPendingResult& entry : pending_) {
    if (IsOurs(entry)) resend_.push_back(entry.ticket);
  }
}

void SurvivorsRankingSession::Send(SurvivorsPendingResult& entry) {
  if (ro::sim::RulesetSendsJournal(entry.ruleset)) {
    std::vector<std::vector<std::uint8_t>> chunks;
    if (const std::vector<std::uint8_t>* journal = journal_of(entry)) {
      chunks = rn::EncodeSurvivorsJournalChunks(entry.ticket, *journal);
    }
    if (chunks.empty()) {
      Say({.kind = SurvivorsRankingNoticeKind::kJournalUnsent,
           .local_score = entry.local_score,
           .ended_at_utc_s = entry.ended_at_utc_s});
    }
    for (std::vector<std::uint8_t>& chunk : chunks) Push(std::move(chunk));
  }
  Push(rn::EncodeSurvivorsEnd(EndReportOf(entry)));
  ++entry.send_count;
  entry.last_sent_utc_s = now_.utc_s;
  changes_.push_back({.kind = SurvivorsPendingChangeKind::kAdd, .entry = entry});
}

void SurvivorsRankingSession::Remove(std::size_t index) {
  SurvivorsPendingResult entry = pending_[index];
  pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(index));
  std::erase_if(journals_, [&](const HeldJournal& held) { return held.IsOf(entry); });
  std::erase(resend_, entry.ticket);
  changes_.push_back({.kind = SurvivorsPendingChangeKind::kRemove, .entry = std::move(entry)});
}

}  // namespace moonclient
