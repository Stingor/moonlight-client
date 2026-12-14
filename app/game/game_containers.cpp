// LES CONTENANTS, VUS DE LA BOUCLE : le sac, la charrette, le coffre et la
// banque — leurs vues composées avant le dessin, puis ce que leurs fenêtres ont
// demandé.
//
// ⚠ ILS VONT ENSEMBLE PARCE QU'ILS SE RÉPONDENT : le coffre ouvert change la
// destination du sac, le raccourci de l'un ouvre l'autre, et le même geste
// peut venir de deux fenêtres. Les objets tirés de l'un à l'autre vivent dans
// `game_item_drag.cpp`.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/net/storage_partitions.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/sim/actor.h"
#include "ro/sim/world.h"
#include "ro/ui/bank_window.h"
#include "ro/ui/companion_ai_window.h"
#include "ro/ui/companion_tactic_window.h"
#include "ro/ui/pet_window.h"
#include "ro/vfs/item_table.h"

#include "character/equip_slot_map.h"
#include "game/armory_bug_report.h"
#include "game/cart_choice_stage.h"
#include "game/cash_shop_stage.h"
#include "game/companion_ai_stage.h"
#include "game/game.h"
#include "game/homunculus_stage.h"
#include "game/mail_stage.h"
#include "game/mercenary_stage.h"
#include "game/message_language.h"
#include "game/pet_stage.h"
#include "game/repair_stage.h"
#include "game/skin_image_of.h"
#include "game/spell_list_stage.h"
#include "game/talkbox_stage.h"
#include "game/trade_stages.h"
#include "game/ui_answers.h"
#include "game/ui_stage.h"
#include "game/warp_list_stage.h"
#include "items/armory_desk.h"
#include "items/armory_look_tiers.h"
#include "items/item_move_refusal.h"
#include "items/move_rooms.h"
#include "items/reported_item.h"
#include "items/transfer_hold.h"
#include "options/armory_options.h"
#include "options/companion_zones_memory.h"
#include "options/description_options.h"
#include "options/item_tab_order_options.h"
#include "options/option_pages.h"
#include "quest/quest_npc_node.h"
#include "world/actor_view.h"
#include "world/click_action.h"

namespace moonclient {

void Game::StageContainers() {
  // LE SAC SE REFAIT AVANT LE DESSIN : l'onglet et le filtre décident de ce
  // qu'il porte, et les deux peuvent avoir changé à l'image précédente.
  // ⚠ LE TRI NE SE DEMANDE QUE TAILLE DÉVERROUILLÉE : c'est la condition sous
  // laquelle son bouton existe, et un tri qui survivrait à la disparition de son
  // bouton écraserait l'ordre du serveur sans que rien ne l'explique.
  //
  // ⚠ LA TABLE DES PLACES NE DESCEND QUE SI LE PLACEMENT LIBRE EST EN VIGUEUR, et
  // c'est le drapeau DE LA FENÊTRE qui le dit : il porte déjà les trois
  // conditions — le réglage, le verrou de taille et l'onglet. Relire le réglage
  // ici en oublierait deux.
  bag_->Refresh(windows_.inventory->open, world_, windows_.inventory->tab,
                windows_.inventory->filter, settings_->options().inventory_drop_locked(),
                settings_->options().inventory_sorted() && !windows_.inventory->size_locked,
                windows_.inventory->free_layout ? &settings_->item_layout() : nullptr);
  windows_.inventory_view->cart_available = bag_->cart_available();
  windows_.inventory_view->quest_bag = bag_->quest_bag();
  windows_.inventory_view->quest_tab_icon = bag_->quest_tab_icon();
  windows_.inventory_view->quest_tab_icon_idle = bag_->quest_tab_icon_idle();
  windows_.inventory_view->quest_news = bag_->quest_news();
  StageCardInsert();
  // Les mots tenus par `ItemWords` suivent la langue avant que les fenêtres qui
  // les écrivent ne se composent.
  FollowMessageLanguage(pieces_.item_words, pieces_.item_words_language);
  StageWarpList(world_, pieces_.item_words,
                pieces_.map_display_names->has_value() ? &**pieces_.map_display_names : nullptr,
                windows_);
  // LA LISTE DES CHARRETTES QU'OUVRE `MC_CHANGECART`, dressée au niveau de base
  // du moment où la compétence part.
  if (grimoire_.TakeCartChoiceAsked()) {
    pieces_.cart_choice->choice().OfferChange(world_.player_status().base_level);
  }
  pieces_.cart_choice->Stage(vfs_, pieces_.item_words, windows_.cart_choice,
                             windows_.cart_choice_view);
  pieces_.spell_list->Stage(pieces_.skill_tree->has_value() ? &**pieces_.skill_tree : nullptr,
                            pieces_.skill_icons->has_value() ? &**pieces_.skill_icons : nullptr,
                            world_, windows_.spell_list, windows_.spell_list_view);
  pieces_.repair->Stage(world_, windows_.repair, windows_.repair_view);
  // LES TROIS COMPAGNONS QUI ONT UNE FICHE.
  pieces_.pet->Stage(*vfs_, world_, pieces_, windows_.pet, windows_.pet_view, windows_.pet_hatch,
                     windows_.pet_hatch_view);
  windows_.pet_view->staff_allowed = Rights().staff_tools;
  windows_.pet_view->link_facts = ItemLinkFactsNow();
  pieces_.homunculus->Stage(world_, pieces_);
  pieces_.mercenary->Stage(world_, pieces_);
  // LA SAISIE QU'OUVRE LA POSE DE TALKIE BOX : la compétence attend son texte.
  if (const std::optional<GroundCast> cast = grimoire_.TakeTalkboxAsked()) {
    pieces_.talkbox->Ask(*cast);
  }
  pieces_.talkbox->Stage(pieces_.item_words, windows_.talkbox, windows_.talkbox_view);
  // LES RÉGLAGES AVANCÉS D'UNE TACTIQUE DE COMPAGNON.
  pieces_.companion_ai->StageTacticWindow(
      pieces_.homunculus, pieces_.mercenary,
      pieces_.skill_tree->has_value() ? &**pieces_.skill_tree : nullptr, windows_.companion_tactic,
      windows_.companion_tactic_view);
  // Ses distances s'arrêtent à la portée du jeu que le serveur annonce.
  windows_.companion_tactic_view->view_cells = world_.session().GameAreaCells();
  // LA FENÊTRE « IA DU COMPAGNON ».
  pieces_.companion_ai->StageAiWindow(
      pieces_.homunculus, pieces_.mercenary,
      CompanionAiWindowBooks{
          .world = world_,
          .skill_tree = pieces_.skill_tree->has_value() ? &**pieces_.skill_tree : nullptr,
          .statuses = &*pieces_.status_table,
          .words = &*pieces_.item_words,
          .monster_sheets = monster_sheet_.has_value() ? &monster_sheet_->book() : nullptr,
          .monster_list = &*pieces_.monster_list,
          .job_names = &*pieces_.job_names},
      windows_.companion_ai, windows_.companion_ai_view);
  // Le droit du staff, relu à chaque image : l'identifiant d'un skill au survol.
  windows_.companion_ai_view->staff_allowed = Rights().staff_tools;
  // La case « Montrer les zones au sol », tenue par les réglages.
  windows_.companion_ai_view->ground_zones_shown =
      settings_->options().pages().companion_zones->kept_shown;
  // 🔴 LE COFFRE MANGE L'ÉCHANGE SAC <-> CHARRETTE, et le serveur le refuse
  // sans un mot (`pc_cant_act2` compte `storage_flag`). Les deux fenêtres
  // doivent donc le savoir : l'une grise son entrée, l'autre change de
  // destination.
  windows_.inventory_view->storage_open = world_.storage_open();
  windows_.cart_view->storage_open = world_.storage_open();
  // UNE ÉCHOPPE EN PRÉPARATION GÈLE LES TRANSFERTS : les trois fenêtres le
  // montrent, et `HoldTransfers` retient ce qui passerait quand même.
  const bool frozen = pieces_.trade->PreparingStore();
  windows_.inventory_view->transfers_frozen = frozen;
  windows_.cart_view->transfers_frozen = frozen;
  windows_.storage_view->transfers_frozen = frozen;
  cart_->Refresh(windows_.cart->open, world_, windows_.cart->tab, windows_.cart->filter);
  // 🔴 SA FENÊTRE SE REFERME QUAND LA CHARRETTE PART. Le serveur la reprend d'un
  // paquet -- une compétence qu'on retire, une monture qu'on descend --, et le
  // joueur la retrouverait sinon rouverte à la prochaine charrette.
  //
  // ⚠ AU DÉPART SEULEMENT, pas tant qu'il n'y en a pas : à l'entrée en jeu, la
  // charrette n'est pas encore annoncée, et l'ouverture que le profil de
  // disposition vient de poser doit l'attendre — le dessin la tient cachée.
  if (cart_->departed()) {
    windows_.cart->open = false;
  }
  // ⚠ CE N'EST PAS LE JOUEUR QUI OUVRE SON COFFRE : la fenêtre recopie ce que le
  // serveur dit de la session, et son nom avec — c'est la seule chose qui
  // sépare le coffre personnel de celui de la guilde.
  // ⚠ SES FAVORIS DESCENDENT AVEC : ils vivent dans les réglages, qui savent
  // les écrire, et la vue ne fait que les lire.
  //
  // ⚠ LE FILTRE SE VIDE AVANT LA COMPOSITION, pas après : sinon la première
  // image du coffre ouvert serait filtrée par ce qu'on cherchait dans l'autre.
  const StorageGlance storage_now{world_.storage_open(), world_.open_storage_id()};
  if (storage_->FilterResets(settings_->options().storage_filter_kept(), storage_now)) {
    windows_.storage->filter[0] = '\0';
  }
  // UN COFFRE OUVERT DEMANDE LA BASE DU SERVEUR : c'est elle qui dit les objets
  // de quête qu'il tient encore, et donc s'il montre leur onglet.
  if (world_.storage_open()) {
    database_.Read();
  }
  storage_->GroupAlike(settings_->options().storage_group_alike());
  storage_->Refresh(world_, windows_.storage->tab, windows_.storage->filter,
                    &settings_->storage_favorites(), windows_.storage->sub_category,
                    &settings_->storage_tab_names());
  windows_.storage->open = world_.storage_open();
  windows_.storage_view->name = storage_->name();
  // LES COFFRES QU'ON PEUT OUVRIR, et lequel l'est : la fenêtre en fait une
  // rangée, et c'est le monde qui les tient.
  windows_.storage_view->shelves = storage_->shelves();
  windows_.storage_view->sub_categories = storage_->sub_categories();
  windows_.storage_view->pet_egg_tab_icon = storage_->pet_egg_tab_icon();
  windows_.storage_view->pet_egg_tab_icon_idle = storage_->pet_egg_tab_icon_idle();
  windows_.storage_view->quest_tab = storage_->quest_tab();
  windows_.storage_view->quest_tab_icon = storage_->quest_tab_icon();
  windows_.storage_view->quest_tab_icon_idle = storage_->quest_tab_icon_idle();
  // LA LISTE QUI RÉORDONNE LES ONGLETS pose les mêmes icônes, même coffre fermé
  // et sans onglet de quête : le joueur règle aussi ce qu'il ne voit pas encore.
  if (pieces_.item_icons->has_value()) {
    ro::render::ItemIcons& icons = **pieces_.item_icons;
    settings_->options().pages().item_tab_order->NoteTabIcons(
        ro::ui::ItemTabIcons{.pet_egg = SizedSkinImageOf(icons.GetGreyed(kPetEggTabIconItemId)),
                             .quest = SizedSkinImageOf(icons.GetGreyed(kQuestTabIconItemId))});
  }
  // ⚠ L'ONGLET OUVERT EST CELUI DE LA VUE : un coffre du serveur, ou la partition
  // affichée quand les onglets en sont.
  windows_.storage_view->open_shelf = storage_->open_shelf();
  windows_.storage_view->partition_shelves = storage_->partition_shelves();
  windows_.storage_view->partition_column = storage_->partition_column();
  // LE BANC : ses lignes, la capacité du coffre, et le dernier refus du serveur.
  windows_.storage_view->bench_rows = storage_->bench_rows();
  windows_.storage_view->bench_capacity = world_.storage().capacity();
  windows_.storage_view->bench_partition_max = world_.session().storage_partition_max;
  windows_.storage_view->bench_refusal = storage_->bench_refusal();
  windows_.storage_view->favorite_badge = storage_->favorite_badge();
  // LES FAVORIS DU COFFRE, PAR PILE, SONT AU SERVEUR (lot 5, F1) : la liste locale
  // part une fois en reprise, puis se refait de ce que le serveur montre.
  //
  // 🔴 SEULEMENT LE COFFRE DE COMPTE, OUVERT ET REMPLI (R5). Le coffre de guilde
  // n'a pas de favoris au serveur : son miroir aurait effacé la liste, et la
  // protection à la vente avec elle. Et la reprise attend que le coffre soit là :
  // partie plus tôt, le fichier était renommé pour un import que rien ne garantit.
  const bool account_storage_shown =
      world_.storage_open() && !world_.storage().filling() && !IsGuildStorage(world_.storage());
  if (world_.session().storage_favorites_served && account_storage_shown) {
    if (storage_->TakeFavoriteImportTurn()) {
      const std::vector<std::uint32_t> ids = settings_->TakeStorageFavoritesToImport();
      if (!ids.empty()) {
        const ro::core::Result<void> sent = ro::net::RequestStorageFavoriteImport(link_, ids);
        if (!sent) {
          ro::core::LogWarning("coffre : reprise des favoris non émise — {}",
                               ro::core::Describe(sent.error()));
        }
      }
    }
    settings_->MirrorStorageFavorites(storage_->served_favorite_ids());
  }
  windows_.storage_view->cart_available = bag_->cart_available();
  // ⚠ NI CELLE-CI : la banque s'ouvre sur la RÉPONSE du serveur, qui bascule.
  // Voir `ro/net/bank.h` — il n'y a pas de « rafraîchir », redemander le solde
  // refermerait la fenêtre.
  windows_.bank->open = world_.bank().open();
  // L'ALBUM DE CARTES. ⚠ SA VUE NE SE COMPOSE QUE FENÊTRE OUVERTE : nommer neuf
  // cents cartes pour personne serait du gaspillage. Fermée, la fenêtre garde
  // la dernière — elle n'en lit rien, elle rend seulement son verrou.
  windows_.inventory_view->album_open = windows_.card_album->open;
  // LE MENU D'UNE CASE est celui de tout lien d'objet, dans les trois contenants.
  const ro::ui::ItemLinkFacts link_facts = ItemLinkFactsNow();
  windows_.inventory_view->link_facts = link_facts;
  windows_.cart_view->link_facts = link_facts;
  windows_.storage_view->link_facts = link_facts;
  // LE COURRIER EN COURS D'ÉCRITURE : une pièce jointe peut partir du menu.
  windows_.inventory_view->mail_writing = pieces_.mail->writing();
  // LE BOUTON « Vider » DE LA BARRE DE TITRE, pour le staff seulement.
  windows_.inventory_view->staff_tools = Rights().staff_tools;
  if (windows_.card_album->open) {
    card_album_.Compose(
        CardAlbumPieces{
            .items =
                pieces_.wardrobe->has_value() ? &(*pieces_.wardrobe)->catalog().items : nullptr,
            .icons = pieces_.item_icons->has_value() ? &**pieces_.item_icons : nullptr,
            .thumbnails =
                pieces_.card_thumbnails->has_value() ? &**pieces_.card_thumbnails : nullptr,
            .packages = &*pieces_.package_items},
        world_, windows_.card_album, Rights().staff_tools);
  }
  windows_.card_album_view = &card_album_.view();
  // L'ARMURERIE, même régime : composée fenêtre ouverte seulement, et sa vue
  // descend toujours — fermée, la fenêtre n'en lit rien, elle rend son verrou.
  settings_->options().pages().armory->NoteServed(ArmoryDesk::Served(world_),
                                                  world_.session().server_rules_received);
  if (settings_->options().pages().armory->NoteWindow(*windows_.armory)) {
    settings_->file().Touch();
  }
  windows_.armory->compare_worn = settings_->options().descriptions().compare();
  if (windows_.armory->open) {
    // Les deux mains d'une arme se lisent dans la base du serveur.
    database_.Read();
    pieces_.armory->Compose(
        ArmoryTables{
            .items =
                pieces_.wardrobe->has_value() ? &(*pieces_.wardrobe)->catalog().items : nullptr,
            .words = &*pieces_.item_words,
            .icons = pieces_.item_icons->has_value() ? &**pieces_.item_icons : nullptr,
            .option_names = &*pieces_.random_option_names,
            .jobs = &*pieces_.job_names,
            .server_db = &database_.base(),
            .achievements =
                pieces_.achievement_catalog->has_value() ? &**pieces_.achievement_catalog : nullptr,
            .titles = pieces_.titles->has_value() ? &**pieces_.titles : nullptr,
            .look_achievements = kArmoryLookAchievementIds,
            .trade_rules = [refusals = &*pieces_.move_refusals](
                               std::uint32_t item_id) { return refusals->RulesOf(item_id); },
            .group_level = world_.group_level(),
            .equip_switch = ledger_.equip_switch(),
            .hat_effects = &pieces_.cash_shop->hat_effects()},
        world_);
    pieces_.armory->ComposeIcons(windows_.armory->pieces_drawn);
    // LE CORPS DES MANNEQUINS : le personnage connecté à pied, son métier
    // exercé et ses couleurs, rien sur lui. Une monture, une tête d'orc ou une
    // combinaison sont des états, pas une tenue.
    std::optional<ro::render::ActorLook> body;
    if (const ro::sim::Actor* me = world_.player();
        me != nullptr && pieces_.wardrobe->has_value()) {
      body = LookOf(*me);
      body->job = me->look.job;
      body->cash_mount = false;
      body->orc_head = false;
      body->madogear_suit = false;
      styles_.Dress(world_.player_id(), *body, **pieces_.wardrobe, world_.styles());
      KeepBodyOnly(*body);
    }
    pieces_.armory->ComposeMannequins(body.has_value() ? &*body : nullptr,
                                      windows_.armory->mannequins_drawn);
    // Les pantins des looks portent le même corps.
    pieces_.armory->ComposeLooks(body.has_value() ? &*body : nullptr, windows_.armory->looks);
  }
  // LE SAC N'Y ENVOIE RIEN tant que la fenêtre ne prend rien elle-même.
  pieces_.armory->DressBag(*windows_.inventory_view, *windows_.armory, world_);
  windows_.armory_view = &pieces_.armory->view();
}

void Game::ApplyContainerAnswers(const UiStage::Answers& answers, std::uint32_t now_ms) {
  pieces_.move_refusals->SeeTime(now_ms);
  // UNE ÉCHOPPE EN PRÉPARATION GÈLE LES TRANSFERTS : voir `HoldTransfers`. Le
  // refus se dit, sans quoi le geste passerait pour une fenêtre cassée.
  ro::ui::InventoryWindowAction bag_asked = answers.inventory;
  ro::ui::CartWindowAction cart_asked = answers.cart;
  ro::ui::StorageWindowAction storage_asked = answers.storage;
  if (pieces_.trade->PreparingStore() && HoldTransfers(bag_asked, cart_asked, storage_asked)) {
    world_.RecordChat(ro::sim::ChatKind::kServer, 0,
                      ro::core::Tr("Échoppe en préparation : les transferts sont gelés."), now_ms);
  }
  // UN ITEM LÂCHÉ SUR UN ONGLET-PARTITION : la partition d'abord, le dépôt
  // ensuite. 🔴 DANS CET ORDRE, et ici : le serveur range un dépôt dans la
  // partition active, et `ApplyItemTransfer` peut déposer dans cette image même.
  // ⚠ LA PARTITION ACTIVE CHANGE AUSSI ICI, sans attendre la réponse : la place
  // du dépôt (`StorageRoomIn`) se mesure sur elle. Un refus du serveur la recale.
  if (storage_asked.deposit_partition >= 0 && storage_asked.received.client_slot != 0 &&
      world_.storage().partition_defs_known()) {
    const auto partition = static_cast<std::uint8_t>(storage_asked.deposit_partition);
    if (world_.storage().active_partition() != partition) {
      const ro::core::Result<void> sent = ro::net::RequestStoragePartition(link_, partition);
      if (!sent) {
        ro::core::LogWarning("coffre : choix de partition non émis — {}",
                             ro::core::Describe(sent.error()));
        storage_asked.received = {};
      } else {
        world_.storage().SetActivePartition(partition);
      }
    }
  }
  ApplyItemTransfer(ReceivedTransfer(bag_asked, cart_asked, storage_asked));
  bag_->Apply(bag_asked, link_, world_);
  PlaceDraggedItem(answers.inventory);
  // ── LÂCHER UN OBJET SUR LE MONDE, C'EST LE JETER ────────────────────────────
  //
  // C'est le geste du client, et c'est l'autre bout de celui qui range : on tire
  // un objet vers une fenêtre pour l'y mettre, vers le SOL pour s'en défaire.
  //
  // ⚠ CE QU'ON PORTE NE SE JETTE PAS : le serveur refuse — `pc_dropitem` regarde
  // le drapeau d'équipement —, et le menu ne le propose pas non plus.
  //
  // ⚠ ET UNE PILE DEMANDE COMBIEN, comme au menu. La question se pose à l'image
  // suivante, par le même souvenir : `app` ne dessine rien, il arme.
  //
  // ⚠ SOUS UNE SOURIS FIGÉE, LE SOL REFUSE L'OBJET : voir `WorldTakesClicks`.
  if (answers.dropped_on_nothing && !answers.dropped_item->worn &&
      !windows_.inventory->drop_locked &&
      WorldTakesClicks(MouseRouteOf(world_, grimoire_, world_mouse_.engagement, now_ms))) {
    const std::uint16_t slot = answers.dropped_item->client_slot;
    const ro::sim::InventoryItem* const item = world_.inventory().Find(slot);
    if (item != nullptr && pieces_.move_refusals->Refuses(*item, ItemMove::kDrop, world_)) {
      // Refusé d'avance : la question de quantité ne se pose pas.
    } else if (item != nullptr && item->amount > 1) {
      windows_.inventory->asking_slot = slot;
      windows_.inventory->asked_amount = 1;
      windows_.inventory->asking_verb = ro::ui::ItemVerb::kDrop;
    } else if (item != nullptr) {
      ro::ui::InventoryWindowAction thrown;
      thrown.verb = ro::ui::ItemVerb::kDrop;
      thrown.slot = slot;
      thrown.amount = 1;
      bag_->Apply(thrown, link_, world_);
    }
  }
  cart_->Apply(cart_asked, link_, world_);
  // UN COFFRE REFERMÉ PAR ÉCHAP répond comme par sa croix : la pile n'a fait
  // que baisser l'interrupteur, que la session du serveur relèvera à l'image
  // suivante tant qu'on ne lui a rien dit.
  if (world_.storage_open() && !windows_.storage->open &&
      storage_asked.verb == ro::ui::StorageVerb::kNothing) {
    storage_asked.verb = ro::ui::StorageVerb::kClose;
  }
  storage_->Apply(storage_asked, link_, world_);
  // LE FAVORI D'UN OBJET DE COFFRE : un geste qui ne parle pas au serveur — il
  // n'en connaît aucun ici — et que les réglages écrivent dans leur fichier.
  if (answers.storage->toggle_favorite_id != 0) {
    // 🔴 PAR PILE, AU SERVEUR, quand il les garde : la pile, et son état inverse.
    const ro::sim::InventoryItem* const pile =
        world_.storage().Find(answers.storage->toggle_favorite_slot);
    // ⚠ LE COFFRE DE GUILDE GARDE LA LISTE LOCALE : le serveur n'y tient aucun
    // favori, et ignore la demande (R5).
    const bool served =
        world_.session().storage_favorites_served && !IsGuildStorage(world_.storage());
    if (served && pile != nullptr) {
      // Une ligne regroupée bascule toutes ses cases, qui partagent le favori.
      const std::uint16_t shown_slot = answers.storage->toggle_favorite_slot;
      const std::span<const std::uint16_t> alike = storage_->AlikeSlots(shown_slot);
      const std::span<const std::uint16_t> slots =
          alike.empty() ? std::span<const std::uint16_t>(&shown_slot, 1) : alike;
      for (const std::uint16_t slot : slots) {
        const ro::sim::InventoryItem* const copy = world_.storage().Find(slot);
        if (copy == nullptr) {
          continue;
        }
        const ro::core::Result<void> sent =
            ro::net::RequestStorageFavorite(link_, copy->client_slot, !pile->favorite);
        if (!sent) {
          ro::core::LogWarning("coffre : favori non émis — {}", ro::core::Describe(sent.error()));
          break;
        }
      }
    } else if (!served) {
      settings_->ToggleStorageFavorite(answers.storage->toggle_favorite_id);
    }
  }
  // LE NOM ET L'ICÔNE D'UN COFFRE : deux gestes qui ne parlent pas au serveur.
  // ⚠ LE NOM SE LIT DANS LE TAMPON DE LA FENÊTRE, où la saisie vit : l'action
  // ne dit que LEQUEL des coffres vient d'être renommé.
  // 🔴 SAUF POUR UNE PARTITION : son nom et son icône sont au SERVEUR (lot 5 ter),
  // qui les garde d'un PC à l'autre. Le raw (0) n'a pas de définition : il garde
  // les siens ici.
  const auto server_shelf = [&](int shelf) { return storage_->partition_shelves() && shelf > 0; };
  const auto edit_partition = [&](const ro::net::StoragePartitionEdit& edit) {
    const ro::core::Result<void> sent = ro::net::RequestStoragePartitionEdit(link_, edit);
    if (!sent) {
      ro::core::LogWarning("coffre : partition non modifiée — {}",
                           ro::core::Describe(sent.error()));
    }
  };
  if (answers.storage->renamed_shelf >= 0) {
    if (server_shelf(answers.storage->renamed_shelf)) {
      edit_partition({.op = ro::net::StoragePartitionOp::kRename,
                      .id = static_cast<std::uint8_t>(answers.storage->renamed_shelf),
                      .name = windows_.storage->shelf_name});
    } else {
      settings_->NameStorageShelf(static_cast<std::uint8_t>(answers.storage->renamed_shelf),
                                  windows_.storage->shelf_name);
    }
  }
  if (answers.storage->decorated_shelf >= 0) {
    if (server_shelf(answers.storage->decorated_shelf)) {
      edit_partition({.op = ro::net::StoragePartitionOp::kIcon,
                      .id = static_cast<std::uint8_t>(answers.storage->decorated_shelf),
                      .icon_item_id = answers.storage->decorate_item_id});
    } else {
      settings_->DecorateStorageShelf(static_cast<std::uint8_t>(answers.storage->decorated_shelf),
                                      answers.storage->decorate_item_id);
    }
  }
  // L'ALLURE D'UN ONGLET : TOUJOURS ICI, partition comprise — le serveur ne garde
  // que son nom et son icône, et rien de ce qui se dessine.
  if (answers.storage->restyled_shelf >= 0) {
    settings_->RestyleStorageShelf(static_cast<std::uint8_t>(answers.storage->restyled_shelf),
                                   answers.storage->restyle, now_ms);
  }
  // LE BANC : chaque geste est une opération du serveur, qui répond par la liste.
  if (answers.storage->bench_verb != ro::ui::StorageBenchVerb::kNothing) {
    ro::net::StoragePartitionEdit edit{.id = answers.storage->bench_id};
    const auto value = answers.storage->bench_value;
    switch (answers.storage->bench_verb) {
      case ro::ui::StorageBenchVerb::kCreate:
        edit.op = ro::net::StoragePartitionOp::kCreate;
        edit.size = static_cast<std::uint16_t>(std::max(0, value));
        edit.name = windows_.storage->bench_new_name;
        break;
      case ro::ui::StorageBenchVerb::kDelete:
        edit.op = ro::net::StoragePartitionOp::kDelete;
        break;
      case ro::ui::StorageBenchVerb::kResize:
        edit.op = ro::net::StoragePartitionOp::kResize;
        edit.size = static_cast<std::uint16_t>(std::max(0, value));
        break;
      case ro::ui::StorageBenchVerb::kRename:
        edit.op = ro::net::StoragePartitionOp::kRename;
        edit.name = windows_.storage->bench_name;
        break;
      case ro::ui::StorageBenchVerb::kIcon:
        edit.op = ro::net::StoragePartitionOp::kIcon;
        edit.icon_item_id = static_cast<std::uint32_t>(std::max(0, value));
        break;
      case ro::ui::StorageBenchVerb::kOrder:
        edit.op = ro::net::StoragePartitionOp::kOrder;
        edit.order = static_cast<std::uint8_t>(std::max(0, value));
        break;
      case ro::ui::StorageBenchVerb::kNothing:
        break;
    }
    edit_partition(edit);
    // ⚠ LE NOM SE VIDE UNE FOIS PARTI, et pas avant : la demande le lit dans le
    // tampon. Un double clic créait deux partitions (R5).
    if (answers.storage->bench_verb == ro::ui::StorageBenchVerb::kCreate) {
      windows_.storage->bench_new_name[0] = '\0';
    }
  }
  if (answers.storage->reset_shelf >= 0) {
    if (server_shelf(answers.storage->reset_shelf)) {
      // « Tout oublier » d'une partition : son icône seule. Son nom, elle le garde —
      // un onglet sans nom ne se reconnaîtrait plus dans le gestionnaire.
      edit_partition({.op = ro::net::StoragePartitionOp::kIcon,
                      .id = static_cast<std::uint8_t>(answers.storage->reset_shelf)});
      // Son allure, elle, est au client : elle s'oublie ici.
      settings_->RestyleStorageShelf(static_cast<std::uint8_t>(answers.storage->reset_shelf), {},
                                     now_ms);
    } else {
      settings_->ForgetStorageShelf(static_cast<std::uint8_t>(answers.storage->reset_shelf));
    }
  }
  // LE RETRAIT N'AVAIT NULLE PART OÙ ALLER. ⚠ DIT DANS LA CONVERSATION, là où le
  // joueur lit déjà tous les refus : un clic qui ne fait rien et ne dit rien
  // passe pour une fenêtre cassée.
  if (answers.storage->nowhere_to_take) {
    world_.RecordChat(ro::sim::ChatKind::kServer, 0,
                      ro::core::Tr("Ouvrez l'inventory ou le cart pour y retirer un item."),
                      now_ms);
  }
  // ⚠ LE MÊME GESTE DEPUIS DEUX FENÊTRES, et il ne part qu'une fois : les deux
  // raccourcis disent la même chose, et le joueur n'a qu'une souris.
  if (answers.inventory->toggle_storage || answers.cart->toggle_storage) {
    storage_->ToggleSession(link_, world_);
  }
  // LES RACCOURCIS VERS L'AUTRE FENÊTRE. ⚠ CEUX-LÀ NE PARLENT PAS AU SERVEUR :
  // le sac et la charrette sont des vues de ce que le monde porte déjà, et le
  // bouton ne fait qu'ouvrir ou refermer la vue. Seul le coffre est une session.
  //
  // ⚠ ET LE MÊME GESTE VIENT DE DEUX FENÊTRES, mais ne bascule qu'une fois :
  // deux raccourcis mènent au même endroit, et deux bascules dans la même image
  // se seraient annulées.
  if (answers.inventory->toggle_cart || answers.storage->toggle_cart) {
    windows_.cart->open = !windows_.cart->open;
  }
  // Le « Vider » du staff : le droit se relit ici, au geste.
  if (answers.inventory->staff_wipe) {
    SendStaffItemReset(Rights(), link_, world_);
  }
  if (answers.inventory->staff_store_all) {
    SendStaffStoreAll(Rights(), link_, world_);
  }
  if (answers.cart->toggle_inventory || answers.storage->toggle_inventory) {
    windows_.inventory->open = !windows_.inventory->open;
  }
  // L'ALBUM DE CARTES : ce qu'il a demandé au serveur et au fichier du staff,
  // ce que le sac lui offre, et ce qui reste à la partie — décrire, la base de
  // données du site, ses réglages.
  const ro::ui::CardAlbumWindowAction& asked = answers.card_album;
  card_album_.Apply(asked, link_, now_ms);
  // ⚠ LE SAC OFFRE, L'ALBUM DÉCIDE — dépôt ou sacrifice — à l'image suivante :
  // lui seul sait si la pochette est ouverte, et lui seul demande combien.
  if (answers.inventory->to_album_slot != 0) {
    windows_.card_album->offered_slot = answers.inventory->to_album_slot;
  }
  if (answers.inventory->album_withdraw != 0) {
    windows_.card_album->withdraw_asked = answers.inventory->album_withdraw;
  }
  // L'ARMURERIE : ce que sa fenêtre demande, ce que le sac lui offre — « Vers
  // l'armurerie » — et ce qu'on lâche d'elle sur le sac. ⚠ À CHAQUE IMAGE :
  // c'est aussi là que ses lots s'enchaînent et que ses comptes rendus
  // s'éteignent.
  ArmoryDesk& armory = *pieces_.armory;
  // « SIGNALER UN BUG » ⚠ AVANT TOUT GESTE : le rapport décrit ce que la
  // fenêtre montrait, pas ce que les demandes de cette image en font.
  if (answers.armory->report_bug && windows_.armory_view != nullptr) {
    AskBugReport(windows_.bug_report, ArmoryBugReport(*windows_.armory, *windows_.armory_view));
  }
  if (answers.inventory->to_armory_slot != 0) {
    armory.Deposit(answers.inventory->to_armory_slot, link_, world_, now_ms);
  }
  // UNE LIGNE GROUPÉE LÂCHÉE SUR LE SAC demande combien, comme son « Prendre ».
  if (answers.inventory->armory_withdraw.has_value()) {
    const std::uint32_t piece_no = *answers.inventory->armory_withdraw;
    ro::ui::ArmoryWindowState& armory_state = *windows_.armory;
    const bool grouped =
        std::ranges::find(armory_state.group_drag, piece_no) != armory_state.group_drag.end() &&
        ro::ui::AskArmoryGroup(armory_state, true, armory_state.group_drag);
    if (!grouped) {
      armory.Withdraw(piece_no, link_, world_, now_ms);
    }
  }
  // CE QU'ON LÂCHE D'ELLE SUR L'ÉQUIPEMENT — la fiche ou la fenêtre
  // d'équipement, dont les gestes sont déjà versés dans ceux de la fiche : la
  // pièce sort, puis se porte.
  if (const ro::ui::CharacterWindowAction& sheet = *answers.character;
      sheet.armory_wear.has_value()) {
    const ArmoryWearAim aim{.aimed_at = sheet.wear_aimed.has_value()
                                            ? EquipLocationOf(*sheet.wear_aimed, sheet.wear_costume)
                                            : 0,
                            .alternate = sheet.alternate};
    armory.WithdrawAndWear(*sheet.armory_wear, aim, link_, world_, now_ms);
  }
  armory.Apply(answers.armory, windows_.armory, link_, world_, now_ms);
  armory.FollowCopy(windows_.armory);
  // Décrire une pièce : celle-là, telle qu'elle est — raffinement, cards,
  // options —, et non l'entrée du catalogue qui porte son nom.
  if (const ro::ui::ArmoryWindowAction& armory_asked = answers.armory;
      armory_asked.describe_id != 0) {
    const std::optional<ro::vfs::ItemLink> piece =
        armory_asked.hovered_piece.has_value() ? armory.PieceLink(*armory_asked.hovered_piece)
                                               : std::nullopt;
    FollowItemGesture(
        ro::ui::ChatLinkGesture::kDescribe,
        ItemGestureTarget{
            .item_id = armory_asked.describe_id,
            .from_holder =
                piece.has_value() ? ro::ui::ItemHolder::kChatLink : ro::ui::ItemHolder::kInventory,
            .link = piece.value_or(ro::vfs::ItemLink{.item_id = armory_asked.describe_id})},
        now_ms);
  }
  if (answers.armory->settings_asked) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kStorage);
  }
  // LES GESTES DE TOUT OBJET, depuis le menu d'une case : l'aiguillage de tout
  // lien d'objet. ⚠ L'OBJET SE RELIT À SA PLACE : relayé, il garde raffinement
  // et cartes ; décrit, il se décore de ce que son contenant en sait.
  const auto follow_held = [&](const ro::ui::HeldItemGesture& held,
                               const ro::sim::Inventory& holder, ro::ui::ItemHolder from) {
    if (held.gesture == ro::ui::ChatLinkGesture::kNothing) {
      return;
    }
    const ro::sim::InventoryItem* const item = holder.Find(held.slot);
    FollowItemGesture(
        held.gesture,
        ItemGestureTarget{.item_id = held.item_id,
                          .from_slot = held.slot,
                          .from_holder = from,
                          .link = item != nullptr ? ItemLinkOf(*item)
                                                  : ro::vfs::ItemLink{.item_id = held.item_id}},
        now_ms);
  };
  follow_held(answers.inventory->item_gesture, world_.inventory(), ro::ui::ItemHolder::kInventory);
  follow_held(answers.cart->item_gesture, world_.cart(), ro::ui::ItemHolder::kCart);
  follow_held(answers.storage->item_gesture, world_.storage(), ro::ui::ItemHolder::kStorage);
  if (asked.describe_id != 0) {
    ro::ui::OpenItemDescription(windows_.description, asked.describe_id, 0,
                                ro::ui::ItemHolder::kInventory);
  }
  if (asked.database_id != 0) {
    FollowDescriptionLink(
        ro::ui::DescriptionWindowAction{.followed = ro::vfs::ItemDatabaseUrl(asked.database_id)},
        now_ms);
  }
  if (asked.settings_asked) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kCardAlbum);
  }
}

void Game::ApplyContainerSwitches(const UiStage::Answers& answers, std::uint32_t now_ms) {
  // LA PUCE D'UNE BARRE DE TITRE : elle mène aux réglages de SA fenêtre.
  //
  // ⚠ UNE SEULE PAR IMAGE, et l'ordre ne décide de rien : le joueur n'a qu'une
  // souris, et deux fenêtres ne reçoivent pas deux clics dans la même image.
  if (answers.inventory->settings_asked) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kInventory);
  }
  // LE VERROU DE JET DU PIED. ⚠ L'ÉTAT DE LA FENÊTRE EST LA VALEUR COURANTE :
  // les réglages viennent d'y descendre à `Refresh`, et c'est donc elle qu'on
  // renverse.
  if (answers.inventory->toggle_drop_lock) {
    settings_->SetSwitch(GameOption::kInventoryDropLock, !windows_.inventory->drop_locked,
                         OptionsTargets(), now_ms);
  }
  if (answers.inventory->toggle_sell_lock) {
    settings_->SetSwitch(GameOption::kInventorySellLock, !windows_.inventory->sell_locked,
                         OptionsTargets(), now_ms);
  }
  if (answers.inventory->toggle_sort) {
    settings_->SetSwitch(GameOption::kInventorySort, !windows_.inventory->sorted, OptionsTargets(),
                         now_ms);
  }
  if (answers.cart->settings_asked) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kCart);
  }
  if (answers.storage->settings_asked) {
    GameSettings::OpenOptionsAt(windows_, OptionSection::kStorage);
  }
  if (answers.storage->toggle_group_alike) {
    settings_->SetSwitch(GameOption::kStorageGroupAlike, !windows_.storage->group_alike,
                         OptionsTargets(), now_ms);
  }
}

void Game::ApplyBankAnswers(const UiStage::Answers& answers, std::uint32_t now_ms) {
  // LE SAC DE ZENY DU PIED : la même bascule que le raccourci.
  if (answers.inventory->toggle_bank) {
    bank_.ToggleSession(link_, world_, now_ms);
  }
  // CE QUE LA BANQUE A DEMANDÉ, puis ce que le serveur a répondu.
  //
  // ⚠ LE VERDICT SE LIT À CHAQUE IMAGE, banque fermée comprise : un refus
  // arrive aussi sur une demande d'ouverture qui n'ouvre rien.
  bank_.Apply(answers.bank, windows_.bank, link_, world_);
  bank_.NoteVerdict(world_, now_ms);
}

}  // namespace moonclient
