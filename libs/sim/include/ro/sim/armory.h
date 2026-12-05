#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ro/sim/inventory.h"

namespace ro::sim {

// L'ARMURERIE : un conteneur d'équipement et de costumes tenu par le serveur au
// COMPTE Moonlight, commun à tous les personnages de tous ses comptes de jeu.
// Une PIÈCE y est un exemplaire, désigné sur le fil par son numéro local
// `piece_no`, que le serveur ne réattribue jamais.
//
// 🔴 SEULES LA LISTE ET LES DIFFÉRENCES CHANGENT LES PIÈCES. Le serveur envoie
// la liste entière une fois, à l'ouverture, en morceaux ; puis une différence
// par pièce ajoutée, changée ou retirée. Le VERDICT d'une commande ne porte
// aucun état : il dit si le geste a eu lieu, lève la marque « en vol » de la
// commande, et c'est tout. Déduire une pièce d'un verdict la mettrait à deux
// endroits le jour où la différence arrive aussi.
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
  // L'objet entier. `wearable_at` : où CE personnage la porterait.
  //
  // ⚠ POUR `kOnMe`, `client_slot` EST LA PLACE DU SAC et `worn_at` l'endroit
  // où elle est portée : une PHOTO prise à l'envoi. Le serveur ne la refait pas
  // quand le sac bouge ; le sac se suit par ses propres trames. Pour les autres
  // endroits, les deux valent zéro.
  InventoryItem item;
};

// UNE ARME À DEUX MAINS : dans un set, elle tient aussi la place du bouclier.
[[nodiscard]] bool ArmoryPieceTwoHanded(const ArmoryPiece& piece) noexcept;

// LE VERDICT D'UNE COMMANDE, tel que le serveur l'a rendu.
struct ArmoryVerdict {
  // La commande jugée et son argument, rendus tels quels : c'est ce qui la
  // retrouve parmi celles en vol.
  ArmoryCommand command = ArmoryCommand::kOpen;
  ArmoryResult result = ArmoryResult::kOk;
  std::uint32_t arg = 0;
  // La pièce du geste ; zéro s'il n'en a pas (ouverture, lot, refus d'un dépôt
  // par place).
  std::uint32_t piece_no = 0;
  // À l'ouverture, les entrées de la liste ; pour un lot, les pièces qu'il a
  // rangées ; un pour un dépôt ou un retrait fait ; zéro sinon.
  std::uint16_t count = 0;
  // Pour un lot, les pièces acceptables restées au sac.
  std::uint16_t remaining = 0;
};

// UNE COMMANDE PARTIE, dont le verdict n'est pas encore venu.
struct ArmoryOrder {
  ArmoryCommand command = ArmoryCommand::kOpen;
  std::uint32_t arg = 0;
  std::uint32_t sent_ms = 0;
};

// LES SETS. Leur forme est celle que la fenêtre montre ; leurs paquets
// n'existent pas encore, et rien ne les remplit tant qu'ils n'existent pas.
//
// L'ÉTAT D'UNE PLACE NE S'ENVOIE PAS : il se déduit de la pièce qu'elle désigne.
enum class ArmorySetLayer : std::uint8_t { kGeneral, kCostume };

struct ArmorySetPlace {
  ArmorySetLayer layer = ArmorySetLayer::kGeneral;
  // De 0 à 9, dans l'ordre des bits d'emplacement du serveur.
  std::uint8_t place = 0;
  std::uint32_t piece_no = 0;
};

struct ArmorySet {
  std::uint16_t set_no = 0;
  std::string name;
  ArmorySetLayer kind = ArmorySetLayer::kGeneral;
  std::uint16_t order = 0;
  // Les places occupées seules.
  std::vector<ArmorySetPlace> places;
};

class Armory {
 public:
  // ── Ce que le serveur envoie ────────────────────────────────────────────

  // LE DÉBUT DE LA LISTE : le serveur vient de donner l'armurerie à cette
  // session. Les pièces d'avant s'oublient.
  //
  // `holder_names` : qui tient une pièce `kAway`, dans l'ordre de leur rang.
  void BeginList(std::uint16_t total, std::uint16_t max_pieces,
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

  // LE VERDICT D'UNE COMMANDE. Il ne touche à aucune pièce.
  void ReceiveVerdict(const ArmoryVerdict& verdict);

  // ── Ce que le client envoie ─────────────────────────────────────────────

  // Une commande est partie. ⚠ `kClose` ne s'inscrit pas : il n'a pas de
  // réponse, et c'est `Close` qui le suit.
  void NoteSent(ArmoryCommand command, std::uint32_t arg, std::uint32_t now_ms);
  // La session rend l'armurerie : tout s'oublie sauf la révision, et la liste
  // n'est plus suivie.
  void Close();
  // La session de zone est finie : tout s'oublie sauf la révision.
  void Forget();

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

  // ── Ce que la fenêtre lit ───────────────────────────────────────────────

  // Par `piece_no` croissant.
  [[nodiscard]] std::span<const ArmoryPiece> pieces() const noexcept { return pieces_; }
  [[nodiscard]] const ArmoryPiece* Find(std::uint32_t piece_no) const;
  [[nodiscard]] std::span<const std::string> holder_names() const noexcept { return holder_names_; }
  // LE NOM DE QUI TIENT UNE PIÈCE `kAway`, vide si personne n'est nommé.
  [[nodiscard]] std::string_view HolderName(const ArmoryPiece& piece) const;

  [[nodiscard]] std::span<const ArmorySet> sets() const noexcept { return sets_; }

  // LA SESSION TIENT L'ARMURERIE.
  [[nodiscard]] bool open() const noexcept { return open_; }
  // UN AUTRE COMPTE DE JEU LA TIENT : la dernière ouverture a été refusée pour
  // cela.
  [[nodiscard]] bool blocked() const noexcept { return blocked_; }
  // LA LISTE ARRIVE : son début est là, pas sa fin.
  [[nodiscard]] bool receiving() const noexcept { return receiving_; }
  // LA DERNIÈRE LISTE S'EST TERMINÉE SUR UN COMPTE FAUX.
  [[nodiscard]] bool list_incomplete() const noexcept { return list_incomplete_; }
  // Le plafond de pièces du compte Moonlight ; zéro tant qu'aucune liste.
  [[nodiscard]] int max_pieces() const noexcept { return max_pieces_; }

  // CHANGE À CHAQUE LISTE, MORCEAU OU DIFFÉRENCE APPLIQUÉS, et à chaque oubli.
  // Ne revient jamais en arrière : une vue gardée d'avant ne peut pas
  // retrouver le même nombre.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

  // ── Les commandes en vol ────────────────────────────────────────────────

  [[nodiscard]] std::span<const ArmoryOrder> orders() const noexcept { return orders_; }
  [[nodiscard]] bool InFlight(ArmoryCommand command, std::uint32_t arg) const noexcept;
  // Une commande désignant cette pièce par son numéro attend son verdict.
  [[nodiscard]] bool PiecePending(std::uint32_t piece_no) const noexcept;
  // Un dépôt de cette place du sac attend son verdict.
  [[nodiscard]] bool BagSlotPending(std::uint16_t bag_slot) const noexcept;
  // CHANGE À CHAQUE COMMANDE PARTIE OU JUGÉE : les marques « en vol » ont
  // bougé. Distinct de `revision`, qui ne suit que les pièces.
  [[nodiscard]] std::uint32_t orders_revision() const noexcept { return orders_revision_; }

  // Le dernier verdict, et son RANG d'arrivée (zéro tant qu'aucun) : deux
  // verdicts identiques se distinguent par lui.
  [[nodiscard]] const std::optional<ArmoryVerdict>& last_verdict() const noexcept {
    return last_verdict_;
  }
  [[nodiscard]] std::uint32_t verdict_arrival() const noexcept { return verdict_arrival_; }

 private:
  void Upsert(const ArmoryPiece& piece);
  void ForgetPieces();

  std::vector<ArmoryPiece> pieces_;
  std::vector<std::string> holder_names_;
  std::vector<ArmorySet> sets_;
  std::vector<ArmoryOrder> orders_;
  std::optional<ArmoryVerdict> last_verdict_;

  std::uint32_t revision_ = 0;
  std::uint32_t orders_revision_ = 0;
  std::uint32_t verdict_arrival_ = 0;

  int max_pieces_ = 0;
  int expected_total_ = 0;
  int received_ = 0;
  bool open_ = false;
  bool blocked_ = false;
  bool receiving_ = false;
  bool list_incomplete_ = false;

  bool unworn_running_ = false;
  std::optional<std::uint32_t> unworn_due_ms_;
  std::uint32_t unworn_sent_ms_ = 0;
  int unworn_stored_ = 0;
};

}  // namespace ro::sim
