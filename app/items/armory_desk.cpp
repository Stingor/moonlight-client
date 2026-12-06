#include "items/armory_desk.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

// UNE LISTE ARRIVÉE INCOMPLÈTE se redemande une fois : la cadence d'ouverture
// du serveur n'en sert que deux d'affilée, l'ouverture comprise. Au-delà, la
// fenêtre le dit et offre de réessayer.
constexpr int kMostReopenTries = 1;

// LA COLLECTION DE LOOKS se demande deux fois au plus par prise de
// l'armurerie : la cadence de la commande au serveur en sert deux d'affilée.
// Au-delà, l'onglet dit qu'elle n'est pas venue. Un refus pour la vitesse
// rend son essai ; une collection que le serveur dit fermée ne se redemande pas.
constexpr int kMostLooksTries = 2;

// LE NOM D'UN SET NEUF se cherche parmi ces rangs au plus : un catalogue de
// langue qui ne laisse pas de place au rang donnerait le même nom à chacun.
constexpr int kNewSetNameTries = 100;
// Le nom de repli, hors catalogue et en ASCII, quand aucun rang ne donne un
// nom libre : ce préfixe, puis le rang.
constexpr std::string_view kFallbackSetPrefix = "Set ";

}  // namespace

bool ArmoryDesk::Served(const ro::sim::World& world) noexcept {
  return world.session().armory_protocol >= ro::net::kArmoryProtocolPieces;
}

bool ArmoryDesk::LooksServed(const ro::sim::World& world) noexcept {
  return Served(world) && world.session().armory_looks_served;
}

ArmoryLocalRefusal ArmoryDesk::UnservedRefusal(const ro::sim::World& world) noexcept {
  return world.session().server_rules_received ? ArmoryLocalRefusal::kNotServed
                                               : ArmoryLocalRefusal::kRulesPending;
}

ro::net::FrameOutcome ArmoryDesk::ApplyFrame(const ro::net::Frame& frame, std::uint32_t now_ms) {
  const ro::net::FrameOutcome outcome = ro::net::ApplyArmoryFrame(frame, armory_);
  if (outcome != ro::net::FrameOutcome::kUnhandled) {
    ReportVerdict(now_ms);
    ReportLookNews(now_ms);
  }
  return outcome;
}

void ArmoryDesk::Toggle(ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                        ro::sim::World& world, std::uint32_t now_ms) {
  // REFERMER rend le verrou tout de suite. La fenêtre, qui ne s'est peut-être
  // jamais dessinée, n'a plus rien à dire de sa fermeture.
  if (state.open) {
    state.open = false;
    state.shown = false;
    ReleaseLock(link, world, now_ms);
    return;
  }
  // 🔴 SANS LA RÈGLE DU SERVEUR, RIEN NE S'OUVRE : la fenêtre ne promettrait
  // que des refus. Le joueur lit pourquoi là où il lit tous les refus.
  if (!Served(world)) {
    world.RecordChat(ro::sim::ChatKind::kServer, 0, ArmoryLocalRefusalText(UnservedRefusal(world)),
                     now_ms);
    return;
  }
  state.open = true;
  state.raise = true;
  AskOpen(link, world, now_ms);
}

void ArmoryDesk::Open(ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                      ro::sim::World& world, std::uint32_t now_ms) {
  if (!state.open) {
    Toggle(state, link, world, now_ms);
    return;
  }
  state.raise = true;
  // OUVERTE SANS ÊTRE TENUE : la demande se refait, comme « Réessayer ».
  if (!Held()) {
    AskOpen(link, world, now_ms);
  }
}

void ArmoryDesk::AskOpen(ro::net::Connection& link, const ro::sim::World& world,
                         std::uint32_t now_ms) {
  reopen_tries_ = 0;
  looks_tries_ = 0;
  looks_due_ms_.reset();
  Send(ArmoryCommand::kOpen, 0, {}, link, world, now_ms);
}

void ArmoryDesk::ReleaseLock(ro::net::Connection& link, const ro::sim::World& world,
                             std::uint32_t now_ms) {
  // Un serveur qui ne sert pas l'armurerie n'a donné aucun verrou : il n'y a
  // rien à rendre, ni rien à dire.
  if (lock_asked_ && Served(world) && Send(ArmoryCommand::kClose, 0, {}, link, world, now_ms)) {
    closed_since_map_loaded_ = true;
  }
  lock_asked_ = false;
  armory_.Close();
  sent_.clear();
  place_deposits_.Clear();
  places_due_.clear();
  mannequins_.Release();
  ForgetLooks();
  reveals_.Close();
}

void ArmoryDesk::NoteMapLoaded(ro::net::Connection& link, const ro::sim::World& world,
                               std::uint32_t now_ms) {
  if (std::exchange(closed_since_map_loaded_, false) && !lock_asked_ && Served(world)) {
    Send(ArmoryCommand::kClose, 0, {}, link, world, now_ms);
  }
}

bool ArmoryDesk::Held() const noexcept {
  return armory_.open() || armory_.receiving() || armory_.InFlight(ArmoryCommand::kOpen, 0) ||
         armory_.open_replay_pending();
}

void ArmoryDesk::Compose(const ArmoryTables& tables, const ro::sim::World& world) {
  tables_ = tables;
  // ⚠ LA RÉVISION DE LA VUE EST CELLE DES PIÈCES : elles se recomposent aussi
  // quand un set change, puisqu'elles portent les sets qui les citent.
  pieces_.Refresh(armory_, world.inventory(), tables);
  sets_.Refresh(armory_, tables.jobs);
  view_.pieces = pieces_.pieces();
  view_.bag_items = pieces_.bag_items();
  // ⚠ CE QUE LE CACHE TIENT DÉJÀ, posé tout de suite : une composition refaite
  // vide les images, et un cache libéré ne doit laisser aucune texture morte.
  sets_.Dress(mannequins_);
  view_.sets = sets_.sets();
  view_.revision = pieces_.revision();
  view_.piece_capacity = armory_.max_pieces();
  view_.set_capacity = armory_.max_sets();
  view_.character_name = world.player_name();
  view_.unworn_count = ArmoryUnwornCount(world.inventory());
  // CHARGE tant que la liste arrive, et dès que l'ouverture est partie ou
  // attend de se rejouer : la fenêtre ne doit pas se dire vide avant d'avoir
  // rien reçu. Une liste incomplète qui se redemande charge de même : elle
  // ne se dit pas incomplète pendant qu'on la refait venir.
  const bool opening = armory_.InFlight(ArmoryCommand::kOpen, 0) || armory_.open_replay_pending();
  const bool redemanded = opening && armory_.list_incomplete();
  view_.loading =
      armory_.receiving() || (opening && (!armory_.open() || redemanded) && !armory_.blocked());
  view_.blocked = armory_.blocked();
  // NI OUVERTE, NI EN RÉCEPTION, NI PRISE AILLEURS, NI DEMANDÉE : refusée ou
  // restée sans réponse.
  view_.unheld = !Held() && !armory_.blocked();
  view_.incomplete =
      armory_.open() && !armory_.receiving() && armory_.list_incomplete() && !redemanded;
  view_.retry_offered =
      !opening && !armory_.receiving() && (view_.unheld || view_.blocked || view_.incomplete);
  const bool live = !notice_.text.empty() && now_ms_ - notice_ms_ < kNoticeMs;
  view_.notice = live ? std::string_view(notice_.text) : std::string_view();
  view_.notice_tone = notice_.tone;
  // SANS LA RÈGLE DU SERVEUR, PAS D'ONGLET : rien ne se compose pour lui.
  if (LooksServed(world)) {
    ComposeLooksView(tables);
    view_.looks = &looks_view_;
  } else {
    view_.looks = nullptr;
  }
  ComposeReveal();
}

void ArmoryDesk::ComposeReveal() {
  reveal_views_.clear();
  view_.reveal = {};
  if (reveals_.empty() || view_.looks == nullptr) {
    return;
  }
  const std::span<const ro::ui::ArmoryLookView> looks = looks_.looks();
  std::vector<std::string> names;
  for (const ArmoryLookRevealed& revealed : reveals_.all()) {
    names.push_back(ArmoryLookName(revealed.item_id, tables_));
  }
  for (const ArmoryLookRevealed& revealed : reveals_.shown()) {
    const auto look =
        std::ranges::lower_bound(looks, revealed.item_id, {}, &ro::ui::ArmoryLookView::item_id);
    if (look == looks.end() || look->item_id != revealed.item_id) {
      continue;
    }
    reveal_views_.push_back(
        ro::ui::ArmoryLookRevealView{.look = *look,
                                     .rank = revealed.rank,
                                     .colour = ArmoryLookReveals::ColourOf(revealed, now_ms_)});
  }
  reveal_notice_ = ArmoryLooksOpenedNotice(names).text;
  view_.reveal = ro::ui::ArmoryRevealView{.looks = reveal_views_,
                                          .more = reveals_.more(),
                                          .total = armory_.looks().total(),
                                          .notice = reveal_notice_};
}

void ArmoryDesk::DressReveal() {
  const ArmoryIcons icons = ArmoryIconsOf(tables_.icons);
  for (ro::ui::ArmoryLookRevealView& revealed : reveal_views_) {
    const ro::sim::ArmoryLook* const look = armory_.looks().Find(revealed.look.item_id);
    if (look == nullptr) {
      continue;
    }
    if (look->sprite != 0) {
      revealed.look.vignette = look_vignettes_.ImageOf(ArmoryLookSpriteOf(*look));
    } else if (!revealed.look.icon.usable() && icons.read) {
      revealed.look.icon = icons.read(look->item_id);
    }
  }
}

void ArmoryDesk::ComposeLooksView(const ArmoryTables& tables) {
  const ro::sim::ArmoryLooks& looks = armory_.looks();
  looks_.Refresh(looks, tables);
  looks_.JoinPieces(looks, view_.pieces, view_.revision, ArmoryItemSpriteOf(tables));
  // LES PALIERS NE CHANGENT QU'AVEC LEURS TABLES : la base des succès et les
  // titres arrivent une fois.
  if (!tiers_composed_ || tables.achievements != tiers_achievements_ ||
      tables.titles != tiers_titles_ || tables.look_achievements.data() != tiers_ids_.data() ||
      tables.look_achievements.size() != tiers_ids_.size()) {
    tiers_composed_ = true;
    tiers_achievements_ = tables.achievements;
    tiers_titles_ = tables.titles;
    tiers_ids_ = tables.look_achievements;
    look_tiers_ = ArmoryLookTiersOf(tables.achievements, tables.titles, tables.look_achievements);
    look_tier_views_.clear();
    look_tier_views_.reserve(look_tiers_.size());
    for (const ArmoryLookTier& tier : look_tiers_) {
      look_tier_views_.push_back(ro::ui::ArmoryLookTierView{
          .threshold = tier.threshold, .name = tier.name, .reward = tier.reward});
    }
  }
  looks_view_.looks = looks_.looks();
  looks_view_.tiers = look_tier_views_;
  looks_view_.revision = looks_.revision();
  // ÉCHOUÉE : tenue, sans liste ni demande en vol, et sans plus d'essai.
  looks_view_.failed = armory_.open() && !looks.complete() && !looks.receiving() &&
                       !armory_.InFlight(ArmoryCommand::kLooks, 0) &&
                       looks_tries_ >= kMostLooksTries;
  // NON TENUE, rien ne se demande : l'onglet ne se dit pas en réception.
  looks_view_.unheld = !armory_.open();
  looks_view_.loading = armory_.open() && !looks.complete() && !looks_view_.failed;
}

void ArmoryDesk::ComposeMannequins(const ro::render::ActorLook* body,
                                   std::span<const std::uint16_t> drawn) {
  mannequins_.Refresh(armory_, body, drawn);
  sets_.Dress(mannequins_);
}

void ArmoryDesk::ComposeLooks(const ro::render::ActorLook* body,
                              const ro::ui::ArmoryLooksState& looks) {
  drawn_looks_.clear();
  for (const std::uint32_t item_id : looks.vignettes_drawn) {
    if (const ro::sim::ArmoryLook* const look = armory_.looks().Find(item_id);
        look != nullptr && look->sprite != 0) {
      drawn_looks_.push_back(ArmoryLookSpriteOf(*look));
    }
  }
  // LE PANNEAU DE RÉVÉLATION peint ses pantins par le même atelier, quel que
  // soit l'onglet montré.
  for (const ro::ui::ArmoryLookRevealView& revealed : reveal_views_) {
    if (const ro::sim::ArmoryLook* const look = armory_.looks().Find(revealed.look.item_id);
        look != nullptr && look->sprite != 0) {
      drawn_looks_.push_back(ArmoryLookSpriteOf(*look));
    }
  }
  look_vignettes_.Refresh(body, looks.tab_drawn || !reveal_views_.empty(), drawn_looks_);
  DressReveal();
  // Les icônes ne se lisent que pour un onglet qui se montre ; un skin neuf
  // efface quand même celles qui sont posées.
  ArmoryIcons icons = ArmoryIconsOf(tables_.icons);
  if (!looks.tab_drawn) {
    icons.read = nullptr;
  }
  looks_.Dress(look_vignettes_, looks.vignettes_drawn, icons);
}

void ArmoryDesk::Apply(const ro::ui::ArmoryWindowAction& asked,
                       const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                       const ro::sim::World& world, std::uint32_t now_ms) {
  now_ms_ = now_ms;
  if (asked.reveal_closed) {
    reveals_.Close();
  }
  ExpireOrders(now_ms);
  ReportLookNews(now_ms);
  switch (asked.verb) {
    case ArmoryVerb::kNothing:
      break;
    case ArmoryVerb::kClose:
      ReleaseLock(link, world, now_ms);
      break;
    case ArmoryVerb::kRetry:
      AskOpen(link, world, now_ms);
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
      // ⚠ UNE PIÈCE PORTÉE PART TELLE QUELLE : le serveur l'ôte avant de la
      // ranger, et refuse en le disant quand elle ne peut pas l'être.
      Deposit(asked.bag_slot, link, world, now_ms);
      break;
    case ArmoryVerb::kDepositToPlace:
      // LE DÉPÔT D'ABORD ; la place attend son verdict.
      if (Deposit(asked.bag_slot, link, world, now_ms)) {
        const ro::sim::InventoryItem* const item = world.inventory().Find(asked.bag_slot);
        place_deposits_.Start(ArmoryPlaceDeposit{
            .bag_slot = asked.bag_slot,
            .set_no = asked.set_no,
            .layer = asked.layer,
            .place = asked.place,
            .piece_name = item != nullptr ? ArmoryPieceName(*item, tables_) : std::string()});
      }
      break;
    case ArmoryVerb::kStoreUnworn:
      if (armory_.unworn_running()) {
        Refuse(ArmoryLocalRefusal::kUnwornRunning, now_ms);
      } else {
        Send(ArmoryCommand::kDepositUnworn, 0, {}, link, world, now_ms);
      }
      break;
    case ArmoryVerb::kCreateSet:
    case ArmoryVerb::kRenameSet:
    case ArmoryVerb::kDeleteSet:
    case ArmoryVerb::kSetPlace:
    case ArmoryVerb::kClearPlace:
    case ArmoryVerb::kTakeSet:
    case ArmoryVerb::kWearSet:
    case ArmoryVerb::kStoreSet:
      SendSetGesture(asked, link, world, now_ms);
      break;
  }

  // FERMÉE PAR UNE AUTRE MAIN que la croix, la touche ou la fenêtre qui se
  // voit fermée : le verrou se rend quand même.
  if (!state.open && lock_asked_) {
    ReleaseLock(link, world, now_ms);
  }
  SendDuePlaces(state, link, world, now_ms);
  // L'OUVERTURE REFUSÉE POUR SA VITESSE, à son pas, tant que la fenêtre veut
  // l'armurerie. Un rejeu qui ne part pas s'abandonne, et son refus se dit
  // une fois : « Réessayer » le reprend.
  if (state.open && armory_.OpenReplayDue(now_ms) &&
      !Send(ArmoryCommand::kOpen, 0, {}, link, world, now_ms)) {
    armory_.DropOpenReplay();
  }

  // L'ENCHAÎNEMENT DES LOTS, à son pas.
  if (const ro::core::Result<bool> pumped =
          ro::net::PumpArmoryUnworn(link, world.session(), armory_, now_ms);
      !pumped) {
    ro::core::LogWarning("armurerie : lot non émis — {}", ro::core::Describe(pumped.error()));
    Refuse(ArmoryLocalRefusal::kNotSent, now_ms);
  }
  ReopenIfIncomplete(state, link, world, now_ms);
  AskLooksIfDue(state, link, world, now_ms);
}

bool ArmoryDesk::Deposit(std::uint16_t bag_slot, ro::net::Connection& link,
                         const ro::sim::World& world, std::uint32_t now_ms) {
  const ro::sim::InventoryItem* const item = world.inventory().Find(bag_slot);
  return Send(ArmoryCommand::kDeposit, bag_slot,
              item != nullptr ? ArmoryPieceName(*item, tables_) : std::string(), link, world,
              now_ms);
}

void ArmoryDesk::SendDuePlaces(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                               const ro::sim::World& world, std::uint32_t now_ms) {
  // 🔴 LA FENÊTRE FERMÉE OU L'ARMURERIE PERDUE ENTRE LES DEUX : la place ne
  // part pas. Le dépôt, lui, a eu lieu ou aura lieu.
  if (!state.open || !Held()) {
    place_deposits_.Clear();
    places_due_.clear();
    return;
  }
  for (ArmoryPlaceDue& due : std::exchange(places_due_, {})) {
    SendSetGesture(ro::ui::ArmoryWindowAction{.verb = ArmoryVerb::kSetPlace,
                                              .piece_no = due.piece_no,
                                              .set_no = due.deposit.set_no,
                                              .layer = due.deposit.layer,
                                              .place = due.deposit.place},
                   link, world, now_ms, due.deposit.piece_name, true);
  }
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
  sets_.Forget();
  mannequins_.Release();
  ForgetLooks();
  sent_.clear();
  place_deposits_.Clear();
  places_due_.clear();
  look_news_.clear();
  reveals_.Close();
  notice_ = {};
  reopen_tries_ = 0;
  lock_asked_ = false;
  closed_since_map_loaded_ = false;
  verdict_seen_ = armory_.verdict_arrival();
}

std::optional<ro::vfs::ItemLink> ArmoryDesk::PieceLink(std::uint32_t piece_no) const {
  const ro::sim::ArmoryPiece* const piece = armory_.Find(piece_no);
  if (piece == nullptr) {
    return std::nullopt;
  }
  return ItemLinkOf(piece->item);
}

bool ArmoryDesk::Send(const ro::net::ArmoryRequest& request, ArmorySubject subject,
                      ro::net::Connection& link, const ro::sim::World& world,
                      std::uint32_t now_ms) {
  const ArmoryCommand command = request.command;
  if (!Served(world)) {
    Refuse(UnservedRefusal(world), now_ms);
    return false;
  }
  if (command != ArmoryCommand::kClose && armory_.InFlight(command, request.arg)) {
    Refuse(ArmoryLocalRefusal::kAlreadyAsked, now_ms);
    return false;
  }
  if (const ro::core::Result<void> sent =
          ro::net::RequestArmory(link, world.session(), armory_, request, now_ms);
      !sent) {
    ro::core::LogWarning("armurerie : commande {} non émise — {}", static_cast<unsigned>(command),
                         ro::core::Describe(sent.error()));
    Refuse(ArmoryLocalRefusal::kNotSent, now_ms);
    return false;
  }
  if (command == ArmoryCommand::kOpen) {
    lock_asked_ = true;
  }
  if (command != ArmoryCommand::kClose) {
    sent_.push_back(Sent{.command = command, .arg = request.arg, .subject = std::move(subject)});
  }
  return true;
}

bool ArmoryDesk::Send(ArmoryCommand command, std::uint32_t arg, std::string piece_name,
                      ro::net::Connection& link, const ro::sim::World& world,
                      std::uint32_t now_ms) {
  return Send(ro::net::ArmoryRequest{.command = command, .arg = arg},
              ArmorySubject{.piece_name = std::move(piece_name)}, link, world, now_ms);
}

void ArmoryDesk::SendSetGesture(const ro::ui::ArmoryWindowAction& asked, ro::net::Connection& link,
                                const ro::sim::World& world, std::uint32_t now_ms,
                                const std::string& piece_name, bool after_deposit) {
  using ro::net::ArmoryRequest;
  const std::uint16_t set_no = asked.set_no;
  ArmorySubject subject{.set_name = SetName(set_no), .after_deposit = after_deposit};
  const std::uint32_t place_arg = ro::sim::ArmorySetArg(
      set_no, ro::sim::ArmorySetSlot(ArmorySetLayerOf(asked.layer), asked.place));
  switch (asked.verb) {
    case ArmoryVerb::kCreateSet: {
      // UN SET NEUF PORTE UN NOM D'USINE, que le joueur change ensuite : le
      // serveur refuse un nom vide.
      std::string name = NewSetName();
      const std::uint32_t arg = static_cast<std::uint32_t>(ArmorySetLayerOf(asked.layer)) |
                                (asked.from_worn ? ro::sim::kArmorySetFromWorn : 0U);
      subject.set_name = name;
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetCreate, .arg = arg, .set_name = std::move(name)},
          std::move(subject), link, world, now_ms);
      return;
    }
    case ArmoryVerb::kRenameSet: {
      std::string name = ro::ui::ClampArmorySetName(asked.set_name);
      if (name.empty()) {
        Refuse(ArmoryLocalRefusal::kEmptySetName, now_ms);
        return;
      }
      // Le verdict se dit au NOUVEAU nom : c'est lui que le joueur a écrit.
      subject.set_name = name;
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetRename, .arg = set_no, .set_name = std::move(name)},
          std::move(subject), link, world, now_ms);
      return;
    }
    case ArmoryVerb::kDeleteSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetDelete, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kSetPlace:
      subject.piece_name = PieceName(asked.piece_no);
      if (subject.piece_name.empty()) {
        subject.piece_name = piece_name;
      }
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetPlace, .arg = place_arg, .piece_no = asked.piece_no},
          std::move(subject), link, world, now_ms);
      return;
    case ArmoryVerb::kClearPlace:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetClear, .arg = place_arg}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kTakeSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetTake, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    case ArmoryVerb::kWearSet:
      // D9 : la case de la fiche, que le réglage du joueur pose à chaque entrée
      // en jeu, dit où vont les pièces que le set remplace.
      Send(
          ArmoryRequest{
              .command = ArmoryCommand::kSetWear,
              .arg = set_no | (asked.store_replaced ? ro::sim::kArmorySetWearStoresReplaced : 0U)},
          std::move(subject), link, world, now_ms);
      return;
    case ArmoryVerb::kStoreSet:
      Send(ArmoryRequest{.command = ArmoryCommand::kSetStore, .arg = set_no}, std::move(subject),
           link, world, now_ms);
      return;
    default:
      return;
  }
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

void ArmoryDesk::ReportLookNews(std::uint32_t now_ms) {
  for (ro::sim::ArmoryLookNews& news : armory_.TakeLookNews()) {
    look_news_.push_back(std::move(news));
  }
  std::vector<std::string> names;
  std::erase_if(look_news_, [this, &names, now_ms](const ro::sim::ArmoryLookNews& news) {
    if (news.answering.has_value() &&
        armory_.InFlight(news.answering->command, news.answering->arg)) {
      return false;
    }
    // LE PANNEAU NE S'OUVRE QUE SUR L'ARMURERIE TENUE : rendue entre-temps, la
    // fenêtre s'est fermée.
    if (armory_.open()) {
      reveals_.Receive(news, now_ms);
    }
    for (const std::uint32_t item_id : news.item_ids) {
      names.push_back(ArmoryLookName(item_id, tables_));
    }
    return true;
  });
  if (!names.empty()) {
    Report(ArmoryLooksOpenedNotice(names), now_ms);
  }
}

void ArmoryDesk::ReportVerdict(std::uint32_t now_ms) {
  if (armory_.verdict_arrival() == verdict_seen_ || !armory_.last_verdict().has_value()) {
    return;
  }
  verdict_seen_ = armory_.verdict_arrival();
  const ro::sim::ArmoryVerdict& verdict = *armory_.last_verdict();

  // Les noms retenus au départ : la pièce ou le set a pu quitter la liste
  // avant le verdict.
  ArmorySubject subject;
  if (const auto sent = std::ranges::find_if(sent_,
                                             [&verdict](const Sent& candidate) {
                                               return candidate.command == verdict.command &&
                                                      candidate.arg == verdict.arg;
                                             });
      sent != sent_.end()) {
    subject = std::move(sent->subject);
    sent_.erase(sent);
  }
  // LE DÉPÔT D'UN OBJET CHOISI POUR UNE PLACE : fait, la place suit.
  if (std::optional<ArmoryPlaceDue> due = place_deposits_.Resolve(verdict); due.has_value()) {
    places_due_.push_back(std::move(*due));
  }

  // LA COLLECTION : son arrivée ne se dit pas, la grille la montre, et un
  // refus pour la vitesse se rejoue à son pas sans rien dire.
  if (verdict.command == ArmoryCommand::kLooks) {
    NoteLooksVerdict(verdict, now_ms);
    if (verdict.result == ArmoryResult::kOk || verdict.result == ArmoryResult::kTooFast) {
      return;
    }
  }
  if (verdict.command == ArmoryCommand::kOpen && verdict.result == ArmoryResult::kOk &&
      !armory_.list_incomplete()) {
    reopen_tries_ = 0;
  }
  // UNE OUVERTURE TROP RAPIDE SE REJOUE SEULE, sans rien dire.
  if (verdict.command == ArmoryCommand::kOpen && verdict.result == ArmoryResult::kTooFast &&
      armory_.open_replay_pending()) {
    return;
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
    // UN LOT PEUT ÉCHOUER APRÈS AVOIR RANGÉ : le bilan se dit avec le refus,
    // sans quoi le joueur croirait que rien n'est entré.
    if (armory_.unworn_stored() > 0) {
      Report(ArmoryNotice{.text = ArmoryUnwornText(armory_.unworn_stored(), false).text + " " +
                                  ArmoryRefusalText(verdict.result),
                          .tone = ro::ui::ArmoryTone::kRefusal},
             now_ms);
      return;
    }
  }
  // UN NOM DE SET SE DIT TEL QUE LE SERVEUR L'A GARDÉ : il rogne les blancs
  // qu'il reconnaît, et le set renommé arrive avant le verdict.
  if (verdict.command == ArmoryCommand::kSetRename && verdict.result == ArmoryResult::kOk) {
    if (const ro::sim::ArmorySet* const set =
            armory_.FindSet(static_cast<std::uint16_t>(verdict.piece_no));
        set != nullptr) {
      subject.set_name = set->name;
    }
  }
  ArmoryNotice notice = ArmoryVerdictNotice(verdict, subject);
  if (!notice.text.empty()) {
    Report(std::move(notice), now_ms);
  }
}

void ArmoryDesk::ExpireOrders(std::uint32_t now_ms) {
  const std::vector<ro::sim::ArmoryOrder> expired = armory_.ExpireOrders(now_ms);
  if (expired.empty()) {
    return;
  }
  for (const ro::sim::ArmoryOrder& order : expired) {
    const auto sent = std::ranges::find_if(sent_, [&order](const Sent& candidate) {
      return candidate.command == order.command && candidate.arg == order.arg;
    });
    if (sent != sent_.end()) {
      sent_.erase(sent);
    }
    if (order.command == ArmoryCommand::kDeposit) {
      place_deposits_.Drop(static_cast<std::uint16_t>(order.arg));
    }
  }
  Refuse(ArmoryLocalRefusal::kNoAnswer, now_ms);
}

void ArmoryDesk::ReopenIfIncomplete(const ro::ui::ArmoryWindowState& state,
                                    ro::net::Connection& link, const ro::sim::World& world,
                                    std::uint32_t now_ms) {
  // ⚠ UNE FOIS : au-delà, la fenêtre dit la liste incomplète tant qu'elle
  // l'est, et « Réessayer » la redemande.
  if (!state.open || !armory_.list_incomplete() || armory_.receiving() ||
      armory_.InFlight(ArmoryCommand::kOpen, 0) || armory_.open_replay_pending() ||
      reopen_tries_ >= kMostReopenTries) {
    return;
  }
  ++reopen_tries_;
  Send(ArmoryCommand::kOpen, 0, {}, link, world, now_ms);
}

void ArmoryDesk::AskLooksIfDue(const ro::ui::ArmoryWindowState& state, ro::net::Connection& link,
                               const ro::sim::World& world, std::uint32_t now_ms) {
  // À LA PRISE, QUEL QUE SOIT L'ONGLET : le serveur n'annonce un look ouvert
  // (0x0F85) qu'à une session qui a demandé la collection, et un look neuf se
  // révèle sur tous les onglets. La demande attend le verdict de l'ouverture,
  // qui suit sa liste : elle ne part pas sur la même image.
  if (!state.open || !LooksServed(world) || !armory_.open() ||
      armory_.InFlight(ArmoryCommand::kOpen, 0)) {
    return;
  }
  const ro::sim::ArmoryLooks& looks = armory_.looks();
  if (looks.complete() || looks.receiving() || armory_.InFlight(ArmoryCommand::kLooks, 0) ||
      looks_tries_ >= kMostLooksTries) {
    return;
  }
  // Le pas d'après un refus pour la vitesse, compté sans débordement.
  if (looks_due_ms_.has_value() && static_cast<std::int32_t>(now_ms - *looks_due_ms_) < 0) {
    return;
  }
  looks_due_ms_.reset();
  ++looks_tries_;
  Send(ArmoryCommand::kLooks, 0, {}, link, world, now_ms);
}

void ArmoryDesk::NoteLooksVerdict(const ro::sim::ArmoryVerdict& verdict, std::uint32_t now_ms) {
  // LA COLLECTION FERMÉE PAR LE SERVEUR ne se redemande plus de la prise.
  if (verdict.result == ArmoryResult::kUnavailable) {
    looks_tries_ = kMostLooksTries;
    return;
  }
  if (verdict.result != ArmoryResult::kTooFast) {
    return;
  }
  looks_due_ms_ = now_ms + ro::sim::kArmoryLooksCadenceMs;
  looks_tries_ = std::max(0, looks_tries_ - 1);
}

void ArmoryDesk::ForgetLooks() {
  looks_.Forget();
  look_vignettes_.Release();
  drawn_looks_.clear();
  looks_tries_ = 0;
  looks_due_ms_.reset();
}

std::string ArmoryDesk::PieceName(std::uint32_t piece_no) const {
  const ro::sim::ArmoryPiece* const piece = armory_.Find(piece_no);
  return piece != nullptr ? ArmoryPieceName(piece->item, tables_) : std::string();
}

std::string ArmoryDesk::SetName(std::uint16_t set_no) const {
  const ro::sim::ArmorySet* const set = armory_.FindSet(set_no);
  return set != nullptr ? set->name : std::string();
}

std::string ArmoryDesk::NewSetName() const {
  const std::span<const ro::sim::ArmorySet> sets = armory_.sets();
  const auto taken = [sets](const std::string& name) {
    return name.empty() || std::ranges::any_of(sets, [&name](const ro::sim::ArmorySet& set) {
             return set.name == name;
           });
  };
  const int first_rank = static_cast<int>(sets.size()) + 1;
  for (int rank = first_rank; rank < first_rank + kNewSetNameTries; ++rank) {
    std::string name = ro::ui::ClampArmorySetName(ArmoryNewSetName(rank));
    if (!taken(name)) {
      return name;
    }
  }
  // LE REPLI, HORS CATALOGUE : un nom distinct par rang, et un rang de plus
  // qu'il n'y a de sets en laisse toujours un de libre.
  const int last_rank = first_rank + static_cast<int>(sets.size());
  std::string name;
  for (int rank = first_rank; rank <= last_rank; ++rank) {
    name = std::string(kFallbackSetPrefix) + std::to_string(rank);
    if (!taken(name)) {
      break;
    }
  }
  return name;
}

}  // namespace moonclient
