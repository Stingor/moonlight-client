#include "items/storage_view.h"

#include <algorithm>
#include <cstdint>
#include <ranges>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/net/chat_target.h"
#include "ro/net/inventory.h"
#include "ro/net/storage_list.h"
#include "ro/net/storage_partitions.h"
#include "ro/sim/storage_facts.h"
#include "ro/sim/storage_shelf.h"
#include "ro/sim/world.h"

#include "game/skin_image_of.h"
#include "items/inventory_view.h"
#include "items/move_rooms.h"

namespace moonclient {
namespace {

// CE QUE LE SERVEUR A REFUSÉ, dit au joueur (`e_storage_partition_result`).
[[nodiscard]] std::string BenchRefusalText(std::uint8_t result) {
  switch (static_cast<ro::net::StoragePartitionResult>(result)) {
    case ro::net::StoragePartitionResult::kOk:
      return {};
    case ro::net::StoragePartitionResult::kClosed:
      return ro::core::Tr("Ouvrez le storage pour gérer ses partitions.");
    case ro::net::StoragePartitionResult::kNoSlot:
      return ro::core::Tr("Vous avez déjà le nombre maximal de partitions.");
    case ro::net::StoragePartitionResult::kNoSpace:
      return ro::core::Tr("Le vrac n'a pas assez de cases libres pour cette taille.");
    case ro::net::StoragePartitionResult::kBelowContent:
      return ro::core::Tr("Une partition ne peut pas être plus petite que ce qu'elle contient.");
    case ro::net::StoragePartitionResult::kUnknown:
      return ro::core::Tr("Cette partition n'existe plus.");
    case ro::net::StoragePartitionResult::kUnavailable:
      return ro::core::Tr(
          "Les partitions sont indisponibles pour le moment : réessayez plus tard.");
    case ro::net::StoragePartitionResult::kBusy:
      return ro::core::Tr("Trop d'opérations à la suite : attendez un instant.");
    case ro::net::StoragePartitionResult::kInvalid:
      break;
  }
  return ro::core::Tr("Le serveur a refusé cette opération.");
}

// ⚠ PAS TRADUITE, ET SURTOUT PAS. C'est une commande que le SERVEUR lit, pas un
// texte que le joueur relit : la traduire la rendrait inconnue de lui.
constexpr const char* kOpenStorageCommand = "@storage";

// LE COFFRE QU'UNE BASCULE OUVRE : le PRINCIPAL quand le personnage y a droit,
// le premier de sa liste sinon.
//
// ⚠ LE PRINCIPAL N'EST PAS TOUJOURS LÀ. La liste est filtrée par les droits, et
// un compte à qui « @storage » est refusé peut n'avoir que des coffres
// alternatifs. Demander zéro d'office ne ferait alors rien du tout — le serveur
// ignore un numéro auquel on n'a pas droit, en silence.
[[nodiscard]] std::uint8_t MainShelfOf(const ro::sim::World& world) {
  for (const ro::sim::StorageShelf& shelf : world.storage_shelves()) {
    if (shelf.id == ro::sim::kMainStorageId) {
      return ro::sim::kMainStorageId;
    }
  }
  return world.storage_shelves().front().id;
}

}  // namespace

StorageView::StorageView(const ro::vfs::ItemTable* items, const ro::vfs::ItemWords* words,
                         ro::render::ItemIcons* icons)
    : items_(items), words_(words), icons_(icons) {}

void StorageView::Refresh(const ro::sim::World& world, ro::ui::ItemTab tab, std::string_view filter,
                          const StorageFavorites* favorites, int sub_category,
                          const StorageTabNames* tab_names) {
  // 🔴 QUAND LE SERVEUR GARDE LES FAVORIS PAR PILE (lot 5, F1), L'ÉTOILE EST LA
  // SIENNE : `FavoriteOf` lit alors le drapeau de la liste. La liste locale ne
  // sert plus que de reprise, une fois.
  // ⚠ SAUF AU COFFRE DE GUILDE (R5) : le serveur n'y garde aucun favori, et la
  // liste locale y sert toujours.
  favorites_ = world.session().storage_favorites_served && !IsGuildStorage(world.storage())
                   ? nullptr
                   : favorites;
  NoteFavorites(world, tab);
  // 🔴 LES ONGLETS SONT LES PARTITIONS DU COFFRE quand le serveur les sert et
  // n'annonce plus que lui : les coffres alternatifs l'ont rejoint (lot 8), et
  // leurs numéros sont devenus ceux des partitions. Le coffre de guilde n'en a
  // pas : il garde la vue entière.
  // ⚠ ET QUAND IL A DIT SES DÉFINITIONS (R5) : sans elles, il n'y aurait que
  // l'onglet du vrac, et les items marqués ailleurs seraient introuvables.
  partition_shelves_ = world.session().storage_partition_max > 0 &&
                       world.storage().partition_defs_known() &&
                       world.storage_shelves().size() <= 1 && !IsGuildStorage(world.storage());
  // L'ONGLET DES FAVORIS ET UN FILTRE GARDÉ voient tout le coffre : voir
  // `ShownStoragePartition`.
  const int shown_partition = ShownStoragePartition(partition_shelves_, tab, filter_kept_, filter,
                                                    world.storage().active_partition());
  partition_column_ = partition_shelves_ && shown_partition == kEveryPartition;
  // ⚠ TOUT CE QUI ENTRE DANS UNE CASE est nommé ici : la porte ne refait les
  // cases que si l'une de ces entrées a bougé.
  const StorageCellsInputs inputs{
      .storage_revision = world.storage().revision(),
      .tab = tab,
      .filter = filter,
      .sub_category = sub_category,
      .favorites = favorites_ == nullptr ? nullptr : &favorites_->ids(),
      .facts_generation = world.storage_facts().generation(),
      .icons_generation = icons_ == nullptr ? 0 : icons_->generation(),
      .creators_revision = creators_.revision(),
      .language_serial = ro::core::LanguageSerial(),
      .server_db_known = server_db_ != nullptr && server_db_->known(),
      .partition = shown_partition,
      .group_alike = group_alike_,
      // ⚠ SEULEMENT QUAND ELLE SERT : sans regroupement, un sac qui bouge ne
      // refait pas le coffre.
      .bag_free_cells = group_alike_ ? FreeCellsOf(world.inventory()) : -1,
      .cart_free_cells = group_alike_ ? FreeCellsOf(world.cart()) : -1,
  };
  if (cells_cache_.NeedsRebuild(inputs)) {
    ComposeCells(world, tab, filter, sub_category, shown_partition);
  } else {
    for (const std::uint32_t creator : creators_pending_) {
      creators_.Want(creator);
    }
  }

  pet_egg_tab_icon_ =
      icons_ == nullptr ? ro::ui::SkinImage{} : SizedSkinImageOf(icons_->Get(kPetEggTabIconItemId));
  pet_egg_tab_icon_idle_ = icons_ == nullptr
                               ? ro::ui::SkinImage{}
                               : SizedSkinImageOf(icons_->GetGreyed(kPetEggTabIconItemId));
  const bool quest_icon_wanted = quest_tab_ && icons_ != nullptr;
  quest_tab_icon_ =
      quest_icon_wanted ? SizedSkinImageOf(icons_->Get(kQuestTabIconItemId)) : ro::ui::SkinImage{};
  quest_tab_icon_idle_ = quest_icon_wanted
                             ? SizedSkinImageOf(icons_->GetGreyed(kQuestTabIconItemId))
                             : ro::ui::SkinImage{};

  // ⚠ DES VUES SUR LE MONDE, refaites à chaque image : la liste du monde change
  // à chaque ouverture, et une vue gardée d'une image à l'autre pendrait.
  shelves_.clear();
  bench_rows_.clear();
  if (partition_shelves_) {
    ShelvePartitions(world, tab_names);
    return;
  }
  open_shelf_ = world.open_storage_id();
  shelves_.reserve(world.storage_shelves().size());
  for (const ro::sim::StorageShelf& shelf : world.storage_shelves()) {
    // ⚠ LE NOM DU JOUEUR L'EMPORTE, et un nom vide rend celui du serveur : c'est
    // ainsi qu'on annule un renommage, sans bouton de plus.
    const StorageTabName* const told = tab_names == nullptr ? nullptr : tab_names->Of(shelf.id);
    // ⚠ LES DEUX NOMS PARTENT : l'onglet écrit celui du JOUEUR — ou le numéro —,
    // l'infobulle celui du SERVEUR. Un seul champ aurait obligé la fenêtre à
    // choisir, et elle ne peut pas : « Storage Alt 3 » ne tient pas dans un
    // cadre de la taille d'une icône.
    ro::ui::StorageShelfView view{
        .id = shelf.id,
        .name = shelf.name,
        .own_name = told != nullptr ? std::string_view(told->name) : std::string_view()};
    // ⚠ L'IDENTIFIANT PART MÊME QUAND L'ICÔNE MANQUE : le menu distingue « rien
    // n'a été demandé » de « demandé, mais l'installation ne l'a pas », et les
    // deux silences ne se disent pas du même mot.
    if (told != nullptr) {
      view.icon_item_id = told->icon_item_id;
      view.own_look = told->look;
    }
    if (told != nullptr && told->icon_item_id != 0 && icons_ != nullptr) {
      const ro::render::IconTexture& icon = icons_->Get(told->icon_item_id);
      view.icon = SizedSkinImageOf(icon);
    }
    shelves_.push_back(view);
  }
}

void StorageView::NoteFavorites(const ro::sim::World& world, ro::ui::ItemTab tab) {
  const ro::sim::Inventory& storage = world.storage();
  int piles = 0;
  served_favorite_ids_.clear();
  for (const ro::sim::InventoryItem& item : storage.items()) {
    const bool favorite = favorites_ == nullptr ? item.favorite : favorites_->Has(item.item_id);
    if (favorite) {
      ++piles;
      served_favorite_ids_.insert(item.item_id);
    }
  }
  // ⚠ UNE LISTE QUI ARRIVE N'EST PAS UN AJOUT : le compte repart d'elle. Seul
  // un coffre ouvert et rempli compare d'une image à l'autre.
  if (!world.storage_open() || storage.filling()) {
    favorite_watch_armed_ = false;
  } else if (!favorite_watch_armed_) {
    favorite_watch_armed_ = true;
  } else if (piles > favorite_piles_seen_) {
    favorite_badge_ = true;
  }
  favorite_piles_seen_ = piles;
  if (tab == ro::ui::ItemTab::kFavorite || !world.storage_open()) {
    favorite_badge_ = false;
  }
}

void StorageView::ShelvePartitions(const ro::sim::World& world, const StorageTabNames* tab_names) {
  const ro::sim::Inventory& storage = world.storage();
  open_shelf_ = storage.active_partition();

  // LE BANC : le raw, qui prend le reste du coffre, puis chaque partition à sa
  // taille. ⚠ LES NOMS SONT DES VUES SUR LE MONDE, qui ne bougent pas de l'image.
  bench_rows_.clear();
  if (storage.partition_defs_known()) {
    bench_rows_.push_back(ro::ui::StoragePartitionRow{
        .id = 0, .used = storage.PartitionUsed(0), .size = storage.PartitionCapacity(0)});
    for (const ro::sim::StoragePartitionDef& def : storage.partition_defs()) {
      bench_rows_.push_back(ro::ui::StoragePartitionRow{.id = def.id,
                                                        .name = def.name,
                                                        .used = storage.PartitionUsed(def.id),
                                                        .size = def.size,
                                                        .icon_item_id = def.icon_item_id});
    }
  }
  // LE VERDICT DE LA DERNIÈRE OPÉRATION, une fois par réponse.
  if (storage.partition_answers() != bench_answers_seen_) {
    bench_answers_seen_ = storage.partition_answers();
    bench_refusal_ = BenchRefusalText(storage.partition_result());
  }
  // 🔴 LE RAW, PUIS LES PARTITIONS QUE LE JOUEUR A CRÉÉES, dans l'ordre qu'il
  // leur a donné (lot 5 ter). Le serveur les définit — nom, icône, taille — et
  // le joueur les gère dans le banc ; aucune n'apparaît d'office.
  //
  // ⚠ LES NOMS SE REFONT ICI, et avant les vues : une vue sur une chaîne d'un
  // tableau qui grandit pendrait.
  partition_names_.clear();
  partition_names_.reserve(storage.partition_defs().size() + 1);
  // 🔴 L'ONGLET ÉCRIT LE NUMÉRO, et le nom va dans l'infobulle : un cadre
  // d'onglet fait la taille d'une icône, et un nom de partition n'y tient pas.
  // Une icône choisie, elle, prend toute la place.
  const StorageTabName* const raw = tab_names == nullptr ? nullptr : tab_names->Of(0);
  partition_names_.emplace_back(raw != nullptr && !raw->name.empty()
                                    ? std::string(raw->name)
                                    : std::string(ro::core::Tr("Vrac")));
  for (const ro::sim::StoragePartitionDef& def : storage.partition_defs()) {
    partition_names_.push_back(!def.name.empty() ? def.name
                                                 : std::string(ro::core::Tr("Partition")) + " " +
                                                       std::to_string(static_cast<int>(def.id)));
  }
  shelves_.reserve(partition_names_.size());

  // Le raw n'a pas de définition : son nom et son icône restent au joueur, ici.
  ro::ui::StorageShelfView raw_view{.id = 0, .name = partition_names_[0]};
  if (raw != nullptr) {
    raw_view.icon_item_id = raw->icon_item_id;
    raw_view.own_look = raw->look;
    if (raw->icon_item_id != 0 && icons_ != nullptr) {
      raw_view.icon = SizedSkinImageOf(icons_->Get(raw->icon_item_id));
    }
  }
  shelves_.push_back(raw_view);

  std::size_t rank = 1;
  for (const ro::sim::StoragePartitionDef& def : storage.partition_defs()) {
    // ⚠ GARDÉE PAR LE SERVEUR : le menu de l'onglet part de son nom, et n'envoie
    // qu'à la fin de la saisie, pas à chaque touche (R5).
    ro::ui::StorageShelfView view{.id = def.id,
                                  .name = partition_names_[rank++],
                                  .icon_item_id = def.icon_item_id,
                                  .server_held = true,
                                  .held_name = def.name};
    if (def.icon_item_id != 0 && icons_ != nullptr) {
      view.icon = SizedSkinImageOf(icons_->Get(def.icon_item_id));
    }
    // ⚠ SON ALLURE EST AU CLIENT, même quand son nom et son icône sont au
    // serveur : elle se lit ici, sous son numéro.
    if (const StorageTabName* const told = tab_names == nullptr ? nullptr : tab_names->Of(def.id);
        told != nullptr) {
      view.own_look = told->look;
    }
    shelves_.push_back(view);
  }
}

void StorageView::ComposeCells(const ro::sim::World& world, ro::ui::ItemTab tab,
                               std::string_view filter, int sub_category, int partition) {
  const ro::sim::Inventory& storage = world.storage();
  // 🔴 SES FAVORIS SONT À NOUS. Le serveur n'en marque aucun dans un coffre —
  // sa structure n'a pas le champ —, alors qu'il retient ceux du sac. Sans cette
  // liste-ci, l'onglet ne pourrait rien montrer et le drapeau venu du fil
  // ferait disparaître des objets vers un onglet vide.
  creators_pending_.clear();
  // 🔴 LES OBJETS DE QUÊTE N'ENTRENT PLUS AU COFFRE, mais ceux qu'on y a déposés
  // avant y restent. L'onglet « Quête » les regroupe tant qu'il en reste un, et
  // c'est la base du serveur qui les reconnaît : le coffre n'a pas de sac de
  // quête où leur place le dirait.
  quest_tab_ = std::ranges::any_of(storage.items(), [&](const ro::sim::InventoryItem& item) {
    return ro::vfs::IsQuestItem(server_db_, item.item_id);
  });
  BuildItemCells(storage,
                 ItemCellsAsk{.tab = tab,
                              .filter = filter,
                              .favorites_tab = true,
                              .fine_tabs = true,
                              .quest_tab = quest_tab_,
                              .quest_marks = quest_tab_ ? server_db_ : nullptr,
                              .client_favorites = favorites_,
                              .storage_facts = &world.storage_facts(),
                              .creators = creators_,
                              .creators_pending = &creators_pending_},
                 items_, words_, icons_, names_, cells_);
  // La place du sac et de la charrette, qui borne ce qu'on y retire.
  NoteMoveRooms(cells_, storage, world);

  // LA PARTITION DE CHAQUE CASE, que la colonne écrit quand la table en montre
  // plusieurs.
  for (ro::ui::InventoryCellView& cell : cells_) {
    const ro::sim::InventoryItem* const item = storage.Find(cell.client_slot);
    cell.partition = item == nullptr ? 0 : item->partition;
  }
  // LA PARTITION MONTRÉE : seules ses cases restent. ⚠ COMME POUR LES SOUS-TYPES,
  // LES NOMS NE BOUGENT PAS — chaque case garde sa vue sur `names_`.
  if (partition >= 0) {
    const auto elsewhere = [&](const ro::ui::InventoryCellView& cell) {
      const ro::sim::InventoryItem* const item = storage.Find(cell.client_slot);
      return item == nullptr || item->partition != partition;
    };
    const auto removed = std::ranges::remove_if(cells_, elsewhere);
    cells_.erase(removed.begin(), removed.end());
  }

  // LES OBJETS IDENTIQUES EN UNE LIGNE, quand le joueur le demande. ⚠ APRÈS LA
  // PLACE DES DESTINATIONS, que la ligne regroupée borne à ses cases libres.
  if (group_alike_) {
    alike_.Fold(cells_, storage,
                AlikeRooms{.bag_free_cells = FreeCellsOf(world.inventory()),
                           .cart_free_cells = FreeCellsOf(world.cart())});
  } else {
    alike_.Clear();
  }

  // ── LES SOUS-TYPES, PUIS LE FILTRE QU'ILS OFFRENT ──────────────────────────
  //
  // 🔴 LA LISTE SE BÂTIT AVANT LE FILTRAGE, jamais après : bâtie sur les lignes
  // déjà filtrées, elle ne porterait plus que le sous-type choisi — et le
  // joueur ne pourrait plus en changer sans repasser par « Tous ».
  //
  // ⚠ ELLE NE PORTE QUE CE QUI EST PRÉSENT, et elle vient des faits du SERVEUR :
  // tant qu'il n'a rien dit, elle reste vide et le combo ne paraît pas.
  const SubCategoryKind kind = SubCategoryKindOf(tab);
  sub_views_.clear();
  if (kind != SubCategoryKind::kNone) {
    for (const ro::ui::InventoryCellView& cell : cells_) {
      const SubCategory sub = SubCategoryOf(kind, world.storage_facts().Of(cell.item_id));
      if (!sub.told()) {
        continue;
      }
      const auto place =
          std::ranges::lower_bound(sub_views_, sub.key, {}, &ro::ui::StorageSubCategoryView::key);
      if (place != sub_views_.end() && place->key == sub.key) {
        continue;
      }
      sub_views_.insert(place, ro::ui::StorageSubCategoryView{.key = sub.key, .label = sub.label});
    }
  }
  if (kind != SubCategoryKind::kNone && sub_category != ro::ui::kAnySubCategory) {
    const auto elsewhere = [&](const ro::ui::InventoryCellView& cell) {
      return SubCategoryOf(kind, world.storage_facts().Of(cell.item_id)).key != sub_category;
    };
    // ⚠ LES NOMS NE BOUGENT PAS : chaque case garde une vue sur `names_`, que ce
    // retrait NE TOUCHE PAS. Retirer aussi les noms apparierait chaque case au
    // nom de sa voisine.
    const auto removed = std::ranges::remove_if(cells_, elsewhere);
    cells_.erase(removed.begin(), removed.end());
  }

  // CE QUE CHAQUE PILE SE REVEND, et ce que tout ce qui se voit vaut.
  //
  // 🔴 LE SERVEUR EST SEUL À LE SAVOIR — `value_sell` vit dans sa base, et la
  // table de l'installation n'en porte rien. Sa table arrive APRÈS la liste du
  // coffre : une image durant, les prix manquent, et la fenêtre doit le dire
  // plutôt qu'écrire zéro.
  //
  // ⚠ LE TOTAL SUIT L'ONGLET ET LE FILTRE : il additionne ce qui SE VOIT. Un
  // total qui compterait tout le coffre répondrait à une question que personne
  // n'a posée devant une liste filtrée.
  std::int64_t shown_value = 0;
  for (ro::ui::InventoryCellView& cell : cells_) {
    const ro::sim::StorageItemFacts* const facts = world.storage_facts().Of(cell.item_id);
    cell.value = facts == nullptr ? 0 : static_cast<std::int64_t>(facts->sell_price) * cell.amount;
    shown_value += cell.value;
  }

  name_ = storage.name();
  // 🔴 AVEC LES PARTITIONS, LE PIED DIT CELLE QUI EST AFFICHÉE : ce qu'elle porte
  // sur son quota (le raw : le reste du coffre). Le coffre entier ne dirait pas
  // si un dépôt y tient encore.
  const bool partitioned = partition >= 0 && storage.partition_defs_known();
  const auto shown = static_cast<std::uint8_t>(std::max(partition, 0));
  tally_ = ro::ui::StorageTally{
      .item_count = partitioned ? storage.PartitionUsed(shown) : static_cast<int>(storage.size()),
      .capacity = partitioned ? storage.PartitionCapacity(shown) : storage.capacity(),
      // ⚠ CE QUE L'ONGLET ET LE FILTRE LAISSENT VOIR, qui n'est pas le compte du
      // coffre : un coffre plein dont l'onglet ne rend rien se lit autrement
      // qu'un coffre vide.
      .shown_count = static_cast<int>(cells_.size()),
      .shown_value = shown_value,
      // ⚠ « LE SERVEUR A-T-IL PARLÉ ? » et non « le total est-il non nul » : un
      // coffre qui ne contiendrait que des objets sans valeur vaut zéro, et
      // c'est une réponse.
      .value_known = !world.storage_facts().empty(),
  };
}

void StorageView::Apply(const ro::ui::StorageWindowAction& asked, ro::net::Connection& link,
                        const ro::sim::World& world) {
  // ⚠ LA FERMETURE NE PARLE D'AUCUNE CASE : elle part telle quelle, et c'est le
  // serveur qui refermera — la fenêtre ne disparaît qu'à sa réponse.
  if (asked.verb == ro::ui::StorageVerb::kClose) {
    const ro::core::Result<void> sent = ro::net::RequestCloseStorage(link);
    if (!sent) {
      ro::core::LogWarning("coffre : fermeture non émise — {}", ro::core::Describe(sent.error()));
    }
    return;
  }
  // ⚠ CHANGER DE COFFRE N'EST PAS UN VERBE D'OBJET, et c'est pourquoi il se lit
  // AVANT la garde de case : il ne désigne rien de ce que la fenêtre montre.
  if (asked.chose_shelf >= 0) {
    // 🔴 UN ONGLET-PARTITION N'OUVRE RIEN : il dit au serveur où iront les dépôts,
    // et la table ne montre plus que ses cases.
    const auto shelf = static_cast<std::uint8_t>(asked.chose_shelf);
    const ro::core::Result<void> sent = partition_shelves_
                                            ? ro::net::RequestStoragePartition(link, shelf)
                                            : ro::net::RequestOpenStorage(link, shelf);
    if (!sent) {
      ro::core::LogWarning("coffre : ouverture non émise — {}", ro::core::Describe(sent.error()));
    }
    return;
  }
  // RANGER UNE CASE DANS UNE PARTITION : rien ne bouge dans le coffre, seule la
  // marque change. ⚠ SEULEMENT QUAND LES ONGLETS EN SONT : sinon le serveur ne
  // connaît pas la trame.
  if (asked.partition_to >= 0 && asked.partition_slot != 0) {
    if (!partition_shelves_ || world.storage().Find(asked.partition_slot) == nullptr) {
      return;
    }
    // Une ligne regroupée part entière, case par case.
    const std::span<const std::uint16_t> alike = alike_.SlotsOf(asked.partition_slot);
    const std::span<const std::uint16_t> slots =
        alike.empty() ? std::span<const std::uint16_t>(&asked.partition_slot, 1) : alike;
    for (const std::uint16_t slot : slots) {
      if (world.storage().Find(slot) == nullptr) {
        continue;
      }
      const ro::core::Result<void> sent = ro::net::RequestMoveToStoragePartition(
          link, slot, static_cast<std::uint8_t>(asked.partition_to));
      if (!sent) {
        ro::core::LogWarning("coffre : rangement non émis — {}", ro::core::Describe(sent.error()));
        return;
      }
    }
    return;
  }
  if (asked.verb == ro::ui::StorageVerb::kNothing || asked.slot == 0) {
    return;
  }
  // 🔴 LA PLACE SE REVÉRIFIE, on ne se fie pas au clic. Une invite de quantité
  // laisse tout le temps au coffre de se vider autrement — ou de se fermer.
  const ro::sim::InventoryItem* item = world.storage().Find(asked.slot);
  if (item == nullptr) {
    return;
  }
  // UNE LIGNE REGROUPÉE : un exemplaire par case, les premières d'abord.
  if (const std::span<const std::uint16_t> alike = alike_.SlotsOf(asked.slot); !alike.empty()) {
    int left = std::clamp(asked.amount, 1, static_cast<int>(alike.size()));
    for (const std::uint16_t slot : alike) {
      if (left == 0) {
        break;
      }
      const ro::sim::InventoryItem* const copy = world.storage().Find(slot);
      if (copy == nullptr) {
        continue;
      }
      const ro::core::Result<void> sent =
          asked.verb == ro::ui::StorageVerb::kToCart
              ? ro::net::RequestStorageToCart(link, copy->client_slot, copy->amount)
              : ro::net::RequestStorageToInventory(link, copy->client_slot, copy->amount);
      if (!sent) {
        ro::core::LogWarning("coffre : demande non émise — {}", ro::core::Describe(sent.error()));
        return;
      }
      --left;
    }
    return;
  }
  const int amount = std::clamp(asked.amount, 1, static_cast<int>(item->amount));
  // ⚠ LA CASE EST CELLE DU COFFRE, et le serveur ne lui retranche qu'un là où il
  // en retranche deux à celle du sac. C'est le contenant d'où l'objet PART qui
  // la donne.
  const ro::core::Result<void> sent =
      asked.verb == ro::ui::StorageVerb::kToCart
          ? ro::net::RequestStorageToCart(link, item->client_slot, amount)
          : ro::net::RequestStorageToInventory(link, item->client_slot, amount);
  if (!sent) {
    ro::core::LogWarning("coffre : demande non émise — {}", ro::core::Describe(sent.error()));
  }
}

void StorageView::ToggleSession(ro::net::Connection& link, const ro::sim::World& world) {
  // ⚠ RIEN N'EST SUPPOSÉ D'AVANCE. Le serveur peut refuser l'ouverture — droits
  // du compte, échange en cours, coffre de guilde déjà ouvert — et son refus
  // arrive dans la conversation, comme pour la commande tapée à la main. La
  // fenêtre ne s'ouvre qu'à sa liste.
  // ⚠ ET LE PAQUET DÈS QUE LE SERVEUR A DIT SES COFFRES : il BASCULE, là où la
  // commande referme quand un coffre est déjà ouvert. La commande reste le
  // repli — un serveur sans l'extension, ou une liste qui n'est pas arrivée.
  const ro::core::Result<void> sent =
      world.storage_open() ? ro::net::RequestCloseStorage(link)
      : !world.storage_shelves().empty()
          ? ro::net::RequestOpenStorage(link, MainShelfOf(world))
          : ro::net::SendServerCommand(link, world.player_name(), kOpenStorageCommand);
  if (!sent) {
    ro::core::LogWarning("coffre : bascule non émise — {}", ro::core::Describe(sent.error()));
  }
}

}  // namespace moonclient
