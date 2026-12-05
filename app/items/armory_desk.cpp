#include "items/armory_desk.h"

#include <algorithm>
#include <utility>

#include "ro/core/log.h"
#include "ro/net/armory.h"
#include "ro/sim/world.h"

#include "items/reported_item.h"

namespace moonclient {
namespace {

using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::ui::ArmoryVerb;

// Combien de temps un compte rendu reste affiché.
constexpr std::uint32_t kNoticeMs = 6000;

// UNE LISTE ARRIVÉE INCOMPLÈTE se redemande, mais pas sans fin : une liste qui
// ment deux fois de suite ne guérira pas d'une troisième ouverture, et la
// cadence d'ouverture du serveur n'en sert que deux d'affilée.
constexpr int kMostReopenTries = 2;

}  // namespace

bool ArmoryDesk::Served(const ro::sim::World& world) noexcept {
  return world.session().armory_protocol >= ro::net::kArmoryProtocolPieces;
}

ro::net::FrameOutcome ArmoryDesk::ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms) {
  const ro::net::FrameOutcome outcome = ro::net::ApplyArmoryFrame(frame, armory_);
  if (outcome != ro::net::FrameOutcome::kUnhandled) {
    ReportVerdict(now_ms);
  }
  return outcome;
}

void ArmoryDesk::Toggle(ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                        ro::sim::World& world, std::uint32_t now_ms) {
  // REFERMER : la fenêtre se voit fermée à l'image suivante et rend alors le
  // verrou, quelle que soit la main qui l'a fermée.
  if (state.open) {
    state.open = false;
    return;
  }
  // 🔴 SANS LA RÈGLE DU SERVEUR, RIEN NE S'OUVRE : la fenêtre ne promettrait
  // que des refus. Le joueur lit pourquoi là où il lit tous les refus.
  if (!Served(world)) {
    world.RecordChat(ro::sim::ChatKind::kServer, 0,
                     ArmoryLocalRefusalText(ArmoryLocalRefusal::kNotServed), now_ms);
    return;
  }
  state.open = true;
  state.raise = true;
  reopen_tries_ = 0;
  Send(ArmoryCommand::kOpen, 0, {}, link, world, now_ms);
}

void ArmoryDesk::Compose(const ArmoryTables& tables, const ro::sim::World& world) {
  tables_ = tables;
  pieces_.Refresh(armory_, world.inventory(), tables);
  view_.pieces = pieces_.pieces();
  // Les sets n'ont pas encore de paquets : l'onglet montre l'état vide.
  view_.sets = {};
  view_.revision = pieces_.revision();
  view_.piece_capacity = armory_.max_pieces();
  view_.set_capacity = 0;
  view_.character_name = world.player_name();
  view_.unworn_count = ArmoryUnwornCount(world.inventory());
  // CHARGE tant que la liste arrive, et dès que l'ouverture est partie : la
  // fenêtre ne doit pas se dire vide avant d'avoir rien reçu.
  view_.loading = armory_.receiving() || (armory_.InFlight(ArmoryCommand::kOpen, 0) &&
                                          !armory_.open() && !armory_.blocked());
  view_.blocked = armory_.blocked();
  const bool live = !notice_.text.empty() && now_ms_ - notice_ms_ < kNoticeMs;
  view_.notice = live ? std::string_view(notice_.text) : std::string_view();
  view_.notice_tone = notice_.tone;
}

void ArmoryDesk::Apply(const ro::ui::ArmoryWindowAction& asked,
                       const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                       const ro::sim::World& world, std::uint32_t now_ms) {
  now_ms_ = now_ms;
  switch (asked.verb) {
    case ArmoryVerb::kNothing:
      break;
    case ArmoryVerb::kClose:
      // RENDRE LE VERROU. Un serveur qui ne sert pas l'armurerie n'en a donné
      // aucun : il n'y a rien à rendre, ni rien à dire.
      if (Served(world)) {
        Send(ArmoryCommand::kClose, 0, {}, link, world, now_ms);
      }
      armory_.Close();
      sent_.clear();
      break;
    case ArmoryVerb::kWithdraw:
      Withdraw(asked.piece_no, link, world, now_ms);
      break;
    case ArmoryVerb::kStore:
      // UNE PIÈCE « SUR MOI » REVIENT PAR SON NUMÉRO : le serveur la retrouve
      // dans le sac de l'émetteur, quelle que soit sa place.
      Send(ArmoryCommand::kDepositPiece, asked.piece_no, PieceName(asked.piece_no), link, world,
           now_ms);
      break;
    case ArmoryVerb::kDeposit:
      // ⚠ UNE PIÈCE PORTÉE (`deposit_worn`) PART TELLE QUELLE : le serveur l'ôte
      // avant de la ranger, et refuse en le disant quand elle ne peut pas l'être.
      Deposit(asked.bag_slot, link, world, now_ms);
      break;
    case ArmoryVerb::kStoreUnworn:
      if (armory_.unworn_running()) {
        Refuse(ArmoryLocalRefusal::kUnwornRunning, now_ms);
      } else {
        Send(ArmoryCommand::kDepositUnworn, 0, {}, link, world, now_ms);
      }
      break;
    // 🔴 LES SETS N'ONT PAS ENCORE DE PAQUETS : rien ne part, et le joueur le
    // lit. Un geste qui ne dirait rien passerait pour fait.
    case ArmoryVerb::kCreateSet:
    case ArmoryVerb::kRenameSet:
    case ArmoryVerb::kDeleteSet:
    case ArmoryVerb::kSetPlace:
    case ArmoryVerb::kClearPlace:
    case ArmoryVerb::kTakeSet:
    case ArmoryVerb::kWearSet:
    case ArmoryVerb::kStoreSet:
      Refuse(ArmoryLocalRefusal::kSetsNotServed, now_ms);
      break;
  }

  // L'ENCHAÎNEMENT DES LOTS, à son pas.
  if (const ro::core::Result<bool> pumped =
          ro::net::PumpArmoryUnworn(link, world.session(), armory_, now_ms);
      !pumped) {
    ro::core::LogWarning("armurerie : lot non émis — {}", ro::core::Describe(pumped.error()));
    Refuse(ArmoryLocalRefusal::kNotSent, now_ms);
  }
  ReopenIfIncomplete(state, link, world, now_ms);
}

void ArmoryDesk::Deposit(std::uint16_t bag_slot, ro::net::Connection& link,
                         const ro::sim::World& world, std::uint32_t now_ms) {
  const ro::sim::InventoryItem* const item = world.inventory().Find(bag_slot);
  Send(ArmoryCommand::kDeposit, bag_slot,
       item != nullptr ? ArmoryPieceName(*item, tables_) : std::string(), link, world, now_ms);
}

void ArmoryDesk::Withdraw(std::uint32_t piece_no, ro::net::Connection& link,
                          const ro::sim::World& world, std::uint32_t now_ms) {
  Send(ArmoryCommand::kWithdraw, piece_no, PieceName(piece_no), link, world, now_ms);
}

void ArmoryDesk::Forget(ro::ui::ArmoryWindowState& state, bool store_replaced) {
  state.open = false;
  state.shown = false;
  state.open_set.reset();
  state.store_replaced = store_replaced;
  armory_.Forget();
  pieces_.Forget();
  sent_.clear();
  notice_ = {};
  reopen_tries_ = 0;
  verdict_seen_ = armory_.verdict_arrival();
}

std::optional<ro::vfs::ItemLink> ArmoryDesk::PieceLink(std::uint32_t piece_no) const {
  const ro::sim::ArmoryPiece* const piece = armory_.Find(piece_no);
  if (piece == nullptr) {
    return std::nullopt;
  }
  return ItemLinkOf(piece->item);
}

bool ArmoryDesk::Send(ArmoryCommand command, std::uint32_t arg, std::string piece_name,
                      ro::net::Connection& link, const ro::sim::World& world,
                      std::uint32_t now_ms) {
  if (!Served(world)) {
    Refuse(ArmoryLocalRefusal::kNotServed, now_ms);
    return false;
  }
  if (command != ArmoryCommand::kClose && armory_.InFlight(command, arg)) {
    Refuse(ArmoryLocalRefusal::kAlreadyAsked, now_ms);
    return false;
  }
  if (const ro::core::Result<void> sent =
          ro::net::RequestArmory(link, world.session(), armory_, command, arg, now_ms);
      !sent) {
    ro::core::LogWarning("armurerie : commande {} non émise — {}", static_cast<unsigned>(command),
                         ro::core::Describe(sent.error()));
    Refuse(ArmoryLocalRefusal::kNotSent, now_ms);
    return false;
  }
  if (command != ArmoryCommand::kClose) {
    sent_.push_back(Sent{.command = command, .arg = arg, .piece_name = std::move(piece_name)});
  }
  return true;
}

void ArmoryDesk::Report(ArmoryNotice notice, std::uint32_t now_ms) {
  notice_ = std::move(notice);
  notice_ms_ = now_ms;
  now_ms_ = now_ms;
}

void ArmoryDesk::Refuse(ArmoryLocalRefusal refusal, std::uint32_t now_ms) {
  Report(
      ArmoryNotice{.text = ArmoryLocalRefusalText(refusal), .tone = ro::ui::ArmoryTone::kRefusal},
      now_ms);
}

void ArmoryDesk::ReportVerdict(std::uint32_t now_ms) {
  if (armory_.verdict_arrival() == verdict_seen_ || !armory_.last_verdict().has_value()) {
    return;
  }
  verdict_seen_ = armory_.verdict_arrival();
  const ro::sim::ArmoryVerdict& verdict = *armory_.last_verdict();

  // Le nom retenu au départ : la pièce a pu quitter la liste avant le verdict.
  std::string piece_name;
  if (const auto sent = std::ranges::find_if(sent_,
                                             [&verdict](const Sent& candidate) {
                                               return candidate.command == verdict.command &&
                                                      candidate.arg == verdict.arg;
                                             });
      sent != sent_.end()) {
    piece_name = std::move(sent->piece_name);
    sent_.erase(sent);
  }

  if (verdict.command == ArmoryCommand::kOpen && verdict.result == ArmoryResult::kOk &&
      !armory_.list_incomplete()) {
    reopen_tries_ = 0;
  }
  // LE LOT : sa marche se dit tant qu'il range, son bilan quand il s'arrête.
  // Un refus pour la vitesse se rejoue au pas suivant, sans rien dire.
  if (verdict.command == ArmoryCommand::kDepositUnworn) {
    if (verdict.result == ArmoryResult::kOk) {
      Report(ArmoryUnwornText(armory_.unworn_stored(), armory_.unworn_running()), now_ms);
      return;
    }
    if (verdict.result == ArmoryResult::kTooFast && armory_.unworn_running()) {
      return;
    }
  }
  ArmoryNotice notice = ArmoryVerdictNotice(verdict, piece_name);
  if (!notice.text.empty()) {
    Report(std::move(notice), now_ms);
  }
}

void ArmoryDesk::ReopenIfIncomplete(const ro::ui::ArmoryWindowState& state,
                                    ro::net::Connection& link, const ro::sim::World& world,
                                    std::uint32_t now_ms) {
  if (!state.open || !armory_.list_incomplete() || armory_.receiving() ||
      armory_.InFlight(ArmoryCommand::kOpen, 0)) {
    return;
  }
  if (reopen_tries_ >= kMostReopenTries) {
    if (reopen_tries_ == kMostReopenTries) {
      ++reopen_tries_;
      Refuse(ArmoryLocalRefusal::kListIncomplete, now_ms);
    }
    return;
  }
  ++reopen_tries_;
  Send(ArmoryCommand::kOpen, 0, {}, link, world, now_ms);
}

std::string ArmoryDesk::PieceName(std::uint32_t piece_no) const {
  const ro::sim::ArmoryPiece* const piece = armory_.Find(piece_no);
  return piece != nullptr ? ArmoryPieceName(piece->item, tables_) : std::string();
}

}  // namespace moonclient
