#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ro::sim {

// CE QUE LE PERSONNAGE PORTE, RANGE OU TRAÎNE DERRIÈRE LUI.
//
// ⚠ TROIS CONTENANTS, UN SEUL JEU DE PAQUETS. Le sac, la charrette et le
// stockage arrivent par les MÊMES opcodes ; c'est un champ du paquet d'ouverture
// qui dit lequel on remplit. `net` le traduit, `sim` n'en sait rien — il n'y a
// donc pas de valeur de protocole sur cet énuméré, et lui en donner une
// ferait entrer le fil dans une couche qui l'ignore.
enum class ItemHolder : std::uint8_t {
  kInventory,
  kCart,
  kStorage,
};

// Les emplacements de carte d'une pièce d'équipement. MAX_SLOTS, dans
// `src/common/mmo.hpp` du serveur.
inline constexpr std::size_t kItemCardSlots = 4;

// Les options aléatoires que porte une pièce. MAX_ITEM_OPTIONS, même fichier.
inline constexpr std::size_t kItemOptionSlots = 5;

// Une OPTION ALÉATOIRE : un bonus tiré au sort, posé sur une pièce.
//
// ⚠ UNE OPTION D'IDENTIFIANT ZÉRO EST UNE CASE VIDE, et c'est la seule façon de
// les compter. Le serveur écrit toujours les cinq entrées, et met son compteur
// à zéro quel que soit leur nombre — « le client recalcule », dit son code. S'y
// fier donnerait toujours zéro option.
struct ItemOption {
  std::uint16_t id = 0;
  std::int16_t value = 0;
  std::uint8_t param = 0;

  [[nodiscard]] bool filled() const noexcept { return id != 0; }
};

// UN OBJET, tel que le serveur le décrit.
//
// Les noms sont ceux de leur contenu, pas ceux du fil : `wearable_at` et
// `worn_at` s'appellent `location` et `WearState` dans les paquets, et ces deux
// mots-là ne disent pas qu'ils désignent deux choses différentes.
struct InventoryItem {
  // LE NUMÉRO DE CASE VU DU CLIENT, et c'est celui qu'il faut RENVOYER au
  // serveur pour agir sur l'objet.
  //
  // ⚠ CE N'EST PAS L'INDEX DU SERVEUR : il y ajoute deux pour le sac et la
  // charrette, un seul pour le stockage (`client_index` et
  // `client_storage_index`, `src/map/clif.cpp`). Le décalage est asymétrique, on
  // ne le défait pas, et on garde ce que le fil a dit.
  std::uint16_t client_slot = 0;

  // L'identifiant d'objet, celui de la base du serveur et des tables du client.
  std::uint32_t item_id = 0;

  // La FAMILLE, telle que le serveur la replie avant de l'envoyer (`itemtype()`,
  // `src/map/clif.cpp`). C'est ce champ qui range l'objet dans un onglet.
  //
  // ⚠ DEUX VALEURS N'ARRIVENT JAMAIS PAR CE CANAL : le serveur replie l'œuf de
  // familier sur l'armure et l'équipement d'ombre sur l'arme ou l'armure. Les
  // attendre serait attendre pour rien.
  std::uint8_t type = 0;

  // Combien il y en a dans la pile. Une pièce d'équipement ne s'empile pas : sa
  // quantité vaut un, et deux exemplaires sont deux objets.
  //
  // ⚠ SUR TRENTE-DEUX BITS, bien que le fil ne la porte que sur seize : le
  // serveur peut annoncer un ajout puis son retrait, et la somme passagère
  // dépasse alors ce que seize bits signés tiennent.
  std::int32_t amount = 0;

  // OÙ LA PIÈCE PEUT SE PORTER, en drapeaux d'emplacement (les `EQP_*` du
  // serveur). Zéro pour ce qui ne se porte pas.
  std::uint32_t wearable_at = 0;

  // OÙ ELLE EST PORTÉE EN CE MOMENT, mêmes drapeaux. Zéro quand elle ne l'est
  // pas — c'est la seule façon de savoir qu'une pièce est équipée.
  std::uint32_t worn_at = 0;

  // Les cartes serties, zéro pour une case libre.
  //
  // ⚠ SUR UN OBJET FORGÉ, CE NE SONT PAS DES CARTES : les quatre mêmes nombres
  // portent alors l'identité du forgeron et la force de la forge. `ItemIsForged`
  // tranche, et rien d'autre ne le dit.
  std::array<std::uint32_t, kItemCardSlots> cards = {};

  std::array<ItemOption, kItemOptionSlots> options = {};

  // La fin de la location, en secondes depuis l'époque UNIX. Zéro pour un objet
  // que l'on garde.
  std::int32_t rental_until_unix_s = 0;

  // L'APPARENCE que la pièce donne, quand elle en donne une. Le serveur ne
  // l'envoie que pour ce qui se voit.
  std::uint16_t view_id = 0;

  std::uint8_t refine_level = 0;
  std::uint8_t grade = 0;

  // Si la pièce se lie à qui l'équipe : 0 libre, 1 se liera, 2 déjà liée.
  std::uint16_t bind_on_equip = 0;

  bool identified = false;
  bool damaged = false;

  // Rangé par le joueur dans l'onglet des favoris. Le serveur le retient, c'est
  // donc bien un fait du monde et non un réglage d'affichage.
  bool favorite = false;

  // LA PARTITION DU COFFRE où le joueur a rangé cette case — 0, non classé.
  // Un fait du monde, gardé par le serveur (`ZC 0x0F74`) : seul le coffre de
  // compte en porte, les autres contenants la laissent à zéro.
  //
  // ⚠ UN DÉPÔT ÉCRASE LA CASE (`Put`) et la remet à zéro ; le serveur redit sa
  // marque juste derrière.
  std::uint8_t partition = 0;

  [[nodiscard]] bool equipped() const noexcept { return worn_at != 0; }
  [[nodiscard]] bool rented() const noexcept { return rental_until_unix_s != 0; }
};

// L'OBJET EST-IL FORGÉ OU SIGNÉ, auquel cas ses quatre « cartes » sont l'identité
// de son créateur ?
//
// La règle vient du client : une première case non nulle mais petite ne peut pas
// être une carte, les vraies cartes ayant des identifiants bien plus hauts. Un
// objet forgé n'a donc ni cartes à montrer, ni emplacements à compter.
[[nodiscard]] bool ItemIsForged(const InventoryItem& item) noexcept;

// QUI A FORGÉ OU SIGNÉ L'OBJET : l'identifiant de personnage que ses deux
// dernières cases portent, mot bas puis mot haut. Zéro pour un objet qui n'est
// pas forgé.
[[nodiscard]] std::uint32_t ItemCreatorId(const InventoryItem& item) noexcept;
// Le même, depuis les quatre cartes seules — celles d'un lien de conversation.
[[nodiscard]] std::uint32_t CreatorIdOfCards(
    const std::array<std::uint32_t, kItemCardSlots>& cards) noexcept;

// Le PLUS GRAND identifiant de carte que la règle ci-dessus tienne pour une
// donnée de forgeron. C'est la borne du client, reprise telle quelle.
inline constexpr std::uint32_t kHighestForgeMark = 500;

// Ce que vaut `bind_on_equip` quand l'objet est DEJA lie a son porteur. Le
// serveur ne l'annonce que par un paquet a lui, et sans ce nom la valeur deux
// resterait un nombre nu.
inline constexpr std::uint16_t kItemBoundToOwner = 2;

// Combien de cartes sont réellement serties. Zéro sur un objet forgé.
[[nodiscard]] std::size_t ItemCardCount(const InventoryItem& item) noexcept;

// COMBIEN DES `slots` PREMIÈRES CASES PORTENT UNE CARTE — celles qu'un
// sertissage peut encore remplir. Zéro sur un objet forgé.
//
// ⚠ PAS `ItemCardCount` : un enchantement s'écrit dans les cases HAUTES, même
// sur une pièce à deux emplacements, et n'en consomme aucun. Le serveur ne
// cherche une case libre que dans `[0, slots)` ; compter l'enchantement ferait
// passer pour pleine une pièce qu'il accepte encore.
[[nodiscard]] std::size_t ItemCardsInSlots(const InventoryItem& item, std::size_t slots) noexcept;

// LA FAMILLE D'UN OBJET : ce qu'il EST, indépendamment de toute fenêtre.
//
// ⚠ ELLE VIT ICI ET NON DANS L'INTERFACE, et ce n'est pas un rangement de
// commodité : c'est un fait que le fil porte. Une fenêtre qui la calculerait
// elle-même la recalculerait dans chacune — le sac, la charrette, le coffre —
// et les trois dériveraient.
// 🔴 HUIT FAMILLES ET NON CINQ, parce que le COFFRE sépare ce que le sac
// réunit : les armes des armures, le cash des consommables, les œufs du
// divers. Ranger la famille
// grossière ici aurait obligé le coffre à refaire le tri sur les types — un
// second découpage, qui dériverait du premier à la première divergence.
//
// ⚠ LES DEUX FENÊTRES À GRILLE VEULENT LE GROS GRAIN, et il se REGROUPE :
// `ItemCategoryIsUsable` et `ItemCategoryIsGear` le disent, plutôt que chacune
// à sa façon.
enum class ItemCategory : std::uint8_t {
  kConsumable,
  kWeapon,
  kArmor,
  kAmmo,
  kEtc,
  kCard,
  // L'objet de boutique — le serveur lui donne son propre type, et le coffre son
  // propre onglet. Le sac, lui, le range avec les consommables.
  kCash,
  // L'ŒUF DE FAMILIER. Le serveur Moonlight l'envoie sous son propre type, au
  // lieu de le replier sur l'armure comme rAthena : le coffre lui donne son
  // onglet, le sac le range avec le divers (`ItemCategoryIsEtc`).
  kPetEgg,
  // ⚠ « AUCUNE DES AUTRES » EXISTE, et il faut la nommer : le serveur envoie des
  // types que ces listes ne couvrent pas, et les forcer dans « divers » les
  // ferait apparaître là où ils n'ont rien à faire. Ils ne se voient que dans
  // l'onglet qui montre tout.
  kOther,
};

[[nodiscard]] ItemCategory ItemCategoryOf(const InventoryItem& item) noexcept;

// LE GROS GRAIN DU SAC ET DE LA CHARRETTE, celui du client d'origine.
//
// ⚠ L'APPARAT N'EST PAS UNE FAMILLE : c'est un EMPLACEMENT, et une coiffe
// d'apparat reste de type « armure » sur le fil. Le coffre l'isole par le masque
// (`IsCostumeLocation`), pas par le type — d'où l'absence de `kCostume` ici.

// « Conso » : les consommables ET les objets de boutique, que le client mêle.
[[nodiscard]] constexpr bool ItemCategoryIsUsable(ItemCategory family) noexcept {
  return family == ItemCategory::kConsumable || family == ItemCategory::kCash;
}

// « Etc » : le divers ET les œufs, que le sac réunit et que le coffre sépare.
[[nodiscard]] constexpr bool ItemCategoryIsEtc(ItemCategory family) noexcept {
  return family == ItemCategory::kEtc || family == ItemCategory::kPetEgg;
}

// « Equip » : les armes ET les armures — protections, apparat et ombre compris.
[[nodiscard]] constexpr bool ItemCategoryIsGear(ItemCategory family) noexcept {
  return family == ItemCategory::kWeapon || family == ItemCategory::kArmor;
}

// L'ORDRE D'ARRIVÉE, COMMUN AUX DEUX JOURNAUX.
//
// 🔴 LE RANG PROPRE À CHAQUE JOURNAL NE LES DÉPARTAGE PAS : ils comptent
// séparément, si bien qu'un gain de rang 3 et un refus de rang 3 ne disent rien
// de leur ordre. Et l'HORLOGE non plus : l'appelant date toute une fournée de
// trames du même instant, celui où il l'a drainée. Sans ce compteur-ci, qui
// avance à chaque évènement des deux journaux confondus, celui qui les relit ne
// peut que les mettre bout à bout — et un refus survenu AVANT un gain
// s'écrirait après lui, en semblant porter sur l'objet que le gain vient de
// nommer.
using PickupArrival = std::uint64_t;

// UNE ENTRÉE DANS LE SAC QUI EST PEUT-ÊTRE UN DÉPÔT D'ÉCHANGE RENDU.
//
// 🔴 LE SERVEUR REND UN DÉPÔT PAR LE PAQUET D'UN GAIN, et AVANT l'annonce de
// l'annulation : l'entrée qui ressemble trait pour trait à un dépôt n'est
// qu'un SOUPÇON tant que l'annulation n'est pas venue. Elle la confirme ; la
// conclusion de l'échange, ou `kTradeReturnVerdictMs` de silence, la rend à
// l'état de gain.
enum class TradeReturn : std::uint8_t {
  kNone,
  // Pareil à un dépôt : l'annulation dira si c'en est un.
  kSuspected,
  // Un dépôt rendu par une annulation : ce n'est pas un gain.
  kConfirmed,
};

// LE DÉLAI AU-DELÀ DUQUEL UN SOUPÇON REDEVIENT UN GAIN.
//
// Le serveur écrit les dépôts rendus et l'annonce d'annulation dans la même
// fonction, l'un après l'autre : ils partent dans le même envoi et arrivent à
// quelques millisecondes d'écart, au pire sur deux lectures du réseau. Une
// seconde couvre un lien encombré ; et c'est aussi le plus long retard que
// subit l'annonce d'un VRAI gain qui ressemblerait trait pour trait à un dépôt
// — même case, même item, même quantité — pendant un échange.
inline constexpr std::uint32_t kTradeReturnVerdictMs = 1000;

// CE QUI VIENT D'ARRIVER DANS LE SAC, ET QUAND.
//
// 🔴 LA QUANTITÉ RAMASSÉE NE SURVIT PAS AU RANGEMENT : le serveur annonce un
// AJOUT, que `Put` additionne à ce que la case portait déjà. Après coup, la pile
// dit son total et plus jamais le gain. Ce journal garde le gain.
struct ObtainedItem {
  std::uint64_t seq = 0;          // le rang, évictions comprises : il ne recule jamais
  PickupArrival arrival = 0;      // l'ordre d'arrivée, comparable à celui d'un refus
  std::uint32_t obtained_ms = 0;  // l'horloge de l'appelant
  InventoryItem picked;           // `amount` = la quantité RAMASSÉE, pas le total
  TradeReturn trade_return = TradeReturn::kNone;
};

// CE QUE CETTE ENTRÉE EST À `now_ms`, pour qui l'annonce.
enum class ObtainedVerdict : std::uint8_t {
  // Un gain : il s'annonce.
  kGain,
  // Un dépôt d'échange rendu : il se tait, l'échange le dit.
  kTradeReturn,
  // Un soupçon encore dans son délai : l'annonce attend, et tout ce qui suit
  // avec elle, pour garder l'ordre.
  kUndecided,
};

[[nodiscard]] ObtainedVerdict VerdictOf(const ObtainedItem& entry, std::uint32_t now_ms) noexcept;

// COMBIEN DE GAINS ON GARDE.
//
// ⚠ CE N'EST PAS LA PILE DU BANDEAU QUI DÉCIDE, même si elle fut la première à
// lire ce journal : elle n'en montre qu'une poignée et jette le reste sans
// dommage. C'est la CONVERSATION qui fixe le plancher — elle écrit une ligne
// par entrée, et une entrée évincée entre deux relevés est une ligne PERDUE,
// sans que rien ne le dise.
//
// Le serveur annonce une entrée par pile, et pas seulement au ramassage : vider
// un coffre, acheter, toucher la récompense d'une quête en produisent une
// rafale entière dans le même envoi. Soixante-quatre couvre ces rafales-là ;
// vingt, la taille d'un sac de coffre, ne les couvrait pas.
inline constexpr std::size_t kObtainedItemsKept = 64;

// CE QUE LE JOUEUR VIENT DE JETER AU SOL, ET QUAND.
//
// 🔴 COPIÉ AVANT LE RETRAIT : une fois la pile vidée, la case ne dit plus rien
// de ce qu'elle portait, et la ligne « Vous avez jeté » n'aurait plus de nom.
struct DroppedItem {
  std::uint64_t seq = 0;         // le rang, évictions comprises : il ne recule jamais
  PickupArrival arrival = 0;     // l'ordre d'arrivée, comparable à celui d'un gain
  std::uint32_t dropped_ms = 0;  // l'horloge de l'appelant
  InventoryItem dropped;         // `amount` = la quantité JETÉE, pas ce qui reste
};

// COMBIEN DE JETS ON GARDE. Un jet se fait un objet à la fois, à la main :
// rien n'en produit de rafale, et seize couvrent tout ce qu'un relevé manqué
// pourrait laisser passer.
inline constexpr std::size_t kDroppedItemsKept = 16;

// CE QUE LE SERVEUR VIENT DE RETIRER DU SAC SANS QUE LE JOUEUR L'AIT JETÉ — un
// script qui reprend un objet, un troc qui consomme ses matériaux, un raffinage
// raté qui détruit la pièce —, et QUAND.
//
// 🔴 COPIÉ AVANT LE RETRAIT, comme un jet : la case vidée ne nommerait plus rien.
//
// ⚠ SEULS LES RETRAITS QUE RIEN D'AUTRE NE DIT Y ENTRENT : qui les choisit est
// `net`, qui lit le motif du serveur. Un rangement au coffre, une vente ou une
// gemme consommée par une compétence ont déjà leur propre avis, ou n'en méritent
// aucun.
struct RemovedItem {
  std::uint64_t seq = 0;         // le rang, évictions comprises : il ne recule jamais
  PickupArrival arrival = 0;     // l'ordre d'arrivée, comparable à celui d'un gain
  std::uint32_t removed_ms = 0;  // l'horloge de l'appelant
  InventoryItem removed;         // `amount` = la quantité RETIRÉE, pas ce qui reste
};

// COMBIEN DE RETRAITS ON GARDE. ⚠ UN TROC OU UN SCRIPT EN PRODUIT UNE RAFALE —
// un retrait par matériau —, dans le même envoi : trente-deux la couvrent.
inline constexpr std::size_t kRemovedItemsKept = 32;

// UN RAMASSAGE QUE LE SERVEUR A REFUSÉ, et QUAND.
//
// 🔴 LE PAQUET D'UN REFUS EST VIDE : le serveur remet tout à zéro et ne
// réécrit que l'index, la quantité et le code. Il n'y a donc RIEN à ranger, et
// le code est toute l'information — sans lui, le joueur voit son ramassage
// échouer sans savoir si son sac est plein ou s'il est en surcharge.
//
// ⚠ LE CODE EST CELUI DU SERVEUR, NON INTERPRÉTÉ (`e_additem_result`,
// src/map/pc.hpp). Dire lequel se montre, et avec quels mots, demande la table
// de messages de l'installation : cela appartient à qui écrira la ligne.
struct RefusedPickup {
  std::uint64_t seq = 0;         // le rang, évictions comprises : il ne recule jamais
  PickupArrival arrival = 0;     // l'ordre d'arrivée, comparable à celui d'un gain
  std::uint32_t refused_ms = 0;  // l'horloge de l'appelant
  std::uint8_t result = 0;       // le motif, tel que le serveur l'a écrit
};

// COMBIEN DE REFUS ON GARDE, et pourquoi MOINS que de gains.
//
// ⚠ UN REFUS SE RÉPÈTE À L'IDENTIQUE : un sac plein refuse chaque objet d'un
// tas, à chaque tentative, avec le même code. L'appelant écrit UNE ligne de
// conversation par entrée — en garder autant que de gains ferait déverser
// vingt fois la même phrase rouge dans le fil et pousserait hors de vue ce que
// le joueur y lisait. Les entrées évincées ne disent d'ailleurs rien que la
// dernière ne dise déjà.
//
// Huit couvre ce qu'un anneau doit vraiment couvrir : la rafale reçue entre
// deux relevés de l'appelant, qui lit à chaque image.
inline constexpr std::size_t kRefusedPickupsKept = 8;

// UNE PARTITION DU COFFRE, telle que le serveur la définit (`ZC 0x0F75`). Le
// joueur la crée, la nomme, la décore, la redimensionne et l'ordonne ; le raw
// (partition 0) n'en a pas — il reçoit ce que rien ne classe.
struct StoragePartitionDef {
  std::uint8_t id = 0;
  // Le rang d'affichage, 0 en tête.
  std::uint8_t order = 0;
  // LE QUOTA DE CASES, que le serveur applique : une case neuve n'y entre que
  // s'il en reste.
  std::uint16_t size = 0;
  // Un identifiant d'objet, 0 : aucune icône.
  std::uint32_t icon_item_id = 0;
  std::string name;
};

// UN CONTENANT : le sac, la charrette ou un coffre.
//
// ⚠ IL SE REMPLIT EN PLUSIEURS PAQUETS, et il faut le savoir : le serveur
// annonce l'ouverture, envoie les objets ordinaires puis les équipements — en
// deux paquets au moins, parfois davantage — et referme. Vider à chaque paquet
// de liste ne laisserait que les derniers reçus.
class Inventory {
 public:
  // Ouvre un remplissage : le contenant est VIDÉ et prend son nom.
  //
  // Le nom vient du serveur et n'est renseigné que pour un coffre. C'est la
  // SEULE chose qui distingue le stockage personnel de celui de la guilde : le
  // serveur les annonce tous deux comme « stockage », et ne les sépare que par
  // ce mot.
  void BeginFill(std::string name);

  // Referme le remplissage. Ce qui est dedans est alors complet.
  void EndFill();

  // Un remplissage est-il en cours ? Ce qu'on lit d'ici là est partiel.
  [[nodiscard]] bool filling() const noexcept { return filling_; }

  // Range un objet, ou remplace celui qui occupait déjà la case.
  void Put(InventoryItem item);

  // Retire `amount` exemplaires de la case. La ligne disparaît quand il n'en
  // reste plus. Faux si la case était vide.
  bool Take(std::uint16_t client_slot, std::int32_t amount);

  // Vide le CONTENU. Ce que le contenant peut porter reste : le serveur
  // l'annonce a part, et souvent avant la liste.
  void Clear();

  // Le contenant lui-meme a disparu : contenu ET capacite. Une charrette qu'on
  // rend, la ou un coffre qu'on referme existe encore.
  void Forget();

  [[nodiscard]] const InventoryItem* Find(std::uint16_t client_slot) const;

  // COMBIEN D'EXEMPLAIRES DE CET OBJET, toutes piles additionnées, pièces
  // portées comprises — comme le serveur compte les matériaux. ⚠ UNE PILE
  // NÉGATIVE NE RETRANCHE RIEN : seule une trame fautive en poserait une.
  [[nodiscard]] std::int32_t AmountOf(std::uint32_t item_id) const noexcept;

  // LA PIÈCE PORTÉE À CET EMPLACEMENT, nulle s'il est libre.
  //
  // ⚠ ELLE DOIT COUVRIR TOUS LES BITS DEMANDÉS, et non un seul : demander les
  // deux mains ne doit pas rendre la première épée d'un port à deux armes.
  //
  // 🔴 UNE ARME À DEUX MAINS PORTE AUSSI LE BIT DU BOUCLIER, donc elle répond à
  // cet emplacement. Qui veut l'en distinguer demande `IsTwoHanded`.
  [[nodiscard]] const InventoryItem* WornAt(std::uint32_t location) const;

  // Range ou sort un objet de l'onglet des favoris. Faux si la case est vide.
  //
  // ⚠ UNE MUTATION NOMMÉE, et non un accès modifiable à l'objet entier. Le
  // serveur est seul maître du reste — quantité, raffinement, cartes — et
  // n'annonce le favori que par ce chemin ; ouvrir l'objet en écriture
  // inviterait à corriger tout le reste sans qu'il le sache.
  bool SetFavorite(std::uint16_t client_slot, bool favorite);

  // ── LES PARTITIONS DU COFFRE (`ZC 0x0F74`) ────────────────────────────────
  //
  // Le serveur range le coffre en partitions sans déplacer un objet : une
  // MARQUE par case, et la partition affichée, où vont les dépôts. Seul le
  // coffre de compte s'en sert.
  //
  // La marque d'une case. Faux si la case est vide.
  bool SetPartition(std::uint16_t client_slot, std::uint8_t partition);
  // Toutes les cases retombent à zéro : une liste neuve de marques commence.
  void ClearPartitions();
  // La partition affichée, telle que le serveur la tient.
  void SetActivePartition(std::uint8_t partition);
  [[nodiscard]] std::uint8_t active_partition() const noexcept { return active_partition_; }

  // ── LE GESTIONNAIRE DE PARTITIONS (`ZC 0x0F75`) ──────────────────────────
  //
  // Les définitions, triées par rang, et le verdict de la dernière opération
  // (`result`, 0 = rien à signaler). ⚠ ELLES SURVIVENT À `BeginFill` : le
  // serveur les envoie juste avant la liste, et les redit après chaque
  // opération.
  void SetPartitionDefs(std::vector<StoragePartitionDef> defs, std::uint8_t result);
  [[nodiscard]] std::span<const StoragePartitionDef> partition_defs() const noexcept {
    return partition_defs_;
  }
  [[nodiscard]] const StoragePartitionDef* PartitionDef(std::uint8_t id) const noexcept;
  // Le serveur a-t-il dit ses définitions ? Faux : il ne sert pas le gestionnaire.
  [[nodiscard]] bool partition_defs_known() const noexcept { return partition_defs_known_; }
  // Le verdict de la dernière opération, et un compteur qui avance à chaque
  // réponse : l'appelant montre un refus une fois, pas à chaque image.
  [[nodiscard]] std::uint8_t partition_result() const noexcept { return partition_result_; }
  [[nodiscard]] std::uint32_t partition_answers() const noexcept { return partition_answers_; }
  // Les cases occupées d'une partition, raw compris.
  [[nodiscard]] int PartitionUsed(std::uint8_t id) const noexcept;
  // Son quota ; pour le raw, la capacité du coffre moins la somme des tailles.
  [[nodiscard]] int PartitionCapacity(std::uint8_t id) const noexcept;

  // ── CE QUE LES ACCUSÉS DU SERVEUR CHANGENT SUR UN OBJET EN PLACE ───────────
  //
  // ⚠ UNE MÉTHODE PAR ÉVÉNEMENT, ET NON PAR CHAMP. « Wear » dit ce qui est
  // arrivé ; « SetWornAt » ne dirait que ce qui a bougé, et le prochain
  // événement qui touche deux champs à la fois n'aurait pas de nom.
  //
  // Chacune rend FAUX sur une case vide — une trame en retard sur un objet
  // vendu arrive ainsi, et le relevé doit pouvoir la ranger dans « ignorée »
  // plutôt que dans « appliquée ».

  // La pièce vient d'être transformée : le serveur dit tout ce qu'elle est devenue.
  bool Reforge(std::uint16_t client_slot, std::uint8_t refine_level, std::uint8_t grade,
               bool damaged, const std::array<std::uint32_t, kItemCardSlots>& cards,
               const std::array<ItemOption, kItemOptionSlots>& options);

  // La pièce est portée, à cet endroit, et se montre sous cette apparence.
  bool Wear(std::uint16_t client_slot, std::uint32_t worn_at, std::uint16_t view_id);
  bool TakeOff(std::uint16_t client_slot);

  // Ce qu'il en reste après usage. ⚠ LE SERVEUR DONNE LE RESTE, pas ce qui a
  // été consommé : retrancher le nombre reçu viderait la pile deux fois trop
  // vite. Zéro fait disparaître la ligne.
  bool SetAmount(std::uint16_t client_slot, std::int32_t amount);

  bool Identify(std::uint16_t client_slot);

  // L'objet se lie à qui le porte, et ne se cédera plus.
  bool Bind(std::uint16_t client_slot);

  // Une pièce portée vient de s'abîmer. ⚠ ELLE SE DÉSIGNE PAR SON EMPLACEMENT
  // et non par sa place dans le sac : c'est tout ce que le serveur en dit.
  bool MarkWornDamaged(std::uint32_t worn_at);

  // UNE CARTE VIENT D'ÊTRE SERTIE : la pile de la carte perd un exemplaire, et
  // son identifiant s'écrit dans la première case VIDE des quatre de la pièce.
  //
  // 🔴 LE SERVEUR N'ANNONCE NI L'UN NI L'AUTRE : il retire la carte sans paquet
  // de retrait et ne relistera pas la pièce. Son accusé nomme les deux places,
  // et c'est au client d'en tirer les conséquences.
  //
  // ⚠ LA CARTE PART MÊME SI LES QUATRE CASES SONT PLEINES — c'est ce que fait le
  // client, qui ne le vérifie pas avant de décompter. Faux, et rien ne change,
  // si l'une des deux places est vide.
  bool InsertCard(std::uint16_t equip_slot, std::uint16_t card_slot);

  // ── LES DEUX JOURNAUX : CE QUI EST ENTRÉ, ET CE QUI A ÉTÉ REFUSÉ ──────────
  //
  // ⚠ NI `Clear()` NI `Forget()` NI UN RELISTAGE NE LES VIDENT, et ce n'est pas
  // un oubli : ils portent des ÉVÈNEMENTS, pas un contenu. Le serveur reliste
  // le sac à chaque entrée sur une carte ; les vider alors ferait disparaître
  // le bandeau d'un objet ramassé la seconde d'avant.
  //
  // Même contrat des deux côtés : un anneau borné, un rang qui part à UN et ne
  // recule jamais, et aucune horloge lue ici — l'instant vient de l'appelant.

  // Note un ramassage : `picked.amount` est la quantité REÇUE, et `at_ms`
  // l'horloge de l'appelant — le journal ne lit aucune horloge.
  void RecordObtained(const InventoryItem& picked, std::uint32_t at_ms);

  // Du plus ANCIEN ramassage gardé au plus récent, `kObtainedItemsKept` au plus.
  [[nodiscard]] std::span<const ObtainedItem> obtained() const noexcept;

  // Le rang du DERNIER ramassage, évictions comprises : il ne recule jamais.
  // Zéro tant que rien n'a été ramassé : un témoin à zéro est donc sûr.
  [[nodiscard]] std::uint64_t last_obtained_seq() const noexcept;

  // Le gain de rang `seq` ressemble à un dépôt d'échange : il devient un
  // soupçon. Sans effet sur un rang évincé ou inconnu.
  void SuspectTradeReturn(std::uint64_t seq);

  // L'échange est fini : `cancelled`, les soupçons sont des dépôts rendus ;
  // sinon, ce sont des gains. Rend le nombre de dépôts rendus.
  std::size_t SettleTradeReturns(bool cancelled);

  // Note un refus : `result` est le code du serveur TEL QUEL, et `at_ms`
  // l'horloge de l'appelant.
  //
  // ⚠ RIEN D'AUTRE N'EST GARDÉ, parce que le paquet ne porte rien d'autre :
  // sur un refus, le serveur n'écrit que la case, la quantité et le code, et
  // l'objet qu'on a tenté de ramasser n'y est même pas nommé.
  void RecordRefused(std::uint8_t result, std::uint32_t at_ms);

  // Du plus ANCIEN refus gardé au plus récent, `kRefusedPickupsKept` au plus.
  [[nodiscard]] std::span<const RefusedPickup> refused() const noexcept;

  // Le rang du DERNIER refus, évictions comprises. Zéro tant qu'aucun ramassage
  // n'a été refusé.
  [[nodiscard]] std::uint64_t last_refused_seq() const noexcept;

  // Note un jet au sol : `dropped.amount` est la quantité JETÉE. Même contrat
  // que les deux journaux précédents, et même ordre d'arrivée qu'eux.
  void RecordDropped(const InventoryItem& dropped, std::uint32_t at_ms);

  // Du plus ANCIEN jet gardé au plus récent, `kDroppedItemsKept` au plus.
  [[nodiscard]] std::span<const DroppedItem> dropped() const noexcept;

  // Le rang du DERNIER jet, évictions comprises. Zéro tant que rien n'a été jeté.
  [[nodiscard]] std::uint64_t last_dropped_seq() const noexcept;

  // Note un retrait par le serveur : `removed.amount` est la quantité RETIRÉE.
  // Même contrat que les journaux précédents, et même ordre d'arrivée qu'eux.
  void RecordRemoved(const InventoryItem& removed, std::uint32_t at_ms);

  // Du plus ANCIEN retrait gardé au plus récent, `kRemovedItemsKept` au plus.
  [[nodiscard]] std::span<const RemovedItem> removed() const noexcept;

  // Le rang du DERNIER retrait, évictions comprises. Zéro tant que rien n'a été
  // retiré.
  [[nodiscard]] std::uint64_t last_removed_seq() const noexcept;

  // Rangés par NUMÉRO DE CASE. Le serveur, lui, n'ordonne pas le sac — il
  // explique même qu'il s'en garde, un tri invalidant ses propres index. Un
  // ordre stable de notre côté est ce qui permet de cliquer deux fois au même
  // endroit sur le même objet.
  [[nodiscard]] std::span<const InventoryItem> items() const noexcept { return items_; }

  [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }

  [[nodiscard]] std::string_view name() const noexcept { return name_; }

  // COMBIEN DE FOIS LE CONTENANT A CHANGÉ. Un compte, pas un drapeau : celui qui
  // en dérive quelque chose compare au sien et sait s'il a manqué un tour.

  // ── CE QUE LE CONTENANT PEUT PORTER ───────────────────────────────────────
  //
  // ⚠ ANNONCÉ À PART DE SON CONTENU, et parfois jamais. Le serveur le dit par
  // des paquets qui lui sont propres — un par contenant —, et un personnage qui
  // n'a pas de charrette n'en reçoit aucun. Zéro veut donc dire « pas encore
  // dit », pas « ne peut rien porter ».
  void SetCapacity(int slots);
  [[nodiscard]] int capacity() const noexcept { return capacity_; }

  // ── LE SAC DE QUÊTE ───────────────────────────────────────────────────────
  //
  // LES PLACES QUE LE SERVEUR RÉSERVE AUX OBJETS DE QUÊTE, à la suite du sac
  // ordinaire : de `first_slot` jusqu'au bout, `slots` au plus. Elles ne se
  // comptent pas dans `capacity()`, qui reste celle du sac ordinaire.
  //
  // 🔴 C'EST LA PLACE D'UN OBJET QUI DIT OÙ IL EST, et c'est le serveur qui la
  // choisit. Ce client ne sait pas ce qu'est un objet de quête : il lit un
  // numéro de case, que toute trame d'objet porte déjà.
  //
  // ⚠ ZÉRO PLACE VEUT DIRE « PAS DE SAC DE QUÊTE » — un serveur qui n'en a pas,
  // ou qui n'a encore rien dit. Tout le contenant est alors ordinaire.
  void SetQuestBag(std::uint16_t first_slot, int slots);
  [[nodiscard]] int quest_capacity() const noexcept { return quest_capacity_; }
  [[nodiscard]] bool InQuestBag(std::uint16_t client_slot) const noexcept {
    return quest_capacity_ > 0 && client_slot >= quest_first_slot_;
  }

  // COMBIEN DE PLACES SONT OCCUPÉES de chaque côté de la frontière. Leur somme
  // est `size()` ; sans sac de quête, tout est ordinaire.
  [[nodiscard]] std::size_t ordinary_size() const noexcept;
  [[nodiscard]] std::size_t quest_size() const noexcept { return size() - ordinary_size(); }

  // LE RANG DU DERNIER GAIN RANGÉ DANS LE SAC DE QUÊTE, dans la numérotation de
  // `last_obtained_seq`. Zéro tant qu'aucun n'y est entré.
  //
  // ⚠ RETENU À PART, et non relu dans l'anneau des gains : celui-ci écrête, et
  // un gain de quête poussé dehors par une rafale ne laisserait plus de trace.
  // Comme les journaux, ni un relistage ni `Forget()` ne le remettent à zéro.
  [[nodiscard]] std::uint64_t last_quest_obtained_seq() const noexcept {
    return quest_obtained_seq_;
  }

  // LA CHARGE, en dixièmes d'unité comme le serveur la compte.
  //
  // ⚠ SEULE LA CHARRETTE SE PÈSE. Ce que porte le PERSONNAGE est un fait de sa
  // fiche, pas de son sac : deux poids pour deux choses, et les confondre ferait
  // afficher la charge d'une charrette comme si c'était la sienne.
  void SetLoad(std::int64_t weight, std::int64_t max_weight);
  [[nodiscard]] std::int64_t weight() const noexcept { return weight_; }
  [[nodiscard]] std::int64_t max_weight() const noexcept { return max_weight_; }

  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

 private:
  std::vector<InventoryItem> items_;
  std::vector<ObtainedItem> obtained_;
  std::vector<RefusedPickup> refused_;
  std::vector<DroppedItem> dropped_;
  std::vector<RemovedItem> removed_;
  // Le compteur des quatre journaux, seul à pouvoir les remettre dans l'ordre.
  PickupArrival pickup_arrivals_ = 0;
  std::string name_;
  // COMBIEN DE RAMASSAGES EN TOUT, et non combien sont gardés : c'est ce qui
  // rend le rang monotone quand l'anneau écrête.
  std::uint64_t obtained_seen_ = 0;
  // Le même compte pour les refus, les jets et les retraits, et pour la même
  // raison.
  std::uint64_t refused_seen_ = 0;
  std::uint64_t dropped_seen_ = 0;
  std::uint64_t removed_seen_ = 0;
  // Le rang du dernier gain que le serveur a rangé dans le sac de quête.
  std::uint64_t quest_obtained_seq_ = 0;
  std::uint32_t revision_ = 0;
  int capacity_ = 0;
  // Le sac de quête : sa première place et ce qu'il contient au plus.
  std::uint16_t quest_first_slot_ = 0;
  int quest_capacity_ = 0;
  std::int64_t weight_ = 0;
  std::int64_t max_weight_ = 0;
  // La partition affichée du coffre. ⚠ ELLE SURVIT À `BeginFill` : le serveur la
  // garde d'une ouverture à l'autre, et la redit après chaque liste.
  std::uint8_t active_partition_ = 0;
  std::vector<StoragePartitionDef> partition_defs_;
  std::uint32_t partition_answers_ = 0;
  std::uint8_t partition_result_ = 0;
  bool partition_defs_known_ = false;
  bool filling_ = false;
};

// UN GAIN POSTÉRIEUR À `seen_seq` ATTEND-IL ENCORE DE SAVOIR S'IL EST UN DÉPÔT
// RENDU ? Qui annonce les gains s'arrête alors, et reprend au passage suivant :
// voir `kTradeReturnVerdictMs`.
[[nodiscard]] bool AwaitsTradeVerdict(const Inventory& bag, std::uint64_t seen_seq,
                                      std::uint32_t now_ms) noexcept;

}  // namespace ro::sim
