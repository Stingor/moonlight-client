// L'armurerie. Voir l'en-tête pour ce qui change les pièces et ce qui ne les
// change pas.

#include "ro/sim/armory.h"

#include <algorithm>
#include <utility>

#include "ro/sim/equip_location.h"

namespace ro::sim {

namespace {

// Les deux mains : une arme qui les prend toutes deux les déclare ensemble.
constexpr std::uint32_t kBothHands = kEquipWeapon | kEquipShield;

[[nodiscard]] bool NamesPiece(ArmoryCommand command) noexcept {
  return command == ArmoryCommand::kWithdraw || command == ArmoryCommand::kDepositPiece;
}

// Un instant atteint, malgré le tour de `std::uint32_t` (près de 50 jours).
[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) noexcept {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

}  // namespace

bool ArmoryPieceTwoHanded(const ArmoryPiece& piece) noexcept {
  return (piece.item.wearable_at & kBothHands) == kBothHands;
}

void Armory::Upsert(const ArmoryPiece& piece) {
  const auto at = std::ranges::lower_bound(pieces_, piece.piece_no, {}, &ArmoryPiece::piece_no);
  if (at != pieces_.end() && at->piece_no == piece.piece_no) {
    *at = piece;
  } else {
    pieces_.insert(at, piece);
  }
}

void Armory::ForgetPieces() {
  pieces_.clear();
  holder_names_.clear();
  sets_.clear();
  max_pieces_ = 0;
  expected_total_ = 0;
  received_ = 0;
  receiving_ = false;
  list_incomplete_ = false;
  ++revision_;
}

void Armory::BeginList(std::uint16_t total, std::uint16_t max_pieces,
                       std::vector<std::string> holder_names) {
  ForgetPieces();
  holder_names_ = std::move(holder_names);
  max_pieces_ = max_pieces;
  expected_total_ = total;
  pieces_.reserve(total);
  receiving_ = true;
  open_ = true;
  blocked_ = false;
}

void Armory::ReceiveListChunk(std::span<const ArmoryPiece> pieces) {
  if (!receiving_) {
    return;
  }
  for (const ArmoryPiece& piece : pieces) {
    Upsert(piece);
  }
  received_ += static_cast<int>(pieces.size());
  ++revision_;
}

void Armory::EndList(std::uint16_t total) {
  if (!receiving_) {
    return;
  }
  receiving_ = false;
  list_incomplete_ = received_ != total || expected_total_ != total;
  ++revision_;
}

void Armory::ReceivePiece(const ArmoryPiece& piece) {
  if (!open_) {
    return;
  }
  Upsert(piece);
  ++revision_;
}

void Armory::ReceivePieceGone(std::uint32_t piece_no) {
  if (!open_) {
    return;
  }
  const auto at = std::ranges::lower_bound(pieces_, piece_no, {}, &ArmoryPiece::piece_no);
  if (at != pieces_.end() && at->piece_no == piece_no) {
    pieces_.erase(at);
    ++revision_;
  }
}

void Armory::ReceiveVerdict(const ArmoryVerdict& verdict) {
  last_verdict_ = verdict;
  ++verdict_arrival_;

  // La commande jugée quitte la liste des commandes en vol. Un verdict qui
  // n'en retrouve aucune — une commande partie avant un oubli — ne lève rien.
  const auto order = std::ranges::find_if(orders_, [&verdict](const ArmoryOrder& candidate) {
    return candidate.command == verdict.command && candidate.arg == verdict.arg;
  });
  if (order != orders_.end()) {
    orders_.erase(order);
    ++orders_revision_;
  }

  // Ce que le verdict dit de la SESSION, jamais des pièces.
  if (verdict.result == ArmoryResult::kInUse) {
    blocked_ = true;
    open_ = false;
  } else if (verdict.result == ArmoryResult::kNotOpen) {
    open_ = false;
  } else if (verdict.command == ArmoryCommand::kOpen && verdict.result == ArmoryResult::kOk) {
    open_ = true;
    blocked_ = false;
  }

  if (verdict.command != ArmoryCommand::kDepositUnworn || !unworn_running_) {
    return;
  }
  // L'ENCHAÎNEMENT DES LOTS. Il continue tant qu'il en reste ET que le lot
  // précédent a rangé quelque chose : un lot qui ne range rien buterait sur la
  // même pièce sans fin. Un refus pour la vitesse se rejoue au pas suivant.
  unworn_stored_ += verdict.count;
  const bool more =
      verdict.result == ArmoryResult::kOk && verdict.remaining > 0 && verdict.count > 0;
  if (more || verdict.result == ArmoryResult::kTooFast) {
    unworn_due_ms_ = unworn_sent_ms_ + kArmoryUnwornCadenceMs;
  } else {
    StopUnworn();
  }
}

void Armory::NoteSent(ArmoryCommand command, std::uint32_t arg, std::uint32_t now_ms) {
  if (command == ArmoryCommand::kClose) {
    return;
  }
  orders_.push_back(ArmoryOrder{.command = command, .arg = arg, .sent_ms = now_ms});
  ++orders_revision_;
  if (command == ArmoryCommand::kDepositUnworn) {
    if (!unworn_running_) {
      unworn_stored_ = 0;
    }
    unworn_running_ = true;
    unworn_due_ms_.reset();
    unworn_sent_ms_ = now_ms;
  }
}

void Armory::Close() {
  ForgetPieces();
  orders_.clear();
  ++orders_revision_;
  open_ = false;
  blocked_ = false;
  StopUnworn();
}

void Armory::Forget() {
  Close();
  last_verdict_.reset();
}

void Armory::StopUnworn() noexcept {
  unworn_running_ = false;
  unworn_due_ms_.reset();
}

bool Armory::UnwornBatchDue(std::uint32_t now_ms) const noexcept {
  return unworn_running_ && unworn_due_ms_.has_value() &&
         !InFlight(ArmoryCommand::kDepositUnworn, 0) && Reached(now_ms, *unworn_due_ms_);
}

const ArmoryPiece* Armory::Find(std::uint32_t piece_no) const {
  const auto at = std::ranges::lower_bound(pieces_, piece_no, {}, &ArmoryPiece::piece_no);
  return at != pieces_.end() && at->piece_no == piece_no ? &*at : nullptr;
}

std::string_view Armory::HolderName(const ArmoryPiece& piece) const {
  if (piece.where != ArmoryWhere::kAway || piece.holder_rank == 0 ||
      piece.holder_rank > holder_names_.size()) {
    return {};
  }
  return holder_names_[piece.holder_rank - 1];
}

bool Armory::InFlight(ArmoryCommand command, std::uint32_t arg) const noexcept {
  return std::ranges::any_of(orders_, [command, arg](const ArmoryOrder& order) {
    return order.command == command && order.arg == arg;
  });
}

bool Armory::PiecePending(std::uint32_t piece_no) const noexcept {
  return std::ranges::any_of(orders_, [piece_no](const ArmoryOrder& order) {
    return NamesPiece(order.command) && order.arg == piece_no;
  });
}

bool Armory::BagSlotPending(std::uint16_t bag_slot) const noexcept {
  return std::ranges::any_of(orders_, [bag_slot](const ArmoryOrder& order) {
    return order.command == ArmoryCommand::kDeposit && order.arg == bag_slot;
  });
}

}  // namespace ro::sim
