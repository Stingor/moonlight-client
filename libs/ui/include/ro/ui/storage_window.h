#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/chat_link.h"
#include "ro/ui/inventory_window.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// LE COFFRE : LA TROISIÈME SŒUR, ET CELLE QUI NE LEUR RESSEMBLE PAS.
//
// 🔴 CE N'EST PAS UNE GRILLE. Le sac et la charrette montrent des cases ; le
// coffre montre une TABLE À COLONNES — case, objet, identifiant, emplacements,
// quantité —, qu'on trie et dont on range les colonnes. Ce dessin a sa raison :
// on ne fouille pas un coffre comme on fouille un sac. Un sac se reconnaît
// d'un coup d'œil sur des icônes qu'on y a mises soi-même ; un coffre porte
// six cents lignes qu'on a oubliées, et ce qu'on y cherche se trie.
//
// Ses onglets sont donc COUCHÉS et non debout : sa largeur est déjà disputée par
// les colonnes, et une bande à gauche la lui prendrait deux fois.
//
// ⚠ ET IL EST UNE SESSION DU SERVEUR. La fenêtre ne s'ouvre pas au clavier : un
// PNJ ou une compétence l'ouvre, et la refermer se DIT au serveur — tant qu'il
// croit le coffre ouvert, il refuse en silence les échanges entre le sac et la
// charrette.

// La taille d'ouverture, qui est aussi le PLANCHER : sous cela les colonnes
// s'écrasent, la rangée d'onglets se coupe et le pied passe sous la table.
inline constexpr float kStorageFirstWidthPixels = 320.0F;
inline constexpr float kStorageFirstHeightPixels = 420.0F;

// Les colonnes, par ordre de DÉCLARATION, et cet ordre est figé.
//
// ⚠ L'ORDRE D'AFFICHAGE APPARTIENT AU JOUEUR : les en-têtes se glissent. Ces
// rangs restent donc les seuls repères stables — ils disent quelle colonne
// remplir et sur laquelle trier, où qu'elle soit rendue.
enum class StorageColumn : int {
  kSlot,
  kItem,
  kItemId,
  kCardSlots,
  kAmount,
  // CE QUE LA PILE SE REVEND.
  kValue,
  // LA PARTITION OÙ LA PILE EST RANGÉE. Elle ne paraît que quand la table montre
  // plusieurs partitions à la fois : voir `StorageWindowView::partition_column`.
  //
  // ⚠ UNE COLONNE NEUVE VA EN DERNIER, et l'ordre de déclaration est figé :
  // l'insérer au milieu décalerait les rangs que le tri et le remplissage
  // nomment, et chaque colonne écrirait dans celle de sa voisine.
  kPartition,
};

// ⚠ IL SE DÉDUIT DU DERNIER ÉNUMÉRATEUR, et il faut le RELIRE en ajoutant une
// colonne : la table en déclare autant qu'il annonce, et une de plus fait tomber
// ImGui sur une assertion — « TableSetupColumn(): called too many times! ».
inline constexpr int kStorageColumnCount = static_cast<int>(StorageColumn::kPartition) + 1;

// Ce que le pied annonce.
struct StorageTally {
  int item_count = 0;
  // Ce que le coffre peut porter. Le serveur l'annonce à part de son contenu.
  int capacity = 0;
  // Combien de lignes l'onglet et le filtre laissent voir. ⚠ CE N'EST PAS
  // `item_count` : le pied montre les deux, parce qu'un coffre plein dont
  // l'onglet ne rend rien se lit autrement qu'un coffre vide.
  int shown_count = 0;
  // CE QUE LE COFFRE VAUT, revendu à un PNJ — la somme des lignes AFFICHÉES.
  //
  // ⚠ CELLES QUI SE VOIENT, et non tout le coffre : le total suit donc l'onglet
  // et le filtre. Un total qui ignorerait le filtre répondrait à une question
  // que personne n'a posée.
  std::int64_t shown_value = 0;
  // ⚠ LE SERVEUR A-T-IL PARLÉ ? Sans lui, un total de zéro se lirait « ce coffre
  // ne vaut rien » au lieu de « je ne sais pas ».
  bool value_known = false;
};

// « TOUS LES SOUS-TYPES ». ⚠ CE N'EST PAS ZÉRO : zéro EST une clé de
// sous-type — le premier emplacement du mannequin.
inline constexpr int kAnySubCategory = -1;

// UN COFFRE QU'ON PEUT OUVRIR, tel que la rangée le propose.
//
// ⚠ `ui` NE SAIT PAS CE QU'EST UN COFFRE ALTERNATIF. Elle reçoit un numéro et
// un nom, comme elle reçoit un libellé et une teinte pour un mode d'envoi ;
// c'est `app` qui traduit ce que le monde porte, et le numéro ne lui sert qu'à
// le lui rendre.
// CE QU'UN ONGLET DE COFFRE RÈGLE POUR LUI SEUL : ses deux teintes et sa taille,
// au clic droit. Un champ absent suit le réglage commun de la page « Storage » :
// c'est lui le défaut, et le changer change tous les onglets qui ne l'ont pas
// remplacé. ⚠ ENTIÈREMENT CLIENT, même sur une partition du serveur.
struct StorageShelfOwnLook {
  std::optional<ImU32> open_tint;
  std::optional<ImU32> shut_tint;
  std::optional<int> size_percent;

  [[nodiscard]] bool any() const noexcept {
    return open_tint.has_value() || shut_tint.has_value() || size_percent.has_value();
  }
  [[nodiscard]] bool operator==(const StorageShelfOwnLook&) const = default;
};

struct StorageShelfView {
  std::uint8_t id = 0;
  // LE NOM DU SERVEUR — « Storage Alt 3 ». ⚠ IL RESTE, même quand le joueur en
  // a donné un autre : c'est lui que l'infobulle montre, et c'est la seule chose
  // qui dise de QUEL coffre du serveur il s'agit.
  std::string_view name;
  // LE NOM QUE LE JOUEUR A DONNÉ, vide s'il n'en a pas donné.
  //
  // 🔴 L'ONGLET ÉCRIT CELUI-CI, OU LE NUMÉRO — jamais le nom du serveur. Un
  // cadre d'onglet fait la taille d'une icône : « Storage Alt 3 » n'y tiendrait
  // pas, et le rogner donnerait « Sto… » sur tous les coffres. C'est le dessin
  // du client.
  std::string_view own_name;
  // L'ICÔNE D'UN OBJET, choisie par le joueur — vide quand il n'en a pas choisi.
  //
  // 🔴 LE SERVEUR NOMME SES COFFRES « Storage Alt 3 », ET CELA NE DIT RIEN. Le
  // joueur, lui, sait que c'est son coffre à consommables : il le nomme, ou il
  // le reconnaît à une potion rouge. C'est entièrement CLIENT — aucun paquet.
  SkinImage icon;
  // L'IDENTIFIANT DE CET OBJET, zéro quand aucune icône n'a été demandée.
  //
  // ⚠ IL NE SE DÉDUIT PAS DE `icon` : une icône DEMANDÉE que l'installation n'a
  // pas rend une image vide, et le menu doit pouvoir dire « introuvable pour cet
  // id » plutôt que « glissez-y un objet ». Deux silences différents.
  std::uint32_t icon_item_id = 0;
  // UNE PARTITION, GARDÉE PAR LE SERVEUR (lot 5 ter) : chaque envoi y est une
  // écriture en base. Le menu part alors de `held_name`, son nom au serveur, et
  // n'envoie qu'à la fin de la saisie (R5).
  bool server_held = false;
  std::string_view held_name;
  // CE QUE LE JOUEUR A RÉGLÉ POUR CET ONGLET SEUL ; le reste suit le commun.
  StorageShelfOwnLook own_look;
};

// UNE ENTRÉE DU COMBO DES SOUS-TYPES.
//
// ⚠ `ui` NE SAIT PAS CE QU'EST UN TYPE D'ARME. Elle reçoit une clé et un libellé
// — comme pour un coffre —, et la clé ne lui sert qu'à rendre le choix. C'est
// `app` qui sait ce qu'elle désigne, et qui filtre.
struct StorageSubCategoryView {
  int key = -1;
  std::string_view label;
};

// UNE LIGNE DU BANC — le gestionnaire de partitions : une partition, ou le raw
// (id 0), avec ce qu'elle porte et ce qu'elle peut porter.
//
// ⚠ `ui` NE SAIT PAS CE QU'EST UN QUOTA : elle reçoit deux nombres et un nom,
// et rend des gestes. C'est le serveur qui décide.
struct StoragePartitionRow {
  std::uint8_t id = 0;
  std::string_view name;
  int used = 0;
  int size = 0;
  std::uint32_t icon_item_id = 0;
};

// « Aucun coffre ouvert », le même que celui du serveur. ⚠ CE N'EST PAS ZÉRO :
// zéro EST un coffre, le principal.
inline constexpr std::uint8_t kNoShelfOpen = 0xFF;

// CE QUE LA FENÊTRE SAIT DU MONDE ET DE SES SŒURS, posé par l'appelant à chaque
// image. ⚠ ELLE NE L'ÉCRIT JAMAIS, et c'est pour cela qu'il vit hors de son
// état : `ui` ne possède aucun état de jeu.
struct StorageWindowView {
  // LE NOM QUE LE SERVEUR A DONNÉ au coffre ouvert, posé par l'appelant.
  //
  // ⚠ C'EST LA SEULE CHOSE QUI SÉPARE le coffre personnel de celui de la
  // guilde : le serveur les annonce tous deux sous le même numéro de contenant.
  // Vide tant qu'il n'a rien dit, et le titre retombe alors sur « Storage ».
  std::string_view name;
  // LES COFFRES QU'ON PEUT OUVRIR, et lequel l'est — posés par l'appelant.
  //
  // ⚠ DES VUES, et elles ne valent que pour l'image : la liste vit dans le
  // monde. Vides tant que le serveur n'a rien dit — la rangée ne paraît alors
  // pas, et la fenêtre est celle d'avant.
  //
  // ⚠ ET LA RANGÉE NE PARAÎT PAS NON PLUS POUR UN SEUL COFFRE : un onglet
  // unique n'offre aucun choix et prend une ligne à la table.
  std::span<const StorageShelfView> shelves;
  std::uint8_t open_shelf = kNoShelfOpen;
  // LES ONGLETS SONT-ILS DES PARTITIONS DU COFFRE ? Alors un objet DU COFFRE
  // lâché sur un onglet s'y range (`partition_to`), au lieu de lui prêter son
  // icône ; un objet venu d'ailleurs la lui prête toujours.
  bool partition_shelves = false;
  // LA TABLE MONTRE-T-ELLE PLUSIEURS PARTITIONS ? — l'onglet des favoris, ou un
  // filtre gardé qui cherche dans tout le coffre. La colonne de la partition
  // paraît alors, et chaque ligne y écrit le nom de l'onglet où elle est rangée.
  //
  // ⚠ CE N'EST PAS UN RÉGLAGE : sur une seule partition, la colonne répéterait
  // partout le nom de l'onglet ouvert.
  bool partition_column = false;
  // LES SOUS-TYPES PRÉSENTS, sous l'onglet — voir `sub_category`. ⚠ DES VUES,
  // qui ne valent que pour l'image, comme celles des coffres.
  std::span<const StorageSubCategoryView> sub_categories;
  // L'ICÔNE DE L'ONGLET DES ŒUFS, posée par l'appelant. Vide, l'onglet écrit son
  // libellé. La seconde est la même, éteinte, pour l'onglet au repos.
  SkinImage pet_egg_tab_icon;
  SkinImage pet_egg_tab_icon_idle;
  // LE COFFRE TIENT-IL DES OBJETS DE QUÊTE ? Ils n'y entrent plus, mais ceux
  // déposés avant y restent : l'onglet « Quête » les regroupe pour qu'on les en
  // retire, et ne paraît que tant qu'il en reste. Ses deux icônes suivent la
  // règle de celles des œufs.
  bool quest_tab = false;
  // LA PASTILLE ROUGE DE L'ONGLET DES FAVORIS : un objet vient de devenir favori,
  // et le joueur n'a pas encore ouvert l'onglet. `app` la pose et l'éteint.
  bool favorite_badge = false;
  SkinImage quest_tab_icon;
  SkinImage quest_tab_icon_idle;
  // Le personnage pousse-t-il une charrette ? Sans elle, rien à proposer.
  bool cart_available = false;
  // ⚠ L'ÉTAT DES DEUX AUTRES, pour que chaque raccourci dise ce que le clic VA
  // faire : son libellé est le NOM de la fenêtre, pas le geste.
  bool inventory_open = false;
  bool cart_open = false;
  // UNE ÉCHOPPE SE PRÉPARE : le coffre ne rend plus rien, ni au sac ni à la
  // charrette. Le fermer reste permis.
  bool transfers_frozen = false;
  // CE QUE LE MENU D'UNE CASE SAIT D'AVANCE — album, vote shop, droits du staff —,
  // comme celui de tout lien d'objet. ⚠ DES VUES, qui ne valent que pour l'image.
  ItemLinkFacts link_facts;

  // ── LE BANC : le gestionnaire de partitions (lot 5 ter) ──────────────────
  //
  // Le raw en tête, puis les partitions dans leur ordre. Vide : le serveur ne
  // sert pas le gestionnaire, et le bouton ne paraît pas.
  std::span<const StoragePartitionRow> bench_rows;
  // La capacité du coffre, et combien de partitions il peut porter au plus.
  int bench_capacity = 0;
  int bench_partition_max = 0;
  // LE DERNIER REFUS DU SERVEUR, traduit, vide si la dernière opération est
  // passée. ⚠ UNE VUE, posée par `app`.
  std::string_view bench_refusal;
};

// LA TAILLE DES ONGLETS DE COFFRE, en pourcentage de leur art. ⚠ PAS EN DESSOUS
// DE L'ART : à 27 × 25 pixels, un numéro y tient tout juste.
inline constexpr int kShelfTabLeastPercent = 100;
inline constexpr int kShelfTabMostPercent = 250;

// L'ALLURE DES ONGLETS DE COFFRE, posée par `app` depuis les réglages.
//
// ⚠ UNE TEINTE MULTIPLIE, ELLE NE REMPLACE PAS : l'art du jeu est d'un gris
// clair, et c'est son relief qui dit « onglet ». Le blanc opaque le rend tel ;
// sa transparence rend l'onglet translucide.
//
// 🔴 DEUX TEINTES ET NON UNE : celle de l'onglet ouvert est ce qui dit quel
// coffre on regarde, et la régler seule le fait ressortir des autres.
struct StorageShelfLook {
  ImU32 open_tint = IM_COL32_WHITE;
  ImU32 shut_tint = IM_COL32_WHITE;
  int size_percent = kShelfTabLeastPercent;
};

// L'ALLURE DE L'ONGLET : la sienne là où il en a une, le réglage commun
// ailleurs. ⚠ LA TAILLE EST BORNÉE ICI : le fichier peut porter n'importe quoi.
[[nodiscard]] StorageShelfLook ShelfLookOf(const StorageShelfLook& common,
                                           const StorageShelfOwnLook& own);

// LA PLACE D'UN ONGLET DE COFFRE DANS SA BANDE, depuis l'origine de celle-ci, et
// ce que l'onglet suivant mord sur lui (négatif : les cadres partagent leur bord).
struct ShelfSpot {
  ImVec2 at{};
  float overlap = 0.0F;
};

struct ShelfBand {
  std::vector<ShelfSpot> spots;
  // L'axe court — celui du plus grand onglet — et l'axe long.
  float thickness = 0.0F;
  float length = 0.0F;
};

// LA BANDE DES COFFRES, POSÉE. `sizes` et `scales` : la taille à l'écran et
// l'échelle de chaque onglet, dans l'ordre de la bande.
//
// 🔴 CHAQUE ONGLET A SA TAILLE, ET LA BANDE PREND CELLE DU PLUS GRAND. Les plus
// petits se calent CONTRE LA TABLE — le bas d'une rangée, la droite d'une
// colonne — : c'est de ce côté que l'onglet ouvert touche ce qu'il ouvre.
[[nodiscard]] ShelfBand PlaceShelfBand(std::span<const ImVec2> sizes, std::span<const float> scales,
                                       bool lying);

// Ce que la fenêtre garde d'une image à l'autre.
struct StorageWindowState {
  // ⚠ CE N'EST PAS LE JOUEUR QUI LE POSE : il recopie `world.storage_open()`.
  // Une fenêtre qu'on ouvrirait sans le serveur montrerait un coffre vide dont
  // aucun geste n'aboutirait.
  bool open = false;
  ItemTab tab = ItemTab::kAll;
  char filter[64] = {};
  bool filter_shown = false;

  // ── CE QUE LA BANDE D'ONGLETS MONTRE, ET COMMENT ───────────────────────────
  //
  // ⚠ COUCHÉE PAR DÉFAUT ICI, DEBOUT CHEZ SES DEUX SŒURS, et c'est le seul de
  // leurs réglages dont le défaut diverge : la largeur du coffre est déjà
  // disputée par ses colonnes, et une bande à gauche la lui prendrait deux fois.
  //
  // 🔴 ELLE COMMANDE AUSSI L'ORIENTATION DES COFFRES, qui lui restent
  // PERPENDICULAIRES — et elle la commande encore quand la bande des catégories
  // est décochée, sans quoi les coffres pivoteraient en la masquant.
  bool tabs_vertical = false;
  // L'ORDRE DES CATÉGORIES, réglé dans la page « Storage ». Vide : celui du client.
  ItemTabOrder tab_order;
  // LES TUILES DU JEU, ou le libellé écrit. Voir `TabStripLook`.
  bool tab_images = true;
  // LA BANDE DES CATÉGORIES PARAÎT-ELLE ?
  //
  // ⚠ SANS ELLE, LA VUE REPASSE À « TOUT » : un onglet qui filtre sans se
  // montrer cacherait des lignes que rien n'expliquerait. C'est la fenêtre qui
  // s'en charge, pas l'appelant — elle est seule à savoir qu'elle ne l'a pas
  // dessinée.
  bool type_tabs = true;
  // LA RANGÉE DES COFFRES PARAÎT-ELLE ? ⚠ ELLE NE PARAÎT DE TOUTE FAÇON PAS SOUS
  // DEUX COFFRES : ce réglage la retire, il ne la fait pas apparaître.
  bool shelf_row = true;
  StorageShelfLook shelf_look;

  // ── LES COLONNES QUI NE VONT PAS DE SOI ────────────────────────────────────
  //
  // 🔴 LE PANNEAU EST LA SEULE VÉRITÉ, et c'est pour cela que la table n'offre
  // plus son menu d'en-tête : deux endroits pour montrer la même colonne, c'est
  // deux états à tenir d'accord — l'un dans notre fichier de réglages, l'autre
  // dans `imgui.ini` — et le joueur aurait vu sa colonne revenir au démarrage
  // suivant.
  //
  // ⚠ L'OBJET ET LA QUANTITÉ N'EN SONT PAS : une table sans nom d'objet ne
  // montre plus rien, et sans quantité elle ment sur ce qu'on retire.
  // REMETTRE L'ORDRE DES COLONNES D'APLOMB.
  //
  // ⚠ UNE DEMANDE, CONSOMMÉE PAR LA TABLE À L'IMAGE SUIVANTE : l'ordre vit dans
  // `imgui.ini`, et seule la table ouverte peut le défaire. Le joueur peut la
  // poser coffre FERMÉ — c'est pour cela qu'elle attend plutôt qu'elle n'agit.
  bool reset_columns = false;
  bool slot_column = false;
  // ⚠ LE PRIX EST MONTRÉ D'AVANCE, à rebours des trois autres, et ce défaut a
  // sa raison — la colonne ne coûte rien à qui range son
  // coffre, et elle répond à la seule question qu'on se pose devant six cents
  // lignes oubliées.
  bool value_column = true;
  bool total_value = true;
  // LES ITEMS IDENTIQUES QUI NE S'EMPILENT PAS, en une ligne : recopié du
  // réglage, que le bouton du pied demande de renverser.
  bool group_alike = false;
  bool item_id_column = false;
  bool card_slots_column = false;

  // Le titre complet, recomposé au changement de nom ET de langue seulement.
  // L'identité ImGui, elle, ne bouge pas : la place et la taille que le joueur a
  // données survivent au passage d'un coffre à l'autre.
  std::string title;
  std::string title_for;
  std::size_t title_language = static_cast<std::size_t>(-1);

  // L'ordre d'affichage des lignes, et l'empreinte de ce qui l'a produit.
  //
  // ⚠ IL VIT ICI ET NON DANS UNE STATIQUE : `ui` ne possède rien de global, et
  // deux coffres ouverts ne doivent pas se voler leur tri.
  std::vector<int> order;
  std::uint64_t sorted_for = 0;

  // LA PLACE DE LA LIGNE QUI SE DESSINE MÊME HORS DE VUE — celle dont le menu
  // est ouvert, ou que la souris tient : zéro si aucune.
  //
  // 🔴 SEULES LES LIGNES VISIBLES SE DESSINENT, et ImGui ferme un menu dont
  // l'objet ne se pose plus, comme il lâche un glisser dont la source a
  // disparu. Faire défiler la table sous l'un ou l'autre les perdrait.
  std::uint16_t held_slot = 0;

  // La question en cours, quand une pile ne sort pas entière.
  ItemQuantityAsk ask;
  // 🔴 VERS OÙ ELLE PARTIRA. Deux destinations demandent « combien » — le sac et
  // la charrette —, et sans ce souvenir la réponse irait toujours à la première.
  bool ask_to_cart = false;

  // ── LE COFFRE QU'ON EST EN TRAIN DE RENOMMER ───────────────────────────────
  //
  // ⚠ LE TAMPON VIT ICI, pas dans une statique de fichier : deux fenêtres de
  // coffre ne doivent pas se voler leur saisie, et `ui` ne possède rien de
  // global. Moins de zéro : personne ne renomme.
  int naming_shelf = -1;
  // ⚠ 24 CARACTÈRES ET NON 24 OCTETS : un accent en prend deux en UTF-8, et le
  // serveur en garde 23 en CP1252 (R5).
  char shelf_name[24 * 3] = {};
  // L'IDENTIFIANT D'OBJET QU'ON EST EN TRAIN DE TAPER, pour l'icône d'un coffre.
  //
  // ⚠ UN TAMPON DE SAISIE, comme le nom au-dessus : il part de ce que le coffre
  // porte quand le menu s'ouvre, et ce qu'il devient est dit par l'action.
  int shelf_icon = 0;

  // ── LE SOUS-TYPE, SOUS L'ONGLET ────────────────────────────────────────────
  //
  // 🔴 UN ONGLET NE SUFFIT PLUS PASSÉ QUELQUES CENTAINES DE LIGNES : on y cherche
  // « mes dagues », pas « mon équipement ». La liste vient de la vue et ne
  // porte QUE ce qui est présent — un sous-type sans objet ne se propose pas.
  //
  // Ce que le joueur a choisi, ou `kAnySubCategory`. ⚠ LA FENÊTRE L'ÉCRIT et
  // l'appelant le lit à l'image suivante, comme l'onglet.
  int sub_category = kAnySubCategory;

  // L'APERÇU DE DESCRIPTION REMPLACE-T-IL L'INFOBULLE DE NOM ?
  //
  // ⚠ IL LA REMPLACE, il ne s'y ajoute pas : deux infobulles pour le même objet
  // se recouvriraient. C'est un réglage, parce qu'un pavé de description au
  // moindre passage de souris gêne qui range son sac.
  bool hover_preview = false;

  // LES RACCOURCIS DE BARRE DE TITRE vers les deux autres fenêtres d'objets.
  // ⚠ OPT-IN, comme chez ses deux sœurs : ce sont des AJOUTS à la barre du
  // client, pas des pièces de son dessin.
  bool peer_buttons = false;

  // ── LE BANC ──────────────────────────────────────────────────────────────
  bool bench_open = false;
  // La partition dont le panneau d'édition est ouvert ; -1 si aucune.
  int bench_selected = -1;
  // Les champs du panneau d'édition, et ceux de la création.
  char bench_name[24 * 3] = {};
  int bench_size = 0;
  int bench_icon = 0;
  char bench_new_name[24 * 3] = {};
  int bench_new_size = 50;
  // ⚠ SUPPRIMER SE CONFIRME : le premier clic arme, le second supprime.
  bool bench_confirm_delete = false;
};

// CE QU'ON PEUT FAIRE D'UN OBJET DU COFFRE : l'en sortir, et refermer.
//
// ⚠ DEUX SENS SORTANTS, ET PAS UN SEUL ENTRANT. Ce qui ENTRE dans le coffre part
// de la fenêtre d'où l'objet vient — le sac, la charrette —, qui émet son propre
// paquet. Une fenêtre ne range que ce qu'elle montre.
enum class StorageVerb : std::uint8_t {
  kNothing,
  kToInventory,
  kToCart,
  // 🔴 FERMER EST UN VERBE, pas un effet d'affichage : le serveur doit
  // l'apprendre. La fenêtre ne disparaît qu'à sa réponse.
  kClose,
};

// CE QU'ON PEUT FAIRE DANS LE BANC.
enum class StorageBenchVerb : std::uint8_t {
  kNothing,
  kCreate,
  kDelete,
  kResize,
  kRename,
  kIcon,
  kOrder,
};

struct StorageWindowAction {
  // L'IDENTIFIANT DE L'OBJET SURVOLÉ, zéro si aucun.
  //
  // ⚠ L'IDENTIFIANT ET NON LA PLACE : l'aperçu montre une DESCRIPTION, qui ne
  // dépend pas du contenant. C'est aussi ce qui permet à l'étage de la bâtir
  // sans savoir de quelle fenêtre le survol venait.
  std::uint32_t hovered_id = 0;

  StorageVerb verb = StorageVerb::kNothing;
  // CE QU'UNE AUTRE FENÊTRE VIENT DE LÂCHER ICI. ⚠ RENDU PAR CELLE QUI REÇOIT :
  // c'est elle qui a vu le lâcher, et `app` sait quel paquet les deux bouts
  // appellent. Place nulle = rien.
  ItemTransferAsk received;

  // LE RETRAIT N'AVAIT NULLE PART OÙ ALLER : ni le sac ni la charrette ne sont
  // ouverts. ⚠ CE N'EST PAS UNE ERREUR mais une absence de destination, et le
  // joueur doit l'apprendre — sinon le clic paraît ne rien faire.
  bool nowhere_to_take = false;
  // L'OBJET DONT IL VEUT LA DESCRIPTION, zéro si aucun.
  //
  // ⚠ UN IDENTIFIANT, PAS UN VERBE. Décrire n'envoie rien au serveur : c'est une
  // fenêtre qu'on ouvre, et elle survit à l'objet qui l'a ouverte. La PLACE
  // l'accompagne pour décorer le nom — raffinement, cartes — tant que l'objet
  // est là.
  std::uint32_t describe_id = 0;
  std::uint16_t describe_slot = 0;
  // UN GESTE DU MENU COMMUN DES OBJETS — décrire, relayer, chercher, interroger —,
  // que `app` joue comme celui de tout lien d'objet.
  HeldItemGesture item_gesture;

  // LE COFFRE QU'ON VIENT DE DEMANDER, par son NUMÉRO ; moins de zéro si aucun.
  //
  // ⚠ UN NUMÉRO ET NON UN RANG : la liste est refaite à chaque image, et le
  // rang ne veut rien dire une image plus tard. C'est aussi ce que le serveur
  // attend.
  int chose_shelf = -1;

  // L'OBJET DONT IL VEUT BASCULER LE FAVORI, zéro si aucun.
  //
  // 🔴 UN IDENTIFIANT ET NON UNE PLACE : un favori de coffre vaut pour TOUTES
  // les piles du même objet, et il survit à la sortie puis au retour de l'objet.
  // La place, elle, ne désigne qu'une pile et se renumérote.
  //
  // ⚠ ET C'EST `app` QUI BASCULE : la liste vit dans un fichier du joueur, et
  // la fenêtre ne sait rien écrire.
  std::uint32_t toggle_favorite_id = 0;
  // LA PILE DONT IL VEUT BASCULER LE FAVORI, quand le serveur les garde par pile
  // (lot 5, F1) ; zéro si aucune. Posée avec `toggle_favorite_id`, c'est `app`
  // qui choisit lequel des deux sert.
  std::uint16_t toggle_favorite_slot = 0;

  // ── CE QUE LE JOUEUR VIENT DE FAIRE D'UN ONGLET DE COFFRE ─────────────────
  //
  // ⚠ LE NOM EST DANS L'ÉTAT (`shelf_name`), pas ici : c'est un tampon de
  // saisie, et le recopier dans l'action à chaque frappe n'apprendrait rien.
  // Ce champ dit seulement QUEL coffre vient d'être renommé.
  int renamed_shelf = -1;
  // L'icône qu'on vient de lui donner — zéro la retire.
  int decorated_shelf = -1;
  std::uint32_t decorate_item_id = 0;
  // 🔴 « TOUT OUBLIER » EST UNE ACTION À PART, et il en faut une : le nom et
  // l'icône se posent chacun de son côté, et deux intentions ne partent pas dans
  // la même image. Les enchaîner aurait perdu la première.
  int reset_shelf = -1;
  // L'ALLURE QU'ON VIENT DE DONNER À UN ONGLET, ENTIÈRE : chaque champ absent
  // suit de nouveau le réglage commun. Moins de zéro : aucun onglet.
  //
  // ⚠ À CHAQUE IMAGE D'UN GLISSEMENT dans un nuancier ou sur le curseur : `app`
  // retient l'allure aussitôt et n'écrit le fichier qu'une fois le joueur arrêté.
  int restyled_shelf = -1;
  StorageShelfOwnLook restyle;
  // UNE CASE DU COFFRE LÂCHÉE SUR UN ONGLET-PARTITION : la case, et la partition
  // où la ranger ; moins de zéro si aucune. ⚠ RIEN NE BOUGE DANS LE COFFRE, seule
  // la marque change — c'est `app` qui le demande au serveur.
  std::uint16_t partition_slot = 0;
  int partition_to = -1;
  // UN ITEM DE L'INVENTORY OU DU CART LÂCHÉ SUR UN ONGLET-PARTITION : le dépôt
  // (`received`) y va, et la partition où il va ; moins de zéro sinon.
  // 🔴 `app` CHOISIT LA PARTITION AVANT DE DÉPOSER : le serveur range un dépôt
  // dans la partition active, et les deux trames partent dans cet ordre.
  int deposit_partition = -1;

  // UNE OPÉRATION DU BANC, que `app` envoie au serveur. ⚠ LE NOM SE LIT DANS
  // L'ÉTAT (`bench_name`, `bench_new_name`), comme celui d'un onglet.
  StorageBenchVerb bench_verb = StorageBenchVerb::kNothing;
  std::uint8_t bench_id = 0;
  int bench_value = 0;  // la taille, l'icône ou le rang, selon le verbe

  // Les raccourcis de barre de titre vers les deux autres fenêtres d'objets.
  bool toggle_inventory = false;
  bool toggle_cart = false;
  // La puce de la barre de titre a été cliquée. Voir `InventoryWindowAction`.
  bool settings_asked = false;
  // Le bouton « Grouper » du pied : `app` renverse le réglage.
  bool toggle_group_alike = false;
  std::uint16_t slot = 0;
  int amount = 1;
  std::uint16_t hovered_slot = 0;
};

// ⚠ PAS DE CONSTANTE DE TITRE, contrairement à ses deux sœurs : celui du coffre
// vient du SERVEUR. Le repli « Storage » est écrit là où il sert, parce que le
// relèvé des traductions ne lit que les littéraux.
inline constexpr const char* kStorageWindowId = "storage";

// Les onglets du coffre, dans l'ordre du client — puis celui des objets de
// quête, tant que le coffre en tient.
//
// 🔴 SES FAVORIS NE VIENNENT PAS DU SERVEUR : la structure d'un objet de coffre
// n'a pas le champ que celle d'un objet de sac porte. La liste est donc à NOUS,
// dans un fichier du joueur.
[[nodiscard]] std::span<const ItemTab> StorageTabs(bool quest_tab = false);

// Le libellé d'une colonne.
[[nodiscard]] const char* StorageColumnLabel(StorageColumn column);

// L'empreinte de ce que le tri lit. ⚠ ELLE PORTE TOUT CE QUI PEUT CHANGER SANS
// QUE LA LISTE CHANGE — la quantité surtout, qu'un retrait partiel fait bouger
// sans retirer la ligne.
[[nodiscard]] std::uint64_t StorageRowsFingerprint(std::span<const InventoryCellView> cells);

[[nodiscard]] StorageWindowAction DrawStorageWindow(StorageWindowState& state,
                                                    const StorageWindowView& view,
                                                    std::span<const InventoryCellView> cells,
                                                    StorageTally tally, const SkinArt& art);

}  // namespace ro::ui
