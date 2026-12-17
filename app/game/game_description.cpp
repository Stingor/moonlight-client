// LES DESCRIPTIONS, VUES DE LA BOUCLE : celles d'un objet, d'une compétence et
// de l'objet survolé, composées avant le dessin ; puis ce que les autres
// fenêtres en demandent — quel objet ou quelle compétence décrire, ce que la
// souris survole — et ce que les fenêtres de description demandent elles-mêmes :
// suivre un lien, interroger le serveur sur une compétence.
//
// 🔴 PLUSIEURS FENÊTRES DEMANDENT, UNE SEULE L'A FAIT : c'est ici qu'on tranche,
// dans un ordre fixe, parce que le joueur n'a qu'une souris.
//
// ⚠ ET C'EST ICI QUE SE DÉCIDE CE QU'ON N'ENVOIE PAS. `ui` ne possède rien : la
// fenêtre redemande à chaque image, sans savoir ce que le monde porte déjà.
// Aucune cadence ne peut vivre là-bas.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "ro/core/error.h"
#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/sim/bank.h"
#include "ro/sim/chat_line.h"
#include "ro/sim/inventory.h"
#include "ro/sim/world.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/navigation_window.h"
#include "ro/ui/rich_text.h"

#include "chat/chat_place_link.h"
#include "game/bug_report_route.h"
#include "game/cash_shop_stage.h"
#include "game/game.h"
#include "game/mail_stage.h"
#include "game/navigation_windows.h"
#include "game/npc_shop_stage.h"
#include "game/trade_stages.h"
#include "game/ui_answers.h"
#include "game/ui_stage.h"
#include "game/ui_window_rounds.h"
#include "items/armory_desk.h"
#include "items/item_move_refusal.h"
#include "options/bug_report_options.h"
#include "options/description_options.h"
#include "world/player_report.h"

namespace moonclient {
namespace {

// La pastille de la navigation qui montre ce qu'une recherche d'un lien demande.
[[nodiscard]] ro::ui::NavigationFilter NavigationFilterOf(ro::ui::RichPlaceSearch shows) noexcept {
  switch (shows) {
    case ro::ui::RichPlaceSearch::kMaps:
      return ro::ui::NavigationFilter::kMaps;
    case ro::ui::RichPlaceSearch::kNpcs:
      return ro::ui::NavigationFilter::kNpcs;
    case ro::ui::RichPlaceSearch::kMonsters:
      return ro::ui::NavigationFilter::kMonsters;
    case ro::ui::RichPlaceSearch::kAll:
      break;
  }
  return ro::ui::NavigationFilter::kAll;
}

}  // namespace

// LE LIEN SUIVI DEPUIS LA DESCRIPTION D'UNE COMPÉTENCE.
//
// ⚠ LE MÊME TRAITEMENT QUE CELUI D'UN OBJET : ce qu'on fait d'une adresse ou
// d'un lieu ne dépend pas de la fenêtre d'où il vient. Seule l'action diffère,
// parce qu'elle porte deux demandes de plus.
// CE QU'ON A CHOISI DANS LE MENU D'UN LIEN DU TEXTE : un objet ou un monstre a
// les gestes de tout lien de son genre, un lieu ceux de tout lien de lieu, et
// « Y aller » y vaut le clic — le guidage du lien, cible et trajet compris.
void Game::FollowTextLinkMenu(const ro::ui::RichLinkMenuAsk& asked, std::uint32_t now_ms) {
  const ro::ui::ChatLinkAsk& thing = asked.thing;
  if (thing.gesture != ro::ui::ChatLinkGesture::kNothing && thing.item_id != 0) {
    if (thing.kind == ro::ui::ChatLinkKind::kMonster) {
      FollowMonsterGesture(thing.gesture, DatabaseMonsterLink(thing.item_id), /*by_view=*/false,
                           now_ms);
    } else {
      FollowCatalogItem(thing, now_ms);
    }
  }
  if (asked.place_gesture == ro::ui::ChatLinkGesture::kDescribe) {
    FollowPlaceLink(asked.place, now_ms);
  } else if (asked.place_gesture != ro::ui::ChatLinkGesture::kNothing) {
    FollowPlaceGesture(asked.place_gesture,
                       PlaceLink{.map = asked.place.map, .x = asked.place.x, .y = asked.place.y},
                       now_ms);
  }
}

void Game::FollowSkillDescriptionLink(const ro::ui::SkillDescriptionAction& asked,
                                      std::uint32_t now_ms) {
  ro::ui::DescriptionWindowAction relayed;
  relayed.followed = asked.followed;
  relayed.followed_kind = asked.followed_kind;
  relayed.text_menu = asked.text_menu;
  FollowDescriptionLink(relayed, now_ms);
}

void Game::FollowDescriptionLink(const ro::ui::DescriptionWindowAction& asked,
                                 std::uint32_t now_ms) {
  FollowTextLinkMenu(asked.text_menu, now_ms);
  if (asked.followed.empty()) {
    return;
  }
  if (asked.followed_kind == ro::ui::RichLinkKind::kItem) {
    // UN OBJET SE DÉCRIT, comme au clic de tout lien d'objet.
    if (const std::optional<std::uint32_t> item_id = ro::ui::ReadRichItem(asked.followed)) {
      FollowCatalogItem(
          ro::ui::ChatLinkAsk{.gesture = ro::ui::ChatLinkGesture::kDescribe, .item_id = *item_id},
          now_ms);
    }
    return;
  }
  if (asked.followed_kind == ro::ui::RichLinkKind::kMonster) {
    // UN MONSTRE OUVRE SA FICHE, comme au clic de tout lien de monstre.
    if (const std::optional<std::uint32_t> monster_id = ro::ui::ReadRichMonster(asked.followed)) {
      FollowMonsterGesture(ro::ui::ChatLinkGesture::kDescribe, DatabaseMonsterLink(*monster_id),
                           /*by_view=*/false, now_ms);
    }
    return;
  }
  if (asked.followed_kind == ro::ui::RichLinkKind::kPlace) {
    // LE LIEU LANCE LE GUIDAGE, et la conversation dit vers où, comme pour un
    // lieu partagé : le trajet se lit sur la minimap et au sol, la destination
    // reste écrite et cliquable.
    const std::optional<ro::ui::RichPlace> place = ro::ui::ReadRichPlace(asked.followed);
    if (!place) {
      ro::core::LogWarning("description : lieu illisible — {}", asked.followed);
      return;
    }
    FollowPlaceLink(*place, now_ms);
    return;
  }
  // 🔴 UNE ADRESSE OUVRE UN PROGRAMME DU SYSTÈME, et elle vient d'une DONNÉE du
  // jeu. On n'ouvre donc que ce qu'on reconnaît : `http://` ou `https://`, en
  // toutes lettres. Un simple « commence par http » laisserait passer un
  // « httpfoo:// » — et tout autre schéma ouvrirait ce que le système lui
  // associe, ce qui n'est pas ce que le joueur a cliqué.
  const bool safe = asked.followed.starts_with("http://") || asked.followed.starts_with("https://");
  if (!safe) {
    ro::core::LogWarning("description : adresse refusée — {}", asked.followed);
    return;
  }
  if (!SDL_OpenURL(asked.followed.c_str())) {
    ro::core::LogWarning("description : {} n'a pas pu s'ouvrir", asked.followed);
  }
}

void Game::StageDescriptions(std::uint32_t now_ms) {
  // OÙ LES DEUX FENÊTRES S'OUVRENT : le réglage, relu à chaque image — il se
  // change fenêtre ouverte, dans le panneau.
  const ro::ui::DescriptionPlacement placement = settings_->options().descriptions().placement();
  windows_.description->placement = placement;
  windows_.skill_description->placement = placement;
  windows_.description->compare = settings_->options().descriptions().compare();
  const ro::ui::RichTextSelect text_select = settings_->options().descriptions().text_select();
  windows_.description->text_select = text_select;
  ro::ui::DescriptionWindowState& database_sheet =
      windows_.monster_sheet->database.state.item_sheet;
  database_sheet.text_select = text_select;
  // LA FICHE QUE LE STAFF DEMANDE À ÉDITER, d'un geste sur un item de n'importe quelle
  // fenêtre. Le droit se relit ici.
  for (ro::ui::DescriptionWindowState* const sheet : {&*windows_.description, &database_sheet}) {
    sheet->staff_edits = Rights().staff_tools;
    if (const std::uint32_t asked = std::exchange(sheet->edit_asked, 0);
        asked != 0 && sheet->staff_edits) {
      ro::ui::OpenItemSheetEditor(windows_.staff_tools->item_editor, asked);
    }
  }
  windows_.skill_description->text_select = text_select;
  // LE LIVRE : sa fenêtre s'ouvre où les descriptions s'ouvrent, et la
  // récitation avance à chaque image. Une ligne dite rouvre la conversation
  // si le joueur l'avait fermée : c'est là qu'elle s'écrit.
  BookReader& books = item_description_->books();
  if (books.Tick(world_, windows_.book, now_ms)) {
    windows_.chat->main.open = true;
  }
  windows_.book->placement = placement;
  windows_.book_view = &books.view();
  windows_.book_recital = books.recital_line();
  // LA DESCRIPTION SE REFAIT À CHAQUE IMAGE : le nom décoré suit l'objet, qui
  // peut se faire sertir ou raffiner pendant qu'on le lit.
  //
  // ⚠ FENÊTRE OUVERTE SEULEMENT : l'objet décrit reste désigné après la
  // fermeture, et sans cette garde son nom se recomposerait à chaque image pour
  // une fenêtre que personne ne voit. Rouverte, elle se refait avant son dessin.
  if (windows_.description->open) {
    item_description_->Refresh(world_, windows_.description->item_id,
                               windows_.description->from_holder, windows_.description->from_slot);
    item_description_->NoteBack(
        windows_.description->back.empty() ? 0 : windows_.description->back.back());
  }
  // CE QUE LE SERVEUR SEUL SAIT : les sources et le script, demandés dès que la
  // fenêtre est ouverte. ⚠ À CHAQUE IMAGE, fermée comprise : c'est ainsi que la
  // vue voit la RÉOUVERTURE, qui fait redemander les sources.
  item_description_->AskFacts(link_, windows_.description->open, windows_.description->item_id,
                              now_ms);
  if (windows_.description->open) {
    // CE QUE LA BASE DE DONNÉES AJOUTE — « Général », les sources de repli,
    // « Vendu chez » —, puis ce que la boutique, l'Atlas et le staff ajoutent.
    database_.FillItemSheet(ro::ui::ItemSheetHost::kDescriptionWindow,
                            windows_.description->item_id, DatabaseContextNow(now_ms),
                            *item_description_);
    DecorateItemSheet(*item_description_, windows_.description->item_id);
    // LE PANTIN DU « VIEWID », quand sa ligne est survolée.
    item_description_->RefreshDoll(
        world_, windows_.description->doll,
        pieces_.cash_shop->hat_effects().OrdinalOf(windows_.description->item_id) != 0, styles_,
        now_ms);
  }
  // ⚠ L'APERÇU NE SE BÂTIT QUE S'IL SE MONTRE : sans le réglage, il n'a rien à
  // composer, et une description entière par image de survol serait payée pour
  // rien.
  //
  // 🔴 LE SURVOL DEMANDE LA BASE DU SERVEUR : les faits d'un objet — type,
  // attaque, défense, poids, niveaux, prérequis — ne sont plus dans le texte de
  // la table, mais dans le bloc qu'elle compose. La fenêtre de description la
  // demande à son ouverture ; l'aperçu, qui peut venir avant, la demande aussi.
  if (hovered_item_ != 0) {
    database_.Read();
  }
  description_preview_->Refresh(world_, hovered_item_, hovered_holder_, hovered_slot_);
  description_preview_->NoteTradeNotice(
      ItemTradeNoticeOf(pieces_.move_refusals->RulesOf(hovered_item_), world_.group_level()));
  skill_description_->Refresh(windows_.skill_description->skill_id, world_);
  skill_description_->NoteStaffWarp(Rights().staff_tools);
}

void Game::ApplyDescriptionAnswers(const UiStage::Answers& answers, std::uint32_t now_ms) {
  // ── LA DESCRIPTION D'UN OBJET ───────────────────────────────────────────────
  //
  // ⚠ PLUSIEURS FENÊTRES PEUVENT LA DEMANDER, une seule l'a demandée : le joueur
  // n'a qu'une souris. On prend la première qui parle.
  //
  // ⚠ ELLE SE REPLACE SOUS LE CURSEUR À CHAQUE DEMANDE, même déjà ouverte : on
  // décrit un objet après l'autre, et une fenêtre restée au loin obligerait à
  // aller la chercher des yeux.
  std::uint32_t described = answers.inventory->describe_id;
  std::uint16_t described_slot = answers.inventory->describe_slot;
  ro::ui::ItemHolder described_holder = ro::ui::ItemHolder::kInventory;
  if (described == 0) {
    described = answers.cart->describe_id;
    described_slot = answers.cart->describe_slot;
    described_holder = ro::ui::ItemHolder::kCart;
  }
  if (described == 0) {
    described = answers.storage->describe_id;
    described_slot = answers.storage->describe_slot;
    described_holder = ro::ui::ItemHolder::kStorage;
  }
  if (described == 0) {
    // ⚠ LA FICHE REND UNE PLACE DE SAC, pas une place de mannequin : c'est donc
    // bien le sac qu'il faut interroger pour décorer le nom.
    described = answers.character->describe_id;
    described_slot = answers.character->describe_slot;
    described_holder = ro::ui::ItemHolder::kInventory;
  }
  if (described == 0 && answers.shortcuts->describe >= 0) {
    // ⚠ UNE CASE NE CONNAÎT PAS DE PLACE, seulement un IDENTIFIANT — c'est ce
    // qui lui permet de survivre à la pile qu'on vide. Le nom décoré, lui, a
    // besoin d'une place : on la cherche donc dans le sac, au moment de décrire.
    // Sans exemplaire sous la main, le nom de base fera l'affaire.
    described = shortcuts_->DescribedItem(static_cast<std::size_t>(answers.shortcuts->describe),
                                          world_, &described_slot);
    described_holder = ro::ui::ItemHolder::kInventory;
  }
  // ⚠ REDEMANDER L'OBJET QU'ELLE MONTRE LA FERME : le même clic droit ouvre et
  // referme, sans aller chercher la croix. Le même OBJET, c'est la même place
  // dans le même contenant — deux exemplaires d'un identifiant diffèrent par
  // leur raffinement et leurs cartes.
  const bool same_item = windows_.description->open && described != 0 &&
                         windows_.description->item_id == described &&
                         windows_.description->from_slot == described_slot &&
                         windows_.description->from_holder == described_holder;
  if (same_item && !ro::ui::TakeStaffEdit(windows_.description, described)) {
    windows_.description->open = false;
  } else if (!same_item && described != 0) {
    ro::ui::OpenItemDescription(windows_.description, described, described_slot, described_holder);
  }
  // ── LA DESCRIPTION D'UNE COMPÉTENCE ───────────────────────────────────────
  //
  // Le grimoire la demande au Ctrl + clic droit, la barre au clic droit ; la
  // redemander pour la compétence qu'elle montre la referme.
  std::uint16_t described_skill = answers.character->grimoire.describe;
  if (described_skill == 0 && answers.shortcuts->describe >= 0) {
    described_skill =
        shortcuts_->DescribedSkill(static_cast<std::size_t>(answers.shortcuts->describe));
  }
  ro::ui::AskSkillDescription(windows_.skill_description, described_skill);
  // LA FICHE DE LA FENÊTRE : ce qu'elle a demandé se route comme celle de la
  // base, sur l'objet qu'elle montre.
  RouteItemSheet(answers.description, windows_.description->item_id, *item_description_,
                 ro::ui::ItemSheetHost::kDescriptionWindow, now_ms);
  const ro::ui::ChatLinkAsk& odds = answers.description->link;
  // La case « Comparer » de la fenêtre : c'est le réglage lui-même.
  if (answers.description->compare_changed) {
    settings_->options().descriptions().SetCompare(answers.description->compare,
                                                   &settings_->file());
  }
  RouteBugReports(answers, windows_, world_, *item_description_, skill_description_->view(),
                  settings_->options().bug_report().buttons(), link_);
  // « SIGNALER CE JOUEUR » : l'envoi que sa fenêtre demande.
  pieces_.player_report->Advance(windows_.player_report, answers.player_report, world_.player_id(),
                                 link_);
  if (answers.book->closed) {
    item_description_->books().NoteClosed(windows_.book->item_id, answers.book->page);
  }
  FollowSkillDescriptionLink(answers.skill_description, now_ms);
  skill_facts_.Ask(answers.skill_description, world_.skill_facts(), now_ms, link_);
  // CE QUE LA SOURIS SURVOLE, retenu pour l'image suivante. ⚠ PLUSIEURS
  // FENÊTRES RÉPONDENT, une seule est survolée : le joueur n'a qu'une souris.
  // Le sertissage et la conversation complètent ce relevé après lui.
  // ⚠ CHAQUE FENÊTRE A SON RÉGLAGE, et c'est ici qu'il décide : une fenêtre qui
  // n'en veut pas ne fournit aucun objet, donc l'aperçu ne se compose ni ne se
  // dessine. Le filtrer plus loin ferait bâtir une description pour rien.
  //
  // 🔴 ET LA PLACE VIENT AVEC SON CONTENANT. C'est elle qui donne au nom son
  // raffinement, ses cartes et sa forge : sans elle l'aperçu n'écrivait que le
  // nom de base, et « +7 Knife [3] » s'y lisait « Knife ».
  hovered_item_ = 0;
  hovered_slot_ = 0;
  hovered_holder_ = ro::ui::ItemHolder::kInventory;
  if (windows_.inventory->hover_preview) {
    hovered_item_ = answers.inventory->hovered_id;
    hovered_slot_ = answers.inventory->hovered_slot;
  }
  if (hovered_item_ == 0 && windows_.cart->hover_preview) {
    hovered_item_ = answers.cart->hovered_id;
    hovered_slot_ = answers.cart->hovered_slot;
    hovered_holder_ = ro::ui::ItemHolder::kCart;
  }
  if (hovered_item_ == 0 && windows_.storage->hover_preview) {
    hovered_item_ = answers.storage->hovered_id;
    hovered_slot_ = answers.storage->hovered_slot;
    hovered_holder_ = ro::ui::ItemHolder::kStorage;
  }
  if (hovered_item_ == 0 && windows_.character->hover_preview) {
    hovered_item_ = answers.character->hovered_id;
    hovered_slot_ = answers.character->hovered_slot;
  }
  // LES COMMERCES, qui montrent leur aperçu comme le sac : un objet du sac
  // par sa case, un objet de la boutique par son identifiant.
  if (hovered_item_ == 0) {
    // Une pièce jointe de courrier survolée vaut une offre de commerce, et une
    // carte de la boutique de vote aussi.
    TradeItemFocus traded =
        pieces_.trade->hovered().item_id != 0 ? pieces_.trade->hovered() : pieces_.mail->hovered();
    if (const std::optional<ro::vfs::ItemLink>& voted = pieces_.cash_shop->hovered();
        traded.item_id == 0 && voted.has_value()) {
      traded = TradeItemFocus{.item_id = voted->item_id, .link = voted};
    }
    hovered_item_ = traded.item_id;
    hovered_slot_ = traded.bag_slot;
    hovered_holder_ = ro::ui::ItemHolder::kInventory;
    // L'OBJET D'UN AUTRE — une offre d'échoppe — s'aperçoit comme un lien :
    // ce qu'il porte voyage avec lui.
    if (traded.item_id != 0 && traded.link.has_value() && description_preview_.has_value()) {
      description_preview_->NoteLinked(*traded.link);
      hovered_slot_ = 0;
      hovered_holder_ = ro::ui::ItemHolder::kChatLink;
    }
  }
  // ⚠ L'ALBUM DE CARTES MONTRE SON APERÇU SANS RÉGLAGE, et la carte EN ENTIER :
  // on y regarde des cartes, c'est justement ce qu'on vient voir. Sans place —
  // une pochette n'est pas un objet qu'on tient.
  // Un objet de la table de tirage, sans place : c'est une entrée de catalogue.
  if (hovered_item_ == 0 && odds.hovered_id != 0 &&
      odds.hovered_kind == ro::ui::ChatLinkKind::kItem) {
    hovered_item_ = odds.hovered_id;
    hovered_slot_ = 0;
    hovered_holder_ = ro::ui::ItemHolder::kInventory;
  }
  if (hovered_item_ == 0 && answers.card_album->hovered_id != 0) {
    hovered_item_ = answers.card_album->hovered_id;
    hovered_slot_ = 0;
    hovered_holder_ = ro::ui::ItemHolder::kCardAlbum;
  }
  // UNE PIÈCE DE L'ARMURERIE s'aperçoit comme un lien : elle n'est dans aucun
  // contenant du personnage, et ce qu'elle porte voyage avec elle.
  if (const ro::ui::ArmoryWindowAction& armory = answers.armory;
      hovered_item_ == 0 && armory.hovered_id != 0) {
    hovered_item_ = armory.hovered_id;
    hovered_slot_ = 0;
    hovered_holder_ = ro::ui::ItemHolder::kInventory;
    const std::optional<ro::vfs::ItemLink> piece =
        armory.hovered_piece.has_value() ? pieces_.armory->PieceLink(*armory.hovered_piece)
                                         : std::nullopt;
    if (piece.has_value() && description_preview_.has_value()) {
      description_preview_->NoteLinked(*piece);
      hovered_holder_ = ro::ui::ItemHolder::kChatLink;
    }
  }
  // UN LOOK DE LA COLLECTION s'aperçoit par l'objet qui le représente.
  if (const ro::ui::ArmoryWindowAction& armory = answers.armory;
      hovered_item_ == 0 && armory.hovered_look.has_value()) {
    hovered_item_ = *armory.hovered_look;
    hovered_slot_ = 0;
    hovered_holder_ = ro::ui::ItemHolder::kInventory;
  }
}

void Game::FollowTradeItem(const TradeItemFocus& focus, std::uint32_t now_ms) {
  // LE LIEN DANS LA SAISIE : celui que porte l'objet d'un autre, sinon celui de
  // sa case du sac, sinon l'entrée du catalogue.
  if (focus.gesture == ro::ui::ChatLinkGesture::kRepost && !focus.link.has_value() &&
      focus.bag_slot != 0) {
    PostItemLink(world_.inventory(), focus.bag_slot);
    return;
  }
  // L'OBJET D'UN AUTRE se décrit et se relaie comme un lien : raffinement,
  // cartes et options voyagent avec lui. Le nôtre se décrit par sa case du sac.
  ItemGestureTarget item{.item_id = focus.item_id,
                         .from_slot = focus.bag_slot,
                         .link = focus.link.value_or(ro::vfs::ItemLink{.item_id = focus.item_id})};
  if (focus.link.has_value()) {
    item.from_slot = 0;
    item.from_holder = ro::ui::ItemHolder::kChatLink;
  }
  FollowItemGesture(focus.gesture, item, now_ms);
}

void Game::FollowPlaceLink(const ro::ui::RichPlace& place, std::uint32_t now_ms) {
  ro::ui::NavigationWindowState& window = windows_.navigation->state;
  if (place.search) {
    // UNE RECHERCHE ouvre toujours la fenêtre, sur la pastille que le lien
    // demande. ⚠ LA FENÊTRE NE CHERCHE PAS À L'OUVERTURE : la recherche part ici.
    ro::ui::OpenNavigationSearch(window, place.map, NavigationFilterOf(place.search_shows));
    navi_.Search(place.map, /*only_map=*/{}, world_.map_name());
    return;
  }
  // LE LIEU LANCE LE GUIDAGE, et la conversation dit vers où, comme pour un
  // lieu partagé : le trajet se lit sur la minimap et au sol, la destination
  // reste écrite et cliquable. Une carte ou un monstre s'écrit sans case.
  navi_.GuideToLink(place);
  const bool whole_map = place.target == ro::ui::RichPlaceTarget::kMap ||
                         place.target == ro::ui::RichPlaceTarget::kMonster;
  // CE QUE LE LIEN DÉSIGNE — le PNJ, le monstre — se nomme dans la ligne, et la
  // fenêtre s'ouvre sur sa fiche : son nom, son sprite, sa case.
  const std::optional<NaviSession::LinkSheet> sheet = navi_.SheetOfLink(place);
  const bool names_aimed = sheet.has_value() && sheet->hit.kind != ro::sim::NaviHitKind::kMap;
  world_.RecordChat(
      ro::sim::ChatKind::kServer, 0,
      PlaceDestinationLine(
          PlaceLink{.map = place.map, .x = whole_map ? 0 : place.x, .y = whole_map ? 0 : place.y},
          names_aimed ? std::string_view(sheet->term) : std::string_view()),
      now_ms);
  if (!place.open_window) return;
  if (!sheet.has_value()) {
    window.open = true;
    window.raise = true;
    return;
  }
  ro::ui::OpenNavigationSearch(window, sheet->term, sheet->filter, sheet->bound_map);
  navi_.Search(sheet->term, sheet->bound_map, world_.map_name());
  window.select_on_results = navi_.navigation_view.RowOf(sheet->hit);
}

}  // namespace moonclient
