#pragma once

#include <cstddef>
#include <cstdint>

namespace ro::sim {

// CE QUE DIT LE FIL DE L'ARMURERIE : ses commandes, ce que le serveur en juge,
// et le verdict qui le rend. Voir `Armory`.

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

  // ── La garde-robe : rien ne part avant la règle `kArmoryWardrobe` ────────
  // Le verdict rend `arg` tel quel, et dans son `count` 1 si la place ou le
  // look a changé, 0 sinon.
  // `arg` : la place (`ArmoryLookPlace`). Suivie d'un costume du look, de
  // préférence son représentant. Le verdict rend le représentant porté dans
  // son `piece_no`.
  kLookWear = 22,
  // `arg` : la place, qui redevient libre. Le transmog du styliste ne bouge
  // pas.
  kLookRemove = 23,
  // `arg` : le `piece_no` d'une pièce RANGÉE : elle se lie au compte et ouvre
  // son look. ⚠ DÉFINITIF : aucune commande ne le défait.
  kLookUnlock = 24,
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
  // Pour le déblocage d'un look : la pièce est déjà liée, au compte compris.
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
  // LA PIÈCE N'A PAS D'IDENTIFIANT UNIQUE : rien ne la distinguerait d'un
  // autre exemplaire, elle n'entre pas. Le client ne le voit pas d'avance,
  // aucune trame d'objet ne porte cet identifiant.
  kNoUniqueId = 30,
  // LA GARDE-ROBE. Le compte n'a pas débloqué ce look.
  kLookNotAcquired = 31,
  // Aucun costume du look ne permet le job du personnage.
  kLookJob = 32,
  // Ce costume, ou celui de la pièce, n'est d'aucun look de la collection.
  kLookNotInAlbum = 33,
  // Le look est déjà débloqué : la pièce n'est pas liée.
  kLookAlready = 34,
};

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

// LE GESTE GROUPÉ porte de 1 à 16 entrées.
inline constexpr std::size_t kArmoryManyMost = 16;

}  // namespace ro::sim
