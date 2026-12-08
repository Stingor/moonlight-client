// L'armurerie. Voir l'en-tête pour ce qui change les pièces et les sets, et ce
// qui ne les change pas.

#include "ro/sim/armory.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "ro/sim/equip_location.h"

namespace ro::sim {

namespace {

[[nodiscard]] bool NamesPiece(ArmoryCommand command) noexcept {
  return command == ArmoryCommand::kWithdraw || command == ArmoryCommand::kDepositPiece ||
         command == ArmoryCommand::kLookUnlock;
}

// Un instant atteint, malgré le tour de `std::uint32_t` (près de 50 jours).
[[nodiscard]] bool Reached(std::uint32_t now_ms, std::uint32_t due_ms) noexcept {
  return static_cast<std::int32_t>(now_ms - due_ms) >= 0;
}

}  // namespace

bool ArmoryIsSetCommand(ArmoryCommand command) noexcept {
  return (command >= ArmoryCommand::kSetCreate && command <= ArmoryCommand::kSetStore) ||
         command == ArmoryCommand::kSetCopy || command == ArmoryCommand::kSetStyle ||
         command == ArmoryCommand::kSetMove;
}

ArmoryShelf ArmoryShelfOf(const InventoryItem& item) noexcept {
  return ItemCategoryOf(item) == ItemCategory::kArmor && IsCostumeLocation(item.wearable_at)
             ? ArmoryShelf::kCostumes
             : ArmoryShelf::kPieces;
}

std::uint16_t ArmoryCommandSet(ArmoryCommand command, std::uint32_t arg) noexcept {
  if (!ArmoryIsSetCommand(command) || command == ArmoryCommand::kSetCreate) {
    return 0;
  }
  return static_cast<std::uint16_t>(arg & kArmorySetNoMask);
}

std::uint32_t ArmoryOrderKey(ArmoryCommand command, std::uint32_t arg,
                             std::uint32_t piece_no) noexcept {
  // LA DEMANDE DES LOOKS se désigne par zéro, quel que soit son drapeau.
  if (command == ArmoryCommand::kLooks) {
    return 0;
  }
  return command == ArmoryCommand::kFavorite ? piece_no : arg;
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
  max_costumes_ = 0;
  max_sets_ = 0;
  shelves_known_ = false;
  expected_total_ = 0;
  received_ = 0;
  receiving_ = false;
  list_incomplete_ = false;
  ++revision_;
}

void Armory::BeginList(std::uint16_t total, std::uint16_t max_pieces, std::uint16_t max_costumes,
                       std::vector<std::string> holder_names) {
  list_begun_ = true;
  list_skipped_ = !pending_opens_.empty() && pending_opens_.front().abandoned;
  if (list_skipped_) {
    return;
  }
  ForgetPieces();
  holder_names_ = std::move(holder_names);
  max_pieces_ = max_pieces;
  max_costumes_ = max_costumes;
  shelves_known_ = true;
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
  const ArmoryPiece* const before = Find(piece.piece_no);
  const bool enters_stored = piece.where == ArmoryWhere::kStored &&
                             (before == nullptr || before->where != ArmoryWhere::kStored);
  // CE QU'UN GESTE RANGE : une pièce qui entre rangée, neuve ou revenue,
  // pendant qu'une commande attend son verdict ; ou la pièce rangée qu'un
  // déblocage en vol vient de lier, dont le look s'ouvre derrière elle.
  const bool unlocked =
      piece.where == ArmoryWhere::kStored && InFlight(ArmoryCommand::kLookUnlock, piece.piece_no);
  if ((enters_stored && !orders_.empty()) || unlocked) {
    stored_since_verdict_.push_back(piece);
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

void Armory::ReceiveSetList(std::uint16_t max_sets, std::vector<ArmorySet> sets) {
  if (!open_) {
    return;
  }
  // Par numéro ; un numéro répété ne se garde qu'une fois, le dernier venu.
  std::ranges::stable_sort(sets, {}, &ArmorySet::set_no);
  std::vector<ArmorySet> kept;
  kept.reserve(sets.size());
  for (ArmorySet& set : sets) {
    if (!kept.empty() && kept.back().set_no == set.set_no) {
      kept.back() = std::move(set);
    } else {
      kept.push_back(std::move(set));
    }
  }
  sets_ = std::move(kept);
  max_sets_ = max_sets;
  ++revision_;
}

void Armory::ReceiveSet(ArmorySet set) {
  if (!open_) {
    return;
  }
  const auto at = std::ranges::lower_bound(sets_, set.set_no, {}, &ArmorySet::set_no);
  if (at != sets_.end() && at->set_no == set.set_no) {
    set.color = at->color;
    set.locked = at->locked;
    *at = std::move(set);
  } else {
    sets_.insert(at, std::move(set));
  }
  ++revision_;
}

void Armory::ReceiveSetStyles(std::span<const ArmorySetStyle> styles) {
  if (!open_) {
    return;
  }
  bool changed = false;
  for (const ArmorySetStyle& style : styles) {
    const auto at = std::ranges::lower_bound(sets_, style.set_no, {}, &ArmorySet::set_no);
    if (at == sets_.end() || at->set_no != style.set_no ||
        (at->color == style.color && at->locked == style.locked)) {
      continue;
    }
    at->color = style.color;
    at->locked = style.locked;
    changed = true;
  }
  if (changed) {
    ++revision_;
  }
}

void Armory::ReceiveSetGone(std::uint16_t set_no) {
  if (!open_) {
    return;
  }
  const auto at = std::ranges::lower_bound(sets_, set_no, {}, &ArmorySet::set_no);
  if (at != sets_.end() && at->set_no == set_no) {
    sets_.erase(at);
    ++revision_;
  }
}

void Armory::ReceiveLookChunk(const ArmoryLookChunk& chunk) {
  if (!open_) {
    return;
  }
  looks_.ReceiveChunk(chunk);
}

void Armory::ReceiveLogPage(std::vector<ArmoryLogLine> lines) {
  if (!open_) {
    return;
  }
  journal_.ReceivePage(std::move(lines));
}

void Armory::ReceiveLooksWorn(std::vector<ArmoryWornPlace> worn) {
  if (!open_) {
    return;
  }
  looks_.ReceiveWorn(std::move(worn));
}

void Armory::ReceiveLooksOpened(const ArmoryLooksOpened& opened) {
  if (!open_) {
    return;
  }
  ArmoryLookNews news;
  for (const std::uint32_t item_id : opened.item_ids) {
    const ArmoryLook* const look = looks_.Find(item_id);
    if (look != nullptr && !look->acquired &&
        std::ranges::find(news.item_ids, item_id) == news.item_ids.end()) {
      news.item_ids.push_back(item_id);
    }
  }
  looks_.ReceiveOpened(opened);
  if (news.item_ids.empty()) {
    return;
  }
  news.acquired = opened.acquired;
  // SANS COMMANDE EN VOL, aucun geste n'y répond : la trame se dit aussitôt.
  if (orders_.empty()) {
    look_news_.push_back(std::move(news));
    return;
  }
  held_look_news_.push_back(std::move(news));
}

void Armory::ReleaseLookNews(std::span<const ArmoryPiece> stored) {
  for (ArmoryLookNews& news : held_look_news_) {
    for (const ArmoryPiece& piece : stored) {
      news.stored.push_back(piece.item);
    }
    look_news_.push_back(std::move(news));
  }
  held_look_news_.clear();
}

std::vector<ArmoryLookNews> Armory::TakeLookNews() { return std::exchange(look_news_, {}); }

std::optional<bool> Armory::AnswerOpen(std::uint32_t serial) {
  const auto answered = serial == 0
                            ? pending_opens_.begin()
                            : std::ranges::find(pending_opens_, serial, &PendingOpen::serial);
  if (answered == pending_opens_.end()) {
    return std::nullopt;
  }
  const bool abandoned = answered->abandoned;
  pending_opens_.erase(pending_opens_.begin(), std::next(answered));
  return abandoned;
}

void Armory::ReceiveVerdict(const ArmoryVerdict& received) {
  // CHAQUE VERDICT CLÔT UN GESTE DU SERVEUR, même celui qu'il ne juge pas :
  // les looks qui le précèdent sont les siens.
  const std::vector<ArmoryPiece> gesture_stored = std::exchange(stored_since_verdict_, {});
  ReleaseLookNews(gesture_stored);
  ArmoryVerdict verdict = received;
  bool list_skipped = false;
  bool listed = false;
  bool superseded = false;
  if (verdict.command == ArmoryCommand::kOpen) {
    // LE VERDICT D'UNE OUVERTURE ABANDONNÉE : il ne dit rien, ne lève la
    // commande d'aucune ouverture plus récente, et ne juge pas la session.
    const std::optional<bool> abandoned = AnswerOpen(verdict.arg);
    list_skipped = std::exchange(list_skipped_, false);
    listed = std::exchange(list_begun_, false);
    if (abandoned.value_or(false)) {
      return;
    }
    // UNE OUVERTURE PLUS RÉCENTE ATTEND ENCORE SON VERDICT : la commande en
    // vol est la sienne, et ce verdict ne la lève pas. Refusé pour sa
    // vitesse, il ne dit rien : rien n'a eu lieu, et la plus récente
    // répondra.
    superseded = !pending_opens_.empty();
    if (superseded && verdict.result == ArmoryResult::kTooFast) {
      return;
    }
    // Une ouverture se désigne sans son numéro, qui ne vit que sur le fil.
    verdict.arg = 0;
  }
  // UNE ÉTOILE SANS SA PIÈCE — un serveur plus ancien, un refus de cadence ou
  // de commande inconnue — répond à la plus ancienne étoile en vol, et se
  // désigne par elle.
  if (verdict.command == ArmoryCommand::kFavorite && verdict.piece_no == 0) {
    if (const auto oldest =
            std::ranges::find(orders_, ArmoryCommand::kFavorite, &ArmoryOrder::command);
        oldest != orders_.end()) {
      verdict.piece_no = oldest->arg;
    }
  }
  last_verdict_ = verdict;
  ++verdict_arrival_;

  // La commande jugée quitte la liste des commandes en vol. Un verdict qui
  // n'en retrouve aucune — une commande partie avant un oubli — ne lève rien.
  const auto order = superseded
                         ? orders_.end()
                         : std::ranges::find_if(orders_, [&verdict](const ArmoryOrder& candidate) {
                             return candidate.command == verdict.command &&
                                    candidate.arg == ArmoryOrderKey(verdict.command, verdict.arg,
                                                                    verdict.piece_no);
                           });
  std::optional<std::uint32_t> sent_ms;
  if (order != orders_.end()) {
    sent_ms = order->sent_ms;
    orders_.erase(order);
    ++orders_revision_;
  }

  if (batch_.ReceiveVerdict(verdict)) {
    ++orders_revision_;
  }

  // Ce que le verdict dit de la SESSION, jamais des pièces.
  if (verdict.command == ArmoryCommand::kOpen) {
    JudgeOpen(verdict.result, sent_ms, listed);
    // SA LISTE A ÉTÉ ÉCARTÉE, prise pour celle d'une ouverture abandonnée que
    // le serveur avait tue : la session tient l'armurerie sans liste, et la
    // fenêtre la redemande.
    if (list_skipped && open_) {
      list_incomplete_ = true;
      ++revision_;
    }
  } else if (verdict.result == ArmoryResult::kInUse) {
    blocked_ = true;
    open_ = false;
    looks_.Forget();
    journal_.Forget();
  } else if (verdict.result == ArmoryResult::kNotOpen) {
    open_ = false;
    looks_.Forget();
    journal_.Forget();
  } else if (verdict.command == ArmoryCommand::kLooks) {
    looks_.ReceiveVerdict(verdict.result == ArmoryResult::kOk);
  } else if (verdict.command == ArmoryCommand::kLog) {
    journal_.ReceiveVerdict(verdict.arg, verdict.result == ArmoryResult::kOk, verdict.count,
                            verdict.remaining);
  }

  if (verdict.command != ArmoryCommand::kDepositUnworn || !unworn_running_) {
    return;
  }
  // L'ENCHAÎNEMENT DES LOTS. Il continue tant qu'il en reste ET que le lot
  // précédent a rangé quelque chose : un lot qui ne range rien buterait sur la
  // même pièce sans fin. Un refus pour la vitesse se rejoue au pas suivant.
  // UNE ÉTAGÈRE PLEINE N'ARRÊTE PAS L'AUTRE : un lot qui a rangé malgré un
  // plafond atteint continue, et le premier qui ne range plus rien s'arrête.
  unworn_stored_ += verdict.count;
  // PAR ÉTAGÈRE, les pièces de CE lot seul : une autre commande qui range
  // pendant l'enchaînement a son propre verdict.
  for (const ArmoryPiece& piece : gesture_stored) {
    ++unworn_shelf_stored_[ArmoryShelfRank(ArmoryShelfOf(piece))];
  }
  const bool ranged = verdict.result == ArmoryResult::kOk ||
                      verdict.result == ArmoryResult::kFull ||
                      verdict.result == ArmoryResult::kCostumesFull;
  const bool more = ranged && verdict.remaining > 0 && verdict.count > 0;
  if (more || verdict.result == ArmoryResult::kTooFast) {
    unworn_due_ms_ = unworn_sent_ms_ + kArmoryUnwornCadenceMs;
  } else {
    StopUnworn();
  }
}

void Armory::JudgeOpen(ArmoryResult result, std::optional<std::uint32_t> sent_ms, bool listed) {
  switch (result) {
    case ArmoryResult::kOk:
      // 🔴 SANS DÉBUT DE LISTE LU, PAS D'ARMURERIE : ouverte vide, elle se
      // dirait pleine sous deux plafonds nuls et refuserait tout dépôt sans
      // que rien n'en dise la raison.
      if (!listed) {
        ForgetPieces();
        looks_.Forget();
        journal_.Forget();
        open_ = false;
        blocked_ = false;
        list_unreadable_ = true;
        return;
      }
      list_unreadable_ = false;
      open_ = true;
      blocked_ = false;
      // LA FIN DE LISTE PRÉCÈDE LE VERDICT : non lue, la liste est incomplète,
      // et se redemande comme toute liste qui ne tombe pas juste.
      if (receiving_) {
        receiving_ = false;
        list_incomplete_ = true;
        ++revision_;
      }
      return;
    case ArmoryResult::kTooFast:
      // RIEN N'A EU LIEU : la session tient ou ne tient pas, comme avant. Une
      // ouverture partie d'ici se rejoue à son pas.
      if (sent_ms.has_value()) {
        open_due_ms_ = *sent_ms + kArmoryOpenCadenceMs;
      }
      return;
    default:
      // LE SERVEUR NE DONNE PAS L'ARMURERIE, ou la reprend quand ses listes
      // échouent : la liste d'avant n'est plus suivie.
      ForgetPieces();
      looks_.Forget();
      journal_.Forget();
      open_ = false;
      blocked_ = result == ArmoryResult::kInUse;
      return;
  }
}

void Armory::NoteSent(ArmoryCommand command, std::uint32_t arg, std::uint32_t now_ms) {
  if (command == ArmoryCommand::kClose) {
    return;
  }
  if (command == ArmoryCommand::kOpen) {
    pending_opens_.push_back(PendingOpen{.serial = arg});
    if (arg != 0) {
      last_open_serial_ = arg;
    }
    open_due_ms_.reset();
    // Une ouverture se désigne sans son numéro.
    arg = 0;
  }
  orders_.push_back(ArmoryOrder{.command = command, .arg = arg, .sent_ms = now_ms});
  ++orders_revision_;
  if (command == ArmoryCommand::kDepositUnworn) {
    if (!unworn_running_) {
      unworn_stored_ = 0;
      unworn_shelf_stored_ = {};
    }
    unworn_running_ = true;
    unworn_due_ms_.reset();
    unworn_sent_ms_ = now_ms;
  }
}

void Armory::Close() {
  // TOUTE OUVERTURE SANS VERDICT est abandonnée, même expirée : sa liste
  // tardive ne rouvrirait qu'une armurerie dont le serveur a repris le verrou.
  for (PendingOpen& pending : pending_opens_) {
    pending.abandoned = true;
  }
  list_skipped_ = false;
  list_begun_ = false;
  list_unreadable_ = false;
  open_due_ms_.reset();
  ForgetPieces();
  looks_.Forget();
  journal_.Forget();
  look_news_.clear();
  held_look_news_.clear();
  stored_since_verdict_.clear();
  orders_.clear();
  ++orders_revision_;
  open_ = false;
  blocked_ = false;
  StopUnworn();
  batch_.Forget();
}

void Armory::Forget() {
  Close();
  // Une session neuve : rien de l'ancienne ne lui répondra.
  pending_opens_.clear();
  last_verdict_.reset();
}

std::vector<ArmoryOrder> Armory::ExpireOrders(std::uint32_t now_ms) {
  std::vector<ArmoryOrder> expired;
  std::erase_if(orders_, [this, now_ms, &expired](const ArmoryOrder& order) {
    // LE SERVEUR RÉPOND : une liste arrive, la sienne ou celle, écartée, d'une
    // ouverture abandonnée que suit son verdict.
    if (order.command == ArmoryCommand::kOpen && (receiving_ || list_skipped_)) {
      return false;
    }
    if (order.command == ArmoryCommand::kLooks && looks_.receiving()) {
      return false;
    }
    if (!Reached(now_ms, order.sent_ms + kArmoryOrderGraceMs)) {
      return false;
    }
    expired.push_back(order);
    return true;
  });
  if (expired.empty()) {
    return expired;
  }
  ++orders_revision_;
  // PLUS RIEN N'ATTEND : aucun verdict ne viendra dire quel geste a ouvert les
  // looks retenus. Ils se disent, sans geste.
  if (orders_.empty()) {
    ReleaseLookNews({});
    stored_since_verdict_.clear();
  }
  if (std::ranges::any_of(expired, [](const ArmoryOrder& order) {
        return order.command == ArmoryCommand::kDepositUnworn;
      })) {
    StopUnworn();
  }
  // UNE PAGE DU JOURNAL SANS VERDICT n'attend plus : elle se redemandera.
  if (std::ranges::any_of(
          expired, [](const ArmoryOrder& order) { return order.command == ArmoryCommand::kLog; })) {
    journal_.Expire();
  }
  if (std::ranges::any_of(expired, [](const ArmoryOrder& order) {
        return order.command == ArmoryCommand::kWithdrawMany ||
               order.command == ArmoryCommand::kDepositMany;
      })) {
    batch_.Abort();
  }
  return expired;
}

std::uint32_t Armory::NextOpenSerial() const noexcept {
  const std::uint32_t next = last_open_serial_ + 1;
  return next == 0 ? 1 : next;
}

bool Armory::OpenReplayDue(std::uint32_t now_ms) const noexcept {
  return open_due_ms_.has_value() && !InFlight(ArmoryCommand::kOpen, 0) &&
         Reached(now_ms, *open_due_ms_);
}

void Armory::StopUnworn() noexcept {
  unworn_running_ = false;
  unworn_due_ms_.reset();
}

bool Armory::UnwornBatchDue(std::uint32_t now_ms) const noexcept {
  return unworn_running_ && unworn_due_ms_.has_value() &&
         !InFlight(ArmoryCommand::kDepositUnworn, 0) && Reached(now_ms, *unworn_due_ms_);
}

std::array<int, kArmoryShelfCount> Armory::ShelfRows() const noexcept {
  std::array<int, kArmoryShelfCount> rows{};
  for (const ArmoryPiece& piece : pieces_) {
    ++rows[ArmoryShelfRank(ArmoryShelfOf(piece))];
  }
  return rows;
}

const ArmorySet* Armory::FindSet(std::uint16_t set_no) const {
  const auto at = std::ranges::lower_bound(sets_, set_no, {}, &ArmorySet::set_no);
  return at != sets_.end() && at->set_no == set_no ? &*at : nullptr;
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

bool Armory::InFlight(ArmoryCommand command, std::uint32_t key) const noexcept {
  return std::ranges::any_of(orders_, [command, key](const ArmoryOrder& order) {
    return order.command == command && order.arg == key;
  });
}

bool Armory::PiecePending(std::uint32_t piece_no) const noexcept {
  return batch_.Holds(ArmoryCommand::kWithdrawMany, piece_no) ||
         std::ranges::any_of(orders_, [piece_no](const ArmoryOrder& order) {
           return NamesPiece(order.command) && order.arg == piece_no;
         });
}

bool Armory::SetPending(std::uint16_t set_no) const noexcept {
  return set_no != 0 && std::ranges::any_of(orders_, [set_no](const ArmoryOrder& order) {
           return ArmoryCommandSet(order.command, order.arg) == set_no;
         });
}

bool Armory::BagSlotPending(std::uint16_t bag_slot) const noexcept {
  return batch_.Holds(ArmoryCommand::kDepositMany, bag_slot) ||
         std::ranges::any_of(orders_, [bag_slot](const ArmoryOrder& order) {
           return order.command == ArmoryCommand::kDeposit && order.arg == bag_slot;
         });
}

bool Armory::StartBatch(ArmoryCommand command, std::vector<std::uint32_t> entries) {
  if (!open_ || !batch_.Start(command, std::move(entries))) {
    return false;
  }
  ++orders_revision_;
  return true;
}

void Armory::NoteBatchSent(std::uint32_t request_no, std::uint32_t now_ms) {
  batch_.NoteSent(request_no, now_ms);
  ++orders_revision_;
}

void Armory::SkipBatchEntry(std::uint32_t entry, ArmoryResult reason) {
  batch_.Skip(entry, reason);
  ++orders_revision_;
}

void Armory::AbortBatch() {
  batch_.Abort();
  ++orders_revision_;
}

}  // namespace ro::sim
