// Les commerces dans la boucle. Voir l'en-tête.

#include "game/trade_stages.h"

#include <string>
#include <utility>

#include "ro/core/log.h"
#include "ro/net/barter.h"
#include "ro/net/buying_store.h"
#include "ro/net/grade_enchant.h"
#include "ro/net/item_enchant.h"
#include "ro/net/item_reform.h"
#include "ro/net/laphine.h"
#include "ro/net/market.h"
#include "ro/net/npc_refine.h"
#include "ro/net/npc_shop.h"
#include "ro/net/store_search.h"
#include "ro/net/vending.h"
#include "ro/sim/buying_store.h"
#include "ro/sim/vending.h"
#include "ro/sim/world.h"
#include "ro/vfs/trade_words.h"

#include "items/inventory_view.h"

namespace moonclient {

void TradeStages::See(const ro::vfs::ItemTable* items, ro::render::ItemIcons* icons,
                      const ro::vfs::ItemWords* words) noexcept {
  items_.See(items, icons, words);
}

void TradeStages::StartSession() {
  npc_shop_.StartSession();
  barter_.StartSession();
  laphine_.StartSession();
  item_reform_.StartSession();
  grade_enchant_.StartSession();
  npc_refine_.StartSession();
  item_enchant_.StartSession();
  buying_store_.StartSession();
  vending_.StartSession();
  deal_.StartSession();
  store_search_.StartSession();
  market_.StartSession();
  signboards_.clear();
  pending_visit_.reset();
  last_visit_ms_.reset();
  close_visits_ = false;
  visits_closed_ = false;
}

ro::net::FrameOutcome TradeStages::ApplyFrame(const ro::net::Frame& frame, ro::sim::Inventory& bag,
                                              const ro::sim::SessionSettings& rules) {
  // L'ÉCHANGE ENTRE JOUEURS : ses opcodes ne sont qu'à lui ; il lit sans les
  // prendre les changements de carte.
  if (const ro::net::FrameOutcome dealt = deal_.ApplyFrame(frame, bag);
      dealt != ro::net::FrameOutcome::kUnhandled) {
    return dealt;
  }
  // LA RECHERCHE D'ÉCHOPPES : ses opcodes ne sont qu'à elle ; elle lit sans les
  // prendre les changements de carte.
  if (const ro::net::FrameOutcome searched =
          ro::net::ApplyStoreSearchFrame(frame, store_search_.search());
      searched != ro::net::FrameOutcome::kUnhandled) {
    return searched;
  }
  // LE MARCHÉ : son opcode n'est qu'à lui.
  if (const ro::net::FrameOutcome marketed = ro::net::ApplyMarketFrame(frame, market_.market());
      marketed != ro::net::FrameOutcome::kUnhandled) {
    return marketed;
  }
  // L'ÉCHOPPE D'ACHAT : ses opcodes ne sont qu'à elle, et les changements de
  // carte, qu'elle lit aussi, ressortent `kUnhandled` pour les suivants. ⚠ LE
  // SAC PERD CE QUI EST VENDU PLUS TÔT, avec le monde (`RelayFrame`).
  if (const ro::net::FrameOutcome bought =
          ro::net::ApplyBuyingStoreFrame(frame, buying_store_.store());
      bought != ro::net::FrameOutcome::kUnhandled) {
    return bought;
  }
  // L'ÉCHOPPE DE VENTE : ses opcodes aussi ne sont qu'à elle. Elle lit sans les
  // prendre la disparition d'une enseigne et les changements de carte.
  if (const ro::net::FrameOutcome vended =
          ro::net::ApplyVendingFrame(frame, vending_.vending(), rules);
      vended != ro::net::FrameOutcome::kUnhandled) {
    return vended;
  }
  // L'AFFINAGE PAR PNJ : l'ouverture, la proposition et le résultat ne sont qu'à
  // lui, et il lit sans les prendre les changements de carte. ⚠ AVANT LE TROC ET
  // LA BOUTIQUE : le refus d'achat faute de zenys est à lui quand il l'attend. ⚠
  // LE SAC CHANGE AVEC LE RÉSULTAT : le serveur ne renvoie pas la pièce affinée.
  if (const ro::net::FrameOutcome refined =
          ro::net::ApplyNpcRefineFrame(frame, npc_refine_.refine(), bag);
      refined != ro::net::FrameOutcome::kUnhandled) {
    return refined;
  }
  // LE LAPHINE : ses opcodes ne sont qu'à lui, et il lit sans les prendre les
  // changements de carte. ⚠ LE SAC CHANGE AVEC LUI : la pièce améliorée.
  if (const ro::net::FrameOutcome laphined =
          ro::net::ApplyLaphineFrame(frame, laphine_.laphine(), bag);
      laphined != ro::net::FrameOutcome::kUnhandled) {
    return laphined;
  }
  // LA RÉFORME : ses opcodes ne sont qu'à elle, et elle lit sans les prendre les
  // changements de carte. ⚠ LA PIÈCE RÉFORMÉE ARRIVE AU SAC AVANT LE RÉSULTAT.
  if (const ro::net::FrameOutcome reformed =
          ro::net::ApplyItemReformFrame(frame, item_reform_.reform());
      reformed != ro::net::FrameOutcome::kUnhandled) {
    return reformed;
  }
  // LES GRADES : l'ouverture de leur interface, la proposition et le résultat ne
  // sont qu'à eux. ⚠ LE SAC CHANGE AVEC LE RÉSULTAT : la pièce montée revient à +0.
  if (const ro::net::FrameOutcome graded =
          ro::net::ApplyGradeEnchantFrame(frame, grade_enchant_.grade(), bag);
      graded != ro::net::FrameOutcome::kUnhandled) {
    return graded;
  }
  // L'ENCHANTEMENT : l'ouverture de son interface et la réponse ne sont qu'à lui.
  // ⚠ LE SAC CHANGE AVEC UNE RÉUSSITE : la case reçoit l'enchantement que la réponse
  // nomme, le serveur ne renvoyant pas la pièce.
  if (const ro::net::FrameOutcome enchanted =
          ro::net::ApplyItemEnchantFrame(frame, item_enchant_.enchant(), bag);
      enchanted != ro::net::FrameOutcome::kUnhandled) {
    return enchanted;
  }
  // LE TROC D'ABORD : il ne prend le résultat partagé que s'il l'attend.
  if (const ro::net::FrameOutcome bartered = ro::net::ApplyBarterFrame(frame, barter_.barter());
      bartered != ro::net::FrameOutcome::kUnhandled) {
    return bartered;
  }
  return ro::net::ApplyNpcShopFrame(frame, npc_shop_.shop());
}

void TradeStages::Advance(TradeWindows& windows, ro::net::Connection& link, ro::sim::World& world,
                          const ro::vfs::ItemWords& words, const CreatorNames& creators,
                          bool sell_locked, bool in_chat_room, std::uint32_t now_ms) {
  const TradeContext context{.link = link,
                             .world = world,
                             .words = words,
                             .creators = creators,
                             .items = items_,
                             .sell_locked = sell_locked,
                             .now_ms = now_ms,
                             .commands = commands_,
                             .item_properties = item_properties_,
                             .server_db = server_db_,
                             .banned = banned_,
                             .images = images_,
                             .laphine_book = laphine_book_,
                             .random_option_names = random_option_names_,
                             .item_reform_book = item_reform_book_,
                             .item_enchant_book = item_enchant_book_,
                             .storage_favorites = storage_favorites_,
                             .move_refusals = move_refusals_};
  if (in_chat_room) {
    RefuseStoresInChatRoom(windows, context);
  }
  // LE CLIC DROIT SUR UNE ENSEIGNE : les fenêtres se ferment comme par leur
  // croix, et chaque étage le voit à son tour juste en dessous.
  if (std::exchange(close_visits_, false)) {
    windows.vending.visit.open = false;
    windows.vending.visit.basket.clear();
    windows.buying_store.sell.state.open = false;
    visits_closed_ = true;
  }
  npc_shop_.Advance(windows.npc_shop.state, std::exchange(windows.npc_shop.answer, {}), context);
  windows.npc_shop.view = npc_shop_.view();
  barter_.Advance(windows.barter.state, std::exchange(windows.barter.answer, {}), context);
  windows.barter.view = barter_.view();
  laphine_.Advance(windows.laphine.state, std::exchange(windows.laphine.answer, {}), context);
  windows.laphine.view = laphine_.view();
  item_reform_.Advance(windows.item_reform.state, std::exchange(windows.item_reform.answer, {}),
                       context);
  windows.item_reform.view = item_reform_.view();
  grade_enchant_.Advance(windows.grade_enchant.state,
                         std::exchange(windows.grade_enchant.answer, {}), context);
  windows.grade_enchant.view = grade_enchant_.view();
  npc_refine_.Advance(windows.npc_refine.state, std::exchange(windows.npc_refine.answer, {}),
                      context);
  windows.npc_refine.view = npc_refine_.view();
  item_enchant_.Advance(windows.item_enchant.state, std::exchange(windows.item_enchant.answer, {}),
                        context);
  windows.item_enchant.view = item_enchant_.view();
  buying_store_.Advance(windows.buying_store, context);
  vending_.Advance(windows.vending, context);
  deal_.Advance(windows.deal, context);
  store_search_.Advance(windows.store_search, context);
  market_.Advance(windows.market, context);
  // LES ENSEIGNES PEINTES, pour la bulle d'un titre coupé.
  windows.signboard_tips.clear();
  for (const SignboardHit& board : signboards_) {
    windows.signboard_tips.push_back(ro::ui::SignboardTipView{
        .board_min = ImVec2(board.rect.min.x, board.rect.min.y),
        .board_max = ImVec2(board.rect.max.x, board.rect.max.y),
        .title_min = ImVec2(board.title_rect.min.x, board.title_rect.min.y),
        .title_max = ImVec2(board.title_rect.max.x, board.title_rect.max.y),
        .cut_title = board.cut_title,
    });
  }
  // LA VISITE DEMANDÉE PAR UN CLIC : la liste d'un vendeur, ou ce qu'un
  // acheteur veut. C'est la réponse qui ouvre la fenêtre.
  //
  // ⚠ ELLE NE PART QUE SI RIEN NE S'Y OPPOSE : voir `StoreVisitMayLeave`. Une
  // demande refusée est perdue, pas remise à plus tard.
  //
  // ⚠ L'INSTANT SE RETIENT AVANT L'ENVOI, même si celui-ci échoue : c'est la
  // demande, et non sa réussite, qui ouvre l'écart.
  const ro::sim::Actor* player = world.player();
  if (const std::optional<SignboardHit> asked = std::exchange(pending_visit_, std::nullopt);
      asked.has_value() &&
      StoreVisitMayLeave(StoreVisitGate{
          .owner_id = asked->owner_id,
          .player_id = world.player_id(),
          .player_dead = player != nullptr && player->posture == ro::sim::Posture::kDead,
          .visiting = windows.vending.visit.open || windows.buying_store.sell.state.open,
          .last_sent_ms = last_visit_ms_,
          .now_ms = now_ms})) {
    last_visit_ms_ = now_ms;
    const ro::core::Result<void> sent = asked->kind == ro::sim::SignboardKind::kBuyingStore
                                            ? ro::net::RequestBuyingStoreList(link, asked->owner_id)
                                            : ro::net::RequestVendingList(link, asked->owner_id);
    if (!sent) {
      ro::core::LogError("échoppe : {}", ro::core::Describe(sent.error()));
    }
  }
}

void TradeStages::RefuseStoresInChatRoom(TradeWindows& windows, const TradeContext& context) {
  ro::sim::Vending& vending = vending_.vending();
  ro::sim::BuyingStore& buying = buying_store_.store();
  // ⚠ SEULEMENT UNE PRÉPARATION QUE SA FENÊTRE N'A PAS ENCORE MONTRÉE : celle
  // qu'on a déjà ouverte avant d'entrer au salon n'est pas une arrivée.
  const bool vending_arrives =
      vending.preparing() && vending.preparation_seq() != windows.vending.setup.preparation_seen;
  const bool buying_arrives =
      buying.phase() == ro::sim::BuyingStorePhase::kPreparing &&
      buying.preparation_seq() != windows.buying_store.setup.state.preparation_seen;
  if (!vending_arrives && !buying_arrives) {
    return;
  }
  // L'abandon de la vente part avec l'adieu que l'étage dit à son tour.
  if (vending_arrives) {
    vending.CancelPreparation();
  }
  if (buying_arrives) {
    if (auto said = ro::net::RequestBuyingStoreCancel(context.link, buying); !said) {
      ro::core::LogError("échoppe d'achat : {}", ro::core::Describe(said.error()));
    }
  }
  windows.vending.notice.text =
      std::string(ro::vfs::TradeText(context.words, ro::vfs::TradeWord::kNoChatWhileVending));
  windows.vending.notice.asked = false;
}

bool TradeStages::PreparingStore() const noexcept {
  const ro::sim::BuyingStorePhase buying = buying_store_.store().phase();
  return vending_.vending().preparing() || buying == ro::sim::BuyingStorePhase::kPreparing ||
         buying == ro::sim::BuyingStorePhase::kRequested;
}

std::optional<SignboardHit> TradeStages::SignboardAt(glm::vec2 point_px) const {
  return StoreSignboardAt(signboards_, point_px);
}

void TradeStages::VisitStore(std::uint32_t owner_id, ro::sim::SignboardKind kind) noexcept {
  if (owner_id != 0 && SignboardOpensStore(kind)) {
    pending_visit_ = SignboardHit{.owner_id = owner_id, .kind = kind};
  }
}

void TradeStages::ServeBag(InventoryView& bag) {
  bag.SeeUseGate(UseGate());
  bag.SeeWearTaker(
      [this](std::uint16_t client_slot) { return npc_refine_.TakeFromInventory(client_slot); });
}

bool TradeStages::HoldsWorld() const noexcept {
  return npc_shop_.shop().open() || barter_.barter().open() || laphine_.laphine().open() ||
         item_reform_.reform().open() || grade_enchant_.grade().open() ||
         npc_refine_.refine().open() || item_enchant_.enchant().open() ||
         buying_store_.HoldsWorld() || vending_.HoldsWorld() || deal_.HoldsWorld();
}

TradeItemFocus TradeStages::hovered() const noexcept {
  if (deal_.hovered().item_id != 0) {
    return deal_.hovered();
  }
  if (vending_.hovered().item_id != 0) {
    return vending_.hovered();
  }
  if (store_search_.hovered().item_id != 0) {
    return store_search_.hovered();
  }
  if (market_.hovered().item_id != 0) {
    return market_.hovered();
  }
  if (buying_store_.hovered().item_id != 0) {
    return buying_store_.hovered();
  }
  if (barter_.hovered().item_id != 0) {
    return barter_.hovered();
  }
  if (laphine_.hovered().item_id != 0) {
    return laphine_.hovered();
  }
  if (item_reform_.hovered().item_id != 0) {
    return item_reform_.hovered();
  }
  if (grade_enchant_.hovered().item_id != 0) {
    return grade_enchant_.hovered();
  }
  if (npc_refine_.hovered().item_id != 0) {
    return npc_refine_.hovered();
  }
  if (item_enchant_.hovered().item_id != 0) {
    return item_enchant_.hovered();
  }
  return npc_shop_.hovered();
}

std::optional<TradeItemFocus> TradeStages::TakeDescribed() noexcept {
  if (std::optional<TradeItemFocus> dealt = deal_.TakeDescribed(); dealt.has_value()) {
    return dealt;
  }
  if (std::optional<TradeItemFocus> vended = vending_.TakeDescribed(); vended.has_value()) {
    return vended;
  }
  if (std::optional<TradeItemFocus> searched = store_search_.TakeDescribed();
      searched.has_value()) {
    return searched;
  }
  if (std::optional<TradeItemFocus> marketed = market_.TakeDescribed(); marketed.has_value()) {
    return marketed;
  }
  if (std::optional<TradeItemFocus> bought = buying_store_.TakeDescribed(); bought.has_value()) {
    return bought;
  }
  if (std::optional<TradeItemFocus> bartered = barter_.TakeDescribed(); bartered.has_value()) {
    return bartered;
  }
  if (std::optional<TradeItemFocus> laphined = laphine_.TakeDescribed(); laphined.has_value()) {
    return laphined;
  }
  if (std::optional<TradeItemFocus> reformed = item_reform_.TakeDescribed(); reformed.has_value()) {
    return reformed;
  }
  if (std::optional<TradeItemFocus> graded = grade_enchant_.TakeDescribed(); graded.has_value()) {
    return graded;
  }
  if (std::optional<TradeItemFocus> refined = npc_refine_.TakeDescribed(); refined.has_value()) {
    return refined;
  }
  if (std::optional<TradeItemFocus> enchanted = item_enchant_.TakeDescribed();
      enchanted.has_value()) {
    return enchanted;
  }
  return npc_shop_.TakeDescribed();
}

}  // namespace moonclient
