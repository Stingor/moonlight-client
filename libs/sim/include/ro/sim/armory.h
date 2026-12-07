#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/sim/armory_looks.h"
#include "ro/sim/inventory.h"

namespace ro::sim {

// L'ARMURERIE : un conteneur d'équipement et de costumes tenu par le serveur au
// COMPTE Moonlight, commun à tous les personnages de tous ses comptes de jeu.
// Une PIÈCE y est un exemplaire, désigné sur le fil par son numéro local
// `piece_no`, que le serveur ne réattribue jamais. Un SET est un nom et des
// places, désigné par son numéro local `set_no`, chaque place citant une pièce.
//
// 🔴 SEULES LA LISTE ET LES DIFFÉRENCES CHANGENT LES PIÈCES ET LES SETS. Le
// serveur envoie les listes entières une fois, à l'ouverture ; puis une
// différence par pièce ou par set ajouté, changé ou retiré. Le VERDICT d'une
// commande ne porte aucun état : il dit si le geste a eu lieu, lève la marque
// « en vol » de la commande, et c'est tout. Déduire une pièce d'un verdict la
// mettrait à deux endroits le jour où la différence arrive aussi.
//
// ⚠ UNE SEULE SESSION TIENT L'ARMURERIE À LA FOIS. Tant qu'elle la tient,
// aucun autre compte de jeu ne la modifie, et les différences suffisent à la
// garder juste. Fermée, la liste n'est plus suivie : elle s'oublie, et la
// prochaine ouverture la renvoie entière.

// LES COMMANDES, aux valeurs du fil (`e_moonlight_armory_cmd`). Le verdict
// rend celle qu'il juge : une valeur hors de cette liste, d'un serveur plus
// neuf, se garde telle quelle.
enum class ArmoryCommand : std::uint8_t {
  // Prendre l'armurerie et en recevoir la liste.
  kOpen = 0,
  // La rendre. ⚠ SANS RÉPONSE.
  kClose = 1,
  // `arg` : la place du sac, numérotée comme dans les trames d'objets.
  kDeposit = 2,
  // `arg` : le `piece_no` d'une pièce sortie, que le serveur cherche dans le
  // sac de l'émetteur.
  kDepositPiece = 3,
  // `arg` : le `piece_no` d'une pièce rangée.
  kWithdraw = 4,
  // Ranger l'équipement non porté du sac, un LOT à la fois.
  kDepositUnworn = 5,

  // ── Les sets : `arg` porte le `set_no` dans ses seize bits bas, sauf à la
  // création ─────────────────────────────────────────────────────────────────
  // `arg` : le genre (`ArmorySetLayer`), et `kArmorySetFromWorn` pour
  // photographier ce que le personnage porte, sans rien déplacer. Suivie du nom.
  kSetCreate = 6,
  // Suivie du nouveau nom.
  kSetRename = 7,
  // Aucune pièce ne disparaît.
  kSetDelete = 8,
  // `arg` : `ArmorySetArg(set_no, slot)`. Suivie du `piece_no` qui tient
  // désormais la place.
  kSetPlace = 9,
  // `arg` : `ArmorySetArg(set_no, slot)`. La place redevient libre.
  kSetClear = 10,
  // Les pièces rangées du set passent dans le sac.
  kSetTake = 11,
  // Les mêmes, puis le personnage porte le set ; `kArmorySetWearStoresReplaced`
  // renvoie à l'armurerie les pièces qu'il remplace.
  kSetWear = 12,
  // Ce que l'émetteur a du set, porté ou au sac, revient à l'armurerie.
  kSetStore = 13,
  // LA COLLECTION DE LOOKS, entière : sa liste, puis le verdict, dont `count`
  // dit les looks acquis. Sans argument.
  kLooks = 14,
  // L'ÉTOILE DES FAVORIS d'une pièce, que l'Inventory et le storage montrent
  // aussi. `arg` : 1 la pose, 0 la retire. Suivie du `piece_no`. Le verdict
  // rend la pièce visée dans son `piece_no`, même refusé ; une étoile déjà
  // dans l'état demandé n'a que lui.
  kFavorite = 15,
  // `arg` : le set copié. Suivie du nom de la copie, qui prend la dernière
  // place de la grille ; deux sets peuvent porter le même nom. Le verdict
  // rend le numéro de la copie dans son `piece_no`, et les places copiées
  // dans son `count`.
  kSetCopy = 16,

  // ── L'organisation : rien ne part avant la règle `kArmoryOrganize` ────────
  // `arg` : le numéro de la requête, que le client choisit et que le serveur
  // rend tel quel. Suivie de 1 à `kArmoryManyMost` `piece_no` de pièces
  // rangées. Le verdict dit les faites (`count`), les autres (`remaining`), le
  // premier refus (`result`) et le rang de 1 à n de l'entrée qu'il vise
  // (`piece_no`), zéro si toutes sont faites.
  kWithdrawMany = 17,
  // La même, suivie de places du sac.
  kDepositMany = 18,
  // `arg` : `ArmorySetStyleArg`, la marque et le verrou du set.
  kSetStyle = 19,
  // `arg` : `ArmorySetMoveArg`, le set et celui devant lequel il va.
  kSetMove = 20,
  // `arg` : les lignes voulues, de 1 à `kArmoryLogPage`. Suivie du curseur.
  kLog = 21,
};

// CE QUE LE SERVEUR A JUGÉ, aux valeurs du fil (`e_armory_result`). Une valeur
// hors de cette liste se garde telle quelle : l'affichage la traduit par un
// refus générique.
enum class ArmoryResult : std::uint8_t {
  kOk = 0,
  kFail = 1,
  kNoAccount = 2,
  // 🔴 UN AUTRE COMPTE DE JEU DU MÊME COMPTE MOONLIGHT TIENT L'ARMURERIE.
  kInUse = 3,
  // La session ne tient pas l'armurerie.
  kNotOpen = 4,
  // Échange, échoppe, storage, courrier en rédaction, ou un statut qui
  // interdit d'agir.
  kBusy = 5,
  kNoPermission = 6,
  kNotEquipment = 7,
  kRental = 8,
  kBound = 9,
  kEquipSwitch = 10,
  kNotStorable = 11,
  kFull = 12,
  kDuplicate = 13,
  kNoPiece = 14,
  kPieceAway = 15,
  kInventoryFull = 16,
  kOverweight = 17,
  kItemGone = 18,
  kUnavailable = 19,
  // La commande dépasse la cadence de sa famille : rien n'a eu lieu.
  kTooFast = 20,
  kNotInBag = 21,
  kAlreadyStored = 22,
  // Le personnage ne peut pas changer d'équipement maintenant : mort, statut,
  // blocage. « Prendre et porter » le rend d'emblée, sans rien sortir.
  kEquipLocked = 23,
  kNoSet = 24,
  kSetsFull = 25,
  // Un nom vide, mal formé, ou fait de blancs et de caractères invisibles.
  kBadName = 26,
  // La place n'existe pas, ou la pièce ne s'y porte pas.
  kBadPlace = 27,
  // Le plafond des costumes est atteint ; `kFull` est celui des pièces. Un
  // geste qui range les deux familles juge chacune sous le sien : l'une pleine
  // n'arrête pas l'autre, et son verdict dit `kFull` si une pièce a buté,
  // sinon `kCostumesFull`.
  kCostumesFull = 28,
  // LE SET EST VERROUILLÉ : ses places, son nom et sa suppression ne changent
  // pas. Le porter, le prendre, le ranger, le copier, le déplacer et le
  // marquer restent permis.
  kSetLocked = 29,
};

// OÙ EST UNE PIÈCE, vu du personnage connecté, aux valeurs du fil.
enum class ArmoryWhere : std::uint8_t {
  kStored = 0,
  // Sortie, et dans le sac du personnage connecté, portée ou non.
  kOnMe = 1,
  // Sortie, et ailleurs : `holder_rank` nomme qui l'a prise.
  kAway = 2,
};

// LA CADENCE DU LOT « Ranger l'équipement non porté », que le serveur tient
// par session : un lot par seconde en régime continu. Le client enchaîne ses
// lots à ce pas, et n'est donc jamais refusé pour sa vitesse.
inline constexpr std::uint32_t kArmoryUnwornCadenceMs = 1000;

// LE DÉLAI DE GRÂCE D'UNE COMMANDE. Au-delà, le client lève lui-même son
// attente : le refus pour la vitesse a sa propre cadence au serveur, deux par
// seconde, et au-delà le serveur se TAIT. Un `TOO_FAST` peut donc ne jamais
// arriver, et une commande qui attendrait son verdict griserait son geste pour
// toujours. Large devant le pire verdict mesuré au banc (une soixantaine de
// millisecondes) et devant le trajet d'un serveur hébergé à la maison.
inline constexpr std::uint32_t kArmoryOrderGraceMs = 5000;

// LA CADENCE D'OUVERTURE DU SERVEUR : deux ouvertures d'affilée, puis une par
// intervalle. Une ouverture refusée pour sa vitesse se rejoue seule, un
// intervalle après son départ : le serveur l'accepte alors.
inline constexpr std::uint32_t kArmoryOpenCadenceMs = 5000;

// LA CADENCE DE LA DEMANDE DES LOOKS au serveur : deux d'affilée, puis une
// par intervalle. Une demande refusée pour sa vitesse attend un intervalle
// avant de repartir.
inline constexpr std::uint32_t kArmoryLooksCadenceMs = 5000;

// UNE PIÈCE.
struct ArmoryPiece {
  std::uint32_t piece_no = 0;
  ArmoryWhere where = ArmoryWhere::kStored;
  // Pour `kAway`, le rang (1 pour le premier) du nom dans `holder_names()` ;
  // zéro quand personne n'est nommé, ce qui arrive quand le personnage qui la
  // tient a été supprimé. Zéro pour les autres endroits.
  std::uint8_t holder_rank = 0;
  // Le personnage connecté peut la porter : métier, niveau, sexe.
  bool wearable_here = false;
  // LA FAMILLE DE LA LIGNE, telle que le serveur la compte : un costume vit
  // sous le plafond des costumes, le reste sous celui des pièces. Lue sur le
  // fil, jamais déduite de l'objet.
  bool costume = false;
  // L'objet entier. `wearable_at` : où CE personnage la porterait.
  //
  // ⚠ POUR `kOnMe`, `client_slot` EST LA PLACE DU SAC et `worn_at` l'endroit
  // où elle est portée : une PHOTO prise à l'envoi. Le serveur ne la refait pas
  // quand le sac bouge ; le sac se suit par ses propres trames. Pour les autres
  // endroits, les deux valent zéro.
  InventoryItem item;
};

// LES DEUX ÉTAGÈRES DE L'ARMURERIE, chacune sous son plafond : les costumes,
// et tout le reste — les pièces. Un plafond compte les LIGNES de son étagère,
// sorties comprises : une pièce sortie qui revient garde la sienne, et
// n'a besoin d'aucune place.
enum class ArmoryShelf : std::uint8_t { kPieces, kCostumes };
inline constexpr std::size_t kArmoryShelfCount = 2;

[[nodiscard]] constexpr std::size_t ArmoryShelfRank(ArmoryShelf shelf) noexcept {
  return static_cast<std::size_t>(shelf);
}
// L'étagère d'une ligne, telle que le serveur l'a dite.
[[nodiscard]] constexpr ArmoryShelf ArmoryShelfOf(const ArmoryPiece& piece) noexcept {
  return piece.costume ? ArmoryShelf::kCostumes : ArmoryShelf::kPieces;
}
// L'ÉTAGÈRE OÙ ENTRERAIT UN OBJET DU SAC qui n'a pas encore de ligne : un
// costume est une armure qui se porte à un emplacement de costume, la règle
// même du serveur. Une fois rangé, c'est le drapeau du fil qui fait foi.
[[nodiscard]] ArmoryShelf ArmoryShelfOf(const InventoryItem& item) noexcept;

// LE VERDICT D'UNE COMMANDE, tel que le serveur l'a rendu.
struct ArmoryVerdict {
  // La commande jugée et son argument, tels que le serveur les rend : c'est
  // ce qui la retrouve parmi celles en vol. ⚠ L'ARGUMENT D'UNE OUVERTURE
  // est son numéro sur le fil ; `Armory::last_verdict` le rend nul, comme
  // sa commande en vol.
  ArmoryCommand command = ArmoryCommand::kOpen;
  ArmoryResult result = ArmoryResult::kOk;
  std::uint32_t arg = 0;
  // La pièce du geste ; zéro s'il n'en a pas (ouverture, lot, refus d'un dépôt
  // par place). ⚠ POUR UNE COMMANDE DE SET, LE `set_no` : celui que la création
  // vient de donner, celui visé sinon ; zéro après une création refusée.
  std::uint32_t piece_no = 0;
  // À l'ouverture, les entrées de la liste ; pour un lot, les pièces qu'il a
  // rangées ; un pour un dépôt ou un retrait fait. Pour un set : les places
  // photographiées à la création, les pièces déplacées ou habillées par
  // prendre, porter et ranger. Zéro sinon.
  std::uint16_t count = 0;
  // Pour un lot, les pièces acceptables restées au sac. Pour un set : les
  // pièces portées que l'armurerie refuse à la création, les pièces laissées
  // par prendre, porter et ranger — absentes, non portables, non identifiées.
  std::uint16_t remaining = 0;
  // PORTER UN SET EN RANGEANT LES PIÈCES REMPLACÉES : celles qui sont restées
  // au sac, bornées à 255, et ce qui les a retenues — le refus qu'un dépôt de
  // l'une d'elles rendrait. Zéro et `kOk` quand tout est rangé, pour un set
  // porté sans ranger, et pour toute autre commande.
  std::uint8_t wear_kept = 0;
  ArmoryResult wear_kept_result = ArmoryResult::kOk;
};

// LE `piece_no` D'UN VERDICT DE PORTER UN SET : le numéro du set sur ses seize
// bits bas, puis un octet pour les pièces remplacées restées au sac, puis un
// pour ce qui les a retenues.
inline constexpr unsigned kArmoryWearKeptShift = 16;
inline constexpr unsigned kArmoryWearKeptResultShift = 24;
inline constexpr std::uint32_t kArmoryWearByteMask = 0xFF;

// UNE COMMANDE PARTIE, dont le verdict n'est pas encore venu.
struct ArmoryOrder {
  ArmoryCommand command = ArmoryCommand::kOpen;
  // Ce que rend `ArmoryOrderKey` : l'argument, la pièce pour l'étoile.
  std::uint32_t arg = 0;
  std::uint32_t sent_ms = 0;
};

// DES LOOKS QUI VIENNENT DE S'OUVRIR ET QUE LE COMPTE N'AVAIT PAS : seuls ceux
// que la collection suivie tenait pour manquants. Un look déjà acquis, ou que
// la collection ne connaît pas, n'y est pas.
struct ArmoryLookNews {
  // Leurs représentants, dans l'ordre de la trame.
  std::vector<std::uint32_t> item_ids;
  // LE COMPTE DES LOOKS ACQUIS APRÈS LA TRAME, tel que le serveur le dit : ses
  // looks neufs en sont les derniers.
  int acquired = 0;
  // 🔴 LES OBJETS QUE LE GESTE A RANGÉS : ceux que les différences ont fait
  // entrer rangés entre le verdict précédent et celui qui suit la trame. Le
  // serveur répond dans l'ordre, et chaque verdict clôt un geste : ses pièces,
  // puis ses looks, puis lui. Seul un look qu'un de ces objets porte vient du
  // geste ; la même trame peut porter ceux qu'une relecture du serveur a
  // appris d'ailleurs. Vide quand aucune commande n'attendait — le rattrapage
  // du staff, un autre compte de jeu — ou quand aucun verdict n'est venu.
  std::vector<InventoryItem> stored;
};

// ── Les sets ────────────────────────────────────────────────────────────────

// LES DEUX ÉTAGES D'UN SET, aux valeurs du fil : c'est aussi son GENRE.
enum class ArmorySetLayer : std::uint8_t { kGeneral = 0, kCostume = 1 };

// Les places d'un étage, dans l'ordre des bits d'emplacement du serveur, et
// celles des deux étages ensemble : `slot = étage × 10 + place`.
inline constexpr std::size_t kArmorySetPlaceCount = 10;
inline constexpr std::size_t kArmorySetSlotCount = 2 * kArmorySetPlaceCount;
// Le set n'est fait pour aucun job.
inline constexpr std::uint16_t kArmoryNoJob = 0xFFFF;
// Les drapeaux de `arg`, au-dessus de ce qu'il désigne.
inline constexpr std::uint32_t kArmorySetFromWorn = 0x100;
inline constexpr std::uint32_t kArmorySetWearStoresReplaced = 0x10000;
inline constexpr std::uint32_t kArmorySetNoMask = 0xFFFF;
inline constexpr std::uint32_t kArmorySetSlotShift = 16;

// LA MARQUE ET LE VERROU D'UN SET : `arg` porte le numéro sur ses seize bits
// bas, la marque sur l'octet 2 et les drapeaux sur l'octet 3. Le serveur garde
// la marque sans l'interpréter : la palette est celle du client.
inline constexpr std::uint32_t kArmorySetColorShift = 16;
inline constexpr std::uint32_t kArmorySetFlagsShift = 24;
inline constexpr std::uint8_t kArmorySetLockedFlag = 0x01;
// SET_MOVE : le set devant lequel il va, au-dessus du numéro ; zéro : en fin.
inline constexpr std::uint32_t kArmorySetMoveBeforeShift = 16;
// LE GESTE GROUPÉ porte de 1 à 16 entrées.
inline constexpr std::size_t kArmoryManyMost = 16;
// UNE PAGE DU JOURNAL tient 50 lignes au plus.
inline constexpr int kArmoryLogPage = 50;

// La place d'un étage, numérotée pour le fil.
[[nodiscard]] constexpr std::uint32_t ArmorySetSlot(ArmorySetLayer layer,
                                                    std::uint8_t place) noexcept {
  return static_cast<std::uint32_t>(static_cast<std::size_t>(layer) * kArmorySetPlaceCount + place);
}
// `arg` d'une commande de set : le numéro, et la place pour poser ou ôter.
[[nodiscard]] constexpr std::uint32_t ArmorySetArg(std::uint16_t set_no,
                                                   std::uint32_t slot = 0) noexcept {
  return set_no | (slot << kArmorySetSlotShift);
}
// `arg` de SET_STYLE : le numéro, la marque, le verrou.
[[nodiscard]] constexpr std::uint32_t ArmorySetStyleArg(std::uint16_t set_no, std::uint8_t color,
                                                        bool locked) noexcept {
  return set_no | (std::uint32_t{color} << kArmorySetColorShift) |
         (std::uint32_t{locked ? kArmorySetLockedFlag : std::uint8_t{0}} << kArmorySetFlagsShift);
}
// `arg` de SET_MOVE : le set, puis celui devant lequel il va, zéro en fin.
[[nodiscard]] constexpr std::uint32_t ArmorySetMoveArg(std::uint16_t set_no,
                                                       std::uint16_t before_no) noexcept {
  return set_no | (std::uint32_t{before_no} << kArmorySetMoveBeforeShift);
}
// UNE COMMANDE DE SET, qui désigne un set par les seize bits bas de son `arg`
// — sauf la création, qui n'a pas encore de numéro.
[[nodiscard]] bool ArmoryIsSetCommand(ArmoryCommand command) noexcept;
// LE SET QUE DÉSIGNE UNE COMMANDE, zéro pour une commande qui n'en désigne
// aucun — la création n'a pas encore de numéro. La copie désigne le set
// copié.
[[nodiscard]] std::uint16_t ArmoryCommandSet(ArmoryCommand command, std::uint32_t arg) noexcept;
// CE QUI DÉSIGNE UNE COMMANDE EN VOL : son argument, sauf pour l'étoile, dont
// l'argument ne dit que le sens. Elle se désigne par sa pièce : deux étoiles
// de deux pièces partent ensemble, la même pièce n'en a qu'une en vol.
[[nodiscard]] std::uint32_t ArmoryOrderKey(ArmoryCommand command, std::uint32_t arg,
                                           std::uint32_t piece_no) noexcept;

// L'ÉTAT D'UNE PLACE NE S'ENVOIE PAS : il se déduit de la pièce qu'elle désigne.
struct ArmorySetPlace {
  ArmorySetLayer layer = ArmorySetLayer::kGeneral;
  // De 0 à 9, dans l'ordre des bits d'emplacement du serveur.
  std::uint8_t place = 0;
  std::uint32_t piece_no = 0;
};

struct ArmorySet {
  std::uint16_t set_no = 0;
  // En UTF-8, 24 octets au plus.
  std::string name;
  ArmorySetLayer kind = ArmorySetLayer::kGeneral;
  // Le rang dans la grille ; le numéro départage.
  std::uint16_t order = 0;
  // La classe du personnage qui l'a photographié, `kArmoryNoJob` sinon.
  std::uint16_t job = kArmoryNoJob;
  // Les places occupées seules, dans l'ordre du fil. ⚠ UN NUMÉRO QUE LA LISTE
  // DES PIÈCES NE CONNAÎT PAS est une pièce disparue.
  std::vector<ArmorySetPlace> places;
  // LA MARQUE, une teinte de la palette du client, zéro pour aucune ; et LE
  // VERROU. Le serveur les envoie à part (`0x0F86`), après le set, à un client
  // qui a annoncé savoir les lire : sans eux, aucune marque et pas de verrou.
  std::uint8_t color = 0;
  bool locked = false;
};

// LA MARQUE ET LE VERROU D'UN SET, tels que le serveur les envoie.
struct ArmorySetStyle {
  std::uint16_t set_no = 0;
  std::uint8_t color = 0;
  bool locked = false;
};

class Armory {
 public:
  // ── Ce que le serveur envoie ────────────────────────────────────────────

  // LE DÉBUT DE LA LISTE : le serveur vient de donner l'armurerie à cette
  // session. Les pièces et les sets d'avant s'oublient.
  //
  // ⚠ IGNORÉ QUAND LA PLUS ANCIENNE OUVERTURE SANS VERDICT EST ABANDONNÉE — la
  // session a rendu l'armurerie après l'avoir envoyée : le serveur répond dans
  // l'ordre, et cette liste-là répond à une demande retirée. Si le verdict
  // qui suit est celui d'une ouverture vivante — l'abandonnée n'a jamais eu
  // de réponse —, la liste est dite incomplète, et la fenêtre la redemande.
  //
  // `holder_names` : qui tient une pièce `kAway`, dans l'ordre de leur rang.
  void BeginList(std::uint16_t total, std::uint16_t max_pieces, std::uint16_t max_costumes,
                 std::vector<std::string> holder_names);
  // UN MORCEAU DE LA LISTE. Une pièce déjà connue est remplacée : un même
  // `piece_no` n'existe qu'une fois. Ignoré hors d'une liste en cours.
  void ReceiveListChunk(std::span<const ArmoryPiece> pieces);
  // LA FIN DE LA LISTE. `total` : les entrées que le serveur a envoyées. S'il
  // ne correspond pas à ce qui est arrivé, la liste est incomplète, et seule
  // une nouvelle ouverture la répare.
  void EndList(std::uint16_t total);

  // UNE DIFFÉRENCE : la pièce est ajoutée, ou remplace celle du même numéro.
  // ⚠ IGNORÉE QUAND L'ARMURERIE N'EST PAS TENUE : la liste n'est plus suivie,
  // une pièce posée là y resterait seule.
  void ReceivePiece(const ArmoryPiece& piece);
  // UNE DIFFÉRENCE : la pièce a quitté la liste. Même réserve.
  void ReceivePieceGone(std::uint32_t piece_no);

  // LA LISTE DES SETS, entière, après la fin de celle des pièces : elle
  // remplace les sets d'avant. Même réserve.
  void ReceiveSetList(std::uint16_t max_sets, std::vector<ArmorySet> sets);
  // UNE DIFFÉRENCE : le set est ajouté, ou remplace celui du même numéro.
  // ⚠ IL GARDE LA MARQUE ET LE VERROU d'avant : la trame du set ne les porte
  // pas, celle de son style la suit.
  void ReceiveSet(ArmorySet set);
  // LA MARQUE ET LE VERROU DE SETS CONNUS ; un set inconnu s'ignore. Même
  // réserve.
  void ReceiveSetStyles(std::span<const ArmorySetStyle> styles);
  // UNE DIFFÉRENCE : le set est supprimé. Ses pièces restent.
  void ReceiveSetGone(std::uint16_t set_no);

  // LA COLLECTION DE LOOKS : un morceau de sa liste, et des looks qui viennent
  // de s'ouvrir, d'un geste ou non. Voir `ArmoryLooks`. Même réserve : ignorés
  // quand l'armurerie n'est pas tenue.
  void ReceiveLookChunk(const ArmoryLookChunk& chunk);
  void ReceiveLooksOpened(const ArmoryLooksOpened& opened);

  // LES LOOKS NEUFS POUR LE COMPTE depuis le dernier relevé, une entrée par
  // trame qui en a ouvert, dans l'ordre d'arrivée ; le relevé les retire. Voir
  // `ArmoryLookNews`. ⚠ UNE TRAME ARRIVÉE PENDANT UNE COMMANDE attend le
  // verdict qui la suit, ou que toutes les commandes en vol aient expiré.
  [[nodiscard]] std::vector<ArmoryLookNews> TakeLookNews();

  // LE VERDICT D'UNE COMMANDE. Il ne touche à aucune pièce ni à aucun set,
  // sauf celui d'une OUVERTURE : rendue autre que réussie ou trop rapide, elle
  // dit que la session ne tient pas l'armurerie — le serveur rend le verrou
  // quand ses listes échouent —, et la liste s'oublie. Le verdict d'une
  // ouverture abandonnée ne dit rien de la session.
  //
  // 🔴 LE VERDICT D'UNE OUVERTURE PORTE SON NUMÉRO (`NextOpenSerial`), et il
  // retire aussi les ouvertures plus anciennes restées sans verdict : le
  // serveur répond dans l'ordre, et il en tait certaines — au-delà de sa
  // cadence de refus, ou pendant un changement de carte. Un numéro nul
  // répond à la plus ancienne. `last_verdict` le rend sans son numéro.
  // Tant qu'une ouverture plus récente attend le sien, il ne lève pas sa
  // commande en vol ; refusé pour la vitesse, il ne dit rien.
  //
  // UNE ÉTOILE SANS SA PIÈCE (`piece_no` nul) répond à la plus ancienne étoile
  // en vol : `last_verdict` la rend avec le numéro de celle-ci.
  void ReceiveVerdict(const ArmoryVerdict& received);

  // ── Ce que le client envoie ─────────────────────────────────────────────

  // Une commande est partie, désignée par `ArmoryOrderKey`. ⚠ `kClose` ne
  // s'inscrit pas : il n'a pas de réponse, et c'est `Close` qui le suit.
  void NoteSent(ArmoryCommand command, std::uint32_t arg, std::uint32_t now_ms);
  // La session rend l'armurerie : tout s'oublie sauf la révision, et la liste
  // n'est plus suivie. Toute ouverture encore sans verdict, expirée comprise,
  // est abandonnée : ce qui lui répond ne compte plus.
  void Close();
  // La session de zone est finie : tout s'oublie sauf la révision.
  void Forget();

  // LÈVE L'ATTENTE DES COMMANDES RESTÉES SANS VERDICT au-delà de
  // `kArmoryOrderGraceMs`, et les rend, dans leur ordre de départ. Un verdict
  // qui arrive plus tard ne lève plus rien et se dit comme les autres.
  //
  // ⚠ L'OUVERTURE N'EXPIRE PAS PENDANT QUE SA LISTE ARRIVE : trois mille pièces
  // prennent leur temps, et le verdict suit la liste. La demande des looks non
  // plus, pendant que la leur arrive. Un lot de « Ranger
  // l'équipement non porté » qui expire arrête l'enchaînement.
  std::vector<ArmoryOrder> ExpireOrders(std::uint32_t now_ms);

  // LE NUMÉRO DE LA PROCHAINE OUVERTURE, que son `arg` porte : le serveur
  // l'ignore et le renvoie dans son verdict. Jamais nul.
  [[nodiscard]] std::uint32_t NextOpenSerial() const noexcept;

  // L'OUVERTURE REFUSÉE POUR SA VITESSE EST-ELLE À REJOUER ? Vrai quand son
  // intervalle est passé et qu'aucune ouverture n'est en vol.
  [[nodiscard]] bool OpenReplayDue(std::uint32_t now_ms) const noexcept;
  // Une ouverture refusée pour sa vitesse attend de se rejouer.
  [[nodiscard]] bool open_replay_pending() const noexcept { return open_due_ms_.has_value(); }
  // LE REJEU N'A PAS PU PARTIR : il ne se retente pas seul, à chaque image.
  void DropOpenReplay() noexcept { open_due_ms_.reset(); }

  // Le lot « Ranger l'équipement non porté » s'arrête, même s'il en reste.
  void StopUnworn() noexcept;
  // LE PROCHAIN LOT EST-IL DÛ ? Vrai quand l'enchaînement continue, qu'aucun
  // lot n'est en vol et que la cadence est passée.
  [[nodiscard]] bool UnwornBatchDue(std::uint32_t now_ms) const noexcept;
  // L'enchaînement des lots est en cours : un lot en vol, ou le suivant
  // attendu.
  [[nodiscard]] bool unworn_running() const noexcept { return unworn_running_; }
  // Les pièces rangées par l'enchaînement en cours ou par le dernier.
  [[nodiscard]] int unworn_stored() const noexcept { return unworn_stored_; }
  // Les mêmes, par étagère : les pièces que les différences de chaque lot ont
  // fait entrer rangées avant son verdict.
  [[nodiscard]] int unworn_stored_on(ArmoryShelf shelf) const noexcept {
    return unworn_shelf_stored_[ArmoryShelfRank(shelf)];
  }

  // ── Ce que la fenêtre lit ───────────────────────────────────────────────

  // Par `piece_no` croissant.
  [[nodiscard]] std::span<const ArmoryPiece> pieces() const noexcept { return pieces_; }
  [[nodiscard]] const ArmoryPiece* Find(std::uint32_t piece_no) const;
  [[nodiscard]] std::span<const std::string> holder_names() const noexcept { return holder_names_; }
  // LE NOM DE QUI TIENT UNE PIÈCE `kAway`, vide si personne n'est nommé.
  [[nodiscard]] std::string_view HolderName(const ArmoryPiece& piece) const;

  // Par `set_no` croissant.
  [[nodiscard]] std::span<const ArmorySet> sets() const noexcept { return sets_; }
  [[nodiscard]] const ArmorySet* FindSet(std::uint16_t set_no) const;

  // LA COLLECTION DE LOOKS, vide tant qu'elle n'a pas été demandée. Elle
  // s'oublie quand la session cesse de tenir l'armurerie.
  [[nodiscard]] const ArmoryLooks& looks() const noexcept { return looks_; }

  // LA SESSION TIENT L'ARMURERIE.
  [[nodiscard]] bool open() const noexcept { return open_; }
  // UN AUTRE COMPTE DE JEU LA TIENT : la dernière ouverture a été refusée pour
  // cela.
  [[nodiscard]] bool blocked() const noexcept { return blocked_; }
  // LA LISTE ARRIVE : son début est là, pas sa fin.
  [[nodiscard]] bool receiving() const noexcept { return receiving_; }
  // LA DERNIÈRE LISTE S'EST TERMINÉE SUR UN COMPTE FAUX.
  [[nodiscard]] bool list_incomplete() const noexcept { return list_incomplete_; }
  // LE SERVEUR A DIT L'OUVERTURE FAITE SANS DÉBUT DE LISTE LISIBLE : il parle
  // un format que ce client ne lit pas. La session ne tient rien, et la
  // redemander ne rendrait pas la liste plus lisible.
  [[nodiscard]] bool list_unreadable() const noexcept { return list_unreadable_; }
  // Les plafonds du compte Moonlight ; zéro tant que leur liste n'est pas
  // arrivée.
  // LES PLAFONDS SONT CEUX DU SERVEUR : un début de liste les a dits. Un
  // plafond nul est alors un vrai plafond, et non un plafond inconnu.
  [[nodiscard]] bool shelves_known() const noexcept { return shelves_known_; }
  [[nodiscard]] int max_pieces() const noexcept { return max_pieces_; }
  [[nodiscard]] int max_costumes() const noexcept { return max_costumes_; }
  [[nodiscard]] int max_sets() const noexcept { return max_sets_; }
  [[nodiscard]] int Capacity(ArmoryShelf shelf) const noexcept {
    return shelf == ArmoryShelf::kCostumes ? max_costumes_ : max_pieces_;
  }
  // LES LIGNES DE CHAQUE ÉTAGÈRE, sorties comprises : ce que compte son
  // plafond. Comptées à chaque appel.
  [[nodiscard]] std::array<int, kArmoryShelfCount> ShelfRows() const noexcept;

  // CHANGE À CHAQUE LISTE, MORCEAU OU DIFFÉRENCE APPLIQUÉS — de pièces comme
  // de sets —, et à chaque oubli. Ne revient jamais en arrière : une vue gardée
  // d'avant ne peut pas retrouver le même nombre.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

  // ── Les commandes en vol ────────────────────────────────────────────────

  [[nodiscard]] std::span<const ArmoryOrder> orders() const noexcept { return orders_; }
  // `key` : ce que rend `ArmoryOrderKey`, la pièce pour l'étoile.
  [[nodiscard]] bool InFlight(ArmoryCommand command, std::uint32_t key) const noexcept;
  // Une commande qui déplace cette pièce attend son verdict. L'étoile n'en
  // est pas une : elle ne retient aucun autre geste.
  [[nodiscard]] bool PiecePending(std::uint32_t piece_no) const noexcept;
  // Un dépôt de cette place du sac attend son verdict.
  [[nodiscard]] bool BagSlotPending(std::uint16_t bag_slot) const noexcept;
  // Une commande désignant ce set attend son verdict.
  [[nodiscard]] bool SetPending(std::uint16_t set_no) const noexcept;
  // CHANGE À CHAQUE COMMANDE PARTIE, JUGÉE OU EXPIRÉE : les marques « en vol »
  // ont bougé. Distinct de `revision`, qui ne suit que les listes.
  [[nodiscard]] std::uint32_t orders_revision() const noexcept { return orders_revision_; }

  // Le dernier verdict, et son RANG d'arrivée (zéro tant qu'aucun) : deux
  // verdicts identiques se distinguent par lui.
  [[nodiscard]] const std::optional<ArmoryVerdict>& last_verdict() const noexcept {
    return last_verdict_;
  }
  [[nodiscard]] std::uint32_t verdict_arrival() const noexcept { return verdict_arrival_; }

 private:
  void Upsert(const ArmoryPiece& piece);
  // Ce que le verdict d'une ouverture en cours dit de la session. `listed` :
  // un début de liste est arrivé pour elle.
  void JudgeOpen(ArmoryResult result, std::optional<std::uint32_t> sent_ms, bool listed);
  // RETIRE L'OUVERTURE À LAQUELLE UN VERDICT RÉPOND, et celles, plus
  // anciennes, que le serveur a tues. Vrai si elle était abandonnée ; rien
  // si aucune ouverture n'attend ce numéro.
  [[nodiscard]] std::optional<bool> AnswerOpen(std::uint32_t serial);
  void ForgetPieces();
  // LES TRAMES DE LOOKS RETENUES passent au relevé, avec les pièces que le
  // geste a rangées : celles du verdict qui les clôt, aucune sans verdict.
  void ReleaseLookNews(std::span<const ArmoryPiece> stored);

  std::vector<ArmoryPiece> pieces_;
  std::vector<std::string> holder_names_;
  std::vector<ArmorySet> sets_;
  ArmoryLooks looks_;
  std::vector<ArmoryLookNews> look_news_;
  // Les trames de looks qui attendent le verdict suivant, et les pièces
  // entrées rangées depuis le verdict précédent, pendant qu'une commande
  // attendait : celles du geste que ce verdict clôt.
  std::vector<ArmoryLookNews> held_look_news_;
  std::vector<ArmoryPiece> stored_since_verdict_;
  std::vector<ArmoryOrder> orders_;
  std::optional<ArmoryVerdict> last_verdict_;

  std::uint32_t revision_ = 0;
  std::uint32_t orders_revision_ = 0;
  std::uint32_t verdict_arrival_ = 0;

  int max_pieces_ = 0;
  int max_costumes_ = 0;
  int max_sets_ = 0;
  int expected_total_ = 0;
  int received_ = 0;
  bool open_ = false;
  bool blocked_ = false;
  bool receiving_ = false;
  bool list_incomplete_ = false;
  bool shelves_known_ = false;
  // UNE OUVERTURE PARTIE ET SANS VERDICT, expirée comprise.
  struct PendingOpen {
    // Son numéro, que le verdict renvoie ; nul : partie sans numéro.
    std::uint32_t serial = 0;
    // Une fermeture l'a abandonnée : ce qui lui répond ne vaut plus rien.
    bool abandoned = false;
  };
  // De la plus ancienne à la plus récente. Le serveur répond dans l'ordre —
  // une liste, puis le verdict — : une liste revient à la plus ancienne.
  //
  // 🔴 LES OUVERTURES ABANDONNÉES EN FORMENT LE DÉBUT : `Close` abandonne
  // toutes celles qui attendent, une ouverture neuve se pose à la fin, et
  // un verdict en retire un début. `BeginList` ne lit donc que la première
  // pour savoir si la liste qui commence est à écarter.
  std::vector<PendingOpen> pending_opens_;
  std::uint32_t last_open_serial_ = 0;
  // La dernière liste a été écartée, prise pour la réponse d'une ouverture
  // abandonnée ; le verdict qui suit dit si elle l'était.
  bool list_skipped_ = false;
  // Un début de liste est arrivé depuis le dernier verdict d'ouverture : le
  // serveur envoie toujours le sien avant de dire l'ouverture faite.
  bool list_begun_ = false;
  bool list_unreadable_ = false;
  std::optional<std::uint32_t> open_due_ms_;

  bool unworn_running_ = false;
  std::optional<std::uint32_t> unworn_due_ms_;
  std::uint32_t unworn_sent_ms_ = 0;
  int unworn_stored_ = 0;
  std::array<int, kArmoryShelfCount> unworn_shelf_stored_{};
};

}  // namespace ro::sim
