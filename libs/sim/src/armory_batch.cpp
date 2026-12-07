#include "ro/sim/armory_batch.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace ro::sim {

namespace {

// Un instant atteint, malgré le tour de `std::uint32_t` (près de 50 jours).
[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) noexcept {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

[[nodiscard]] bool IsMany(ArmoryCommand command) noexcept {
  return command == ArmoryCommand::kWithdrawMany || command == ArmoryCommand::kDepositMany;
}

}  // namespace

std::uint32_t ArmoryManyPaceMs(ArmoryCommand command, std::size_t entries) noexcept {
  const auto count = static_cast<std::uint32_t>(entries);
  const std::uint32_t units =
      command == ArmoryCommand::kDepositMany
          ? (count * kArmoryDepositManyUnitsPerEntry) + kArmoryDepositManyUnitsBase
          : (count * kArmoryWithdrawManyUnitsPerEntry) + kArmoryWithdrawManyUnitsBase;
  return std::max(kArmoryManyCadenceMs, units * kArmoryBudgetUnitMs);
}

bool ArmoryRefusalIsPerEntry(ArmoryResult result) noexcept {
  switch (result) {
    case ArmoryResult::kNoPiece:
    case ArmoryResult::kPieceAway:
    case ArmoryResult::kAlreadyStored:
    case ArmoryResult::kNotInBag:
    case ArmoryResult::kNotEquipment:
    case ArmoryResult::kRental:
    case ArmoryResult::kBound:
    case ArmoryResult::kEquipSwitch:
    case ArmoryResult::kNotStorable:
    case ArmoryResult::kDuplicate:
    case ArmoryResult::kItemGone:
    case ArmoryResult::kEquipLocked:
    case ArmoryResult::kFull:
    case ArmoryResult::kCostumesFull:
    case ArmoryResult::kNoUniqueId:
      return true;
    default:
      return false;
  }
}

bool ArmoryBatch::Start(ArmoryCommand command, std::vector<std::uint32_t> entries) {
  if (running_ || !IsMany(command) || entries.empty()) {
    return false;
  }
  running_ = true;
  tally_ = ArmoryBatchTally{.command = command, .asked = static_cast<int>(entries.size())};
  entries_ = std::move(entries);
  next_ = 0;
  in_flight_ = 0;
  request_no_ = 0;
  due_ms_.reset();
  return true;
}

std::size_t ArmoryBatch::NextChunkSize() const noexcept {
  return std::min(entries_.size() - next_, kArmoryManyMost);
}

std::optional<ArmoryBatchChunk> ArmoryBatch::Due(std::uint32_t now_ms) const {
  if (!running_ || in_flight_ != 0 || next_ >= entries_.size() ||
      (due_ms_.has_value() && !Reached(now_ms, *due_ms_))) {
    return std::nullopt;
  }
  // UN NUMÉRO NEUF par commande, jamais nul : un verdict d'une commande
  // abandonnée ne répond pas à la suivante.
  std::uint32_t request_no = last_request_no_ + 1;
  if (request_no == 0) {
    request_no = 1;
  }
  const auto first = entries_.begin() + static_cast<std::ptrdiff_t>(next_);
  return ArmoryBatchChunk{
      .command = tally_.command,
      .request_no = request_no,
      .entries = std::vector<std::uint32_t>(
          first, std::next(first, static_cast<std::ptrdiff_t>(NextChunkSize())))};
}

void ArmoryBatch::NoteSent(std::uint32_t request_no, std::uint32_t now_ms) {
  if (!running_ || in_flight_ != 0 || next_ >= entries_.size()) {
    return;
  }
  in_flight_ = NextChunkSize();
  request_no_ = request_no;
  last_request_no_ = request_no;
  sent_ms_ = now_ms;
  due_ms_.reset();
}

bool ArmoryBatch::ReceiveVerdict(const ArmoryVerdict& verdict) {
  if (!running_ || in_flight_ == 0 || verdict.command != tally_.command ||
      verdict.arg != request_no_) {
    return false;
  }
  const std::size_t sent = in_flight_;
  in_flight_ = 0;
  // RIEN N'A EU LIEU : la même commande repart au pas suivant.
  if (verdict.result == ArmoryResult::kTooFast) {
    due_ms_ = sent_ms_ + ArmoryManyPaceMs(tally_.command, sent);
    return true;
  }
  const std::size_t done = std::min<std::size_t>(verdict.count, sent);
  tally_.done += static_cast<int>(done);
  tally_.not_done += static_cast<int>(sent - done);
  const std::uint32_t refused_rank = verdict.piece_no & kArmoryManyRankMask;
  const std::uint32_t stopped_rank =
      (verdict.piece_no >> kArmoryManyStopShift) & kArmoryManyByteMask;
  const auto stop = static_cast<ArmoryResult>(verdict.piece_no >> kArmoryManyStopResultShift);
  if (verdict.result != ArmoryResult::kOk && tally_.first_refusal == ArmoryResult::kOk) {
    tally_.first_refusal = verdict.result;
    // UN REFUS DE CONTEXTE — la garde, le sac, la base — ne tient pas à la
    // pièce de son rang : il ne la nomme pas.
    if (ArmoryRefusalIsPerEntry(verdict.result) && refused_rank >= 1 && refused_rank <= sent) {
      tally_.first_refused_entry = entries_[next_ + refused_rank - 1];
    }
  }
  next_ += sent;
  // L'ARRÊT DIT PAR LE SERVEUR, ou, sans lui, un premier refus de session :
  // celui-là arrête aussi la commande où il tombe.
  const bool session_refused =
      verdict.result != ArmoryResult::kOk && !ArmoryRefusalIsPerEntry(verdict.result);
  if (stopped_rank != 0 || session_refused) {
    tally_.stop_refusal = stopped_rank != 0 && stop != ArmoryResult::kOk ? stop : verdict.result;
    // UN ARRÊT SANS RAISON — un serveur fautif — se dit comme un échec.
    if (tally_.stop_refusal == ArmoryResult::kOk) {
      tally_.stop_refusal = ArmoryResult::kFail;
    }
    tally_.not_done += static_cast<int>(entries_.size() - next_);
    next_ = entries_.size();
    Finish(true);
  } else if (next_ >= entries_.size()) {
    Finish(false);
  } else {
    due_ms_ = sent_ms_ + ArmoryManyPaceMs(tally_.command, sent);
  }
  return true;
}

void ArmoryBatch::Abort() {
  if (!running_) {
    return;
  }
  tally_.not_done += static_cast<int>(entries_.size() - next_);
  next_ = entries_.size();
  in_flight_ = 0;
  Finish(true);
}

void ArmoryBatch::Skip(std::uint32_t entry, ArmoryResult reason) {
  if (!running_) {
    return;
  }
  // La commande en vol ne se retouche pas : son verdict compte ses entrées.
  const auto first = entries_.begin() + static_cast<std::ptrdiff_t>(next_ + in_flight_);
  const auto skipped = std::find(first, entries_.end(), entry);
  if (skipped == entries_.end()) {
    return;
  }
  entries_.erase(skipped);
  ++tally_.not_done;
  if (tally_.first_refusal == ArmoryResult::kOk) {
    tally_.first_refusal = reason;
    tally_.first_refused_entry = entry;
  }
  if (in_flight_ == 0 && next_ >= entries_.size()) {
    Finish(false);
  }
}

void ArmoryBatch::Forget() noexcept {
  running_ = false;
  entries_.clear();
  next_ = 0;
  in_flight_ = 0;
  request_no_ = 0;
  due_ms_.reset();
}

bool ArmoryBatch::Holds(ArmoryCommand command, std::uint32_t entry) const noexcept {
  if (!running_ || command != tally_.command) {
    return false;
  }
  const auto first = entries_.begin() + static_cast<std::ptrdiff_t>(next_);
  return std::find(first, entries_.end(), entry) != entries_.end();
}

void ArmoryBatch::Finish(bool stopped) {
  running_ = false;
  tally_.stopped = stopped;
  due_ms_.reset();
  request_no_ = 0;
  ++finished_revision_;
}

}  // namespace ro::sim
