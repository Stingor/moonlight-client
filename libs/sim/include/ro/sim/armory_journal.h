#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/sim/inventory.h"

namespace ro::sim {

// LE JOURNAL DE L'ARMURERIE : ce qui est arrivé aux pièces et aux sets du
// compte Moonlight, lu par pages, les plus récentes d'abord.
//
// UN GESTE D'ENSEMBLE ÉCRIT UN EN-TÊTE ET SES LIGNES : chaque ligne porte en
// `cause` l'action de l'en-tête, qui n'a pas d'autre cause que lui-même. Le
// serveur écrit l'en-tête AVANT ses lignes : plus ancien qu'elles, il vient
// APRÈS elles dans une page, et parfois dans la page suivante.
//
// ⚠ IL N'EST LU QUE SUR DEMANDE, et rien ne le tient à jour : une page
// demandée sans curseur remplace ce qui était lu, une page plus ancienne s'y
// ajoute.

// Les actions d'une ligne, aux valeurs du fil. Une valeur que ce client ne
// connaît pas reste lisible : elle se dit comme un geste inconnu.
enum class ArmoryLogAction : std::uint8_t {
  kDeposit = 1,
  kWithdraw = 2,
  // Ce qu'était une pièce qui revient modifiée ; la ligne de dépôt qui suit
  // dit ce qu'elle est.
  kReturnWas = 3,
  // La ligne d'une pièce sortie part : plus aucun set ne la cite.
  kRowDropped = 4,
  // Une pièce portée reçoit une ligne, sans bouger.
  kRegistered = 5,
  // Un lot de « Ranger l'équipement non porté » : `amount` rangées,
  // `amount_left` restées.
  kDepositUnworn = 6,
  // Un look ouvert au rangement de la pièce. Le serveur n'en écrit plus, des
  // lignes anciennes en portent.
  kLook = 7,
  // `amount` : 1 l'étoile posée, 0 retirée.
  kFavorite = 8,
  // LA PIÈCE SE LIE AU COMPTE ET DÉBLOQUE UN LOOK : `piece_no` la pièce,
  // `detail` le représentant du look.
  kLookUnlock = 9,
  // `amount` : les places tenues ; `detail` + 256 : depuis ce qui était porté.
  kSetCreate = 10,
  // `set_name` le nouveau nom, `set_name_was` l'ancien.
  kSetRename = 11,
  kSetDelete = 12,
  // `slot` : la place ; `detail` : la pièce remplacée.
  kSetPlace = 13,
  kSetClear = 14,
  // `amount` pièces déplacées, `amount_left` laissées.
  kSetTake = 15,
  kSetWear = 16,
  kSetStore = 17,
  // `set_no` et `set_name` : la copie ; `amount` places recopiées.
  kSetCopy = 18,
  // Le staff rend au storage `amount` pièces.
  kStaffRestore = 22,
  // Une pièce rendue au storage par le staff.
  kStaffRestored = 23,
  // Le staff tranche un transit ; `amount` 1 vers le sac, 0 vers l'armurerie.
  kStaffSettle = 25,
  // Un transit réglé au chargement : la pièce est au sac.
  kTransitToBag = 40,
  // Un transit réglé au chargement : la pièce revient à l'armurerie.
  kTransitToArmory = 41,
  // Un transit levé : la pièce quittait le sac par une autre voie.
  kTransitEarly = 42,
  // `amount` faites, `amount_left` non faites.
  kDepositMany = 50,
  kWithdrawMany = 51,
  // `detail` : la marque ; `amount` 1 verrouillé ; `amount_left` : la marque
  // d'avant, + 256 s'il l'était.
  kSetStyle = 52,
  // `detail` : le set devant lequel il va, 0 en fin.
  kSetMove = 53,
};

// UNE PAGE DU JOURNAL tient 50 lignes au plus.
inline constexpr int kArmoryLogPage = 50;
// LES TAILLES QU'UNE DEMANDE DE PAGE PREND TOUR À TOUR, une de moins par
// demande restée sans verdict. Le verdict renvoie la taille demandée : c'est
// elle qui dit à quelle demande il répond, et non à une demande expirée.
inline constexpr int kArmoryLogPageSizes = 8;

// Le verrou d'avant, dans `amount_left` d'une ligne `kSetStyle`.
inline constexpr std::uint16_t kArmoryLogWasLockedBit = 256;
// Depuis ce qui était porté, dans `detail` d'une ligne `kSetCreate`.
inline constexpr std::int32_t kArmoryLogFromWornBit = 256;

struct ArmoryLogLine {
  // Le rang de la ligne au journal, qui croît avec le temps : c'est le curseur
  // qui demande les lignes plus anciennes qu'elle.
  std::uint64_t cursor = 0;
  // L'heure, en secondes depuis l'époque UNIX.
  std::uint32_t time_unix_s = 0;
  std::uint8_t action = 0;
  // L'action de l'en-tête dont la ligne fait partie ; zéro : aucun.
  std::uint8_t cause = 0;
  std::uint32_t piece_no = 0;
  std::uint16_t set_no = 0;
  // La place d'un set : `étage × 10 + place`.
  std::uint8_t slot = 0;
  std::int32_t detail = 0;
  std::uint16_t amount = 0;
  std::uint16_t amount_left = 0;
  // L'objet, tel qu'il était : identifiant, raffinement, grade, cartes et
  // options.
  InventoryItem item;
  // Le personnage qui a agi ; vide pour un geste du staff et pour les lignes
  // qu'il cause.
  std::string char_name;
  std::string set_name;
  std::string set_name_was;
};

// UN GESTE DU STAFF, ou une ligne qu'il a causée : le joueur ne lit pas qui.
[[nodiscard]] bool ArmoryLogByStaff(const ArmoryLogLine& line) noexcept;

class ArmoryJournal {
 public:
  // UNE PAGE DE `limit` LIGNES EST DEMANDÉE : sans curseur (zéro), les plus
  // récentes, qui remplaceront ce qui est lu ; sinon celles d'avant ce curseur.
  void NoteAsked(std::uint64_t before, std::uint32_t limit) noexcept;

  // LA PAGE ARRIVE, avant son verdict, et l'attend : c'est lui qui dit à
  // quelle demande elle répond. Ignorée quand rien n'est demandé.
  void ReceivePage(std::vector<ArmoryLogLine> lines);

  // LE VERDICT D'UNE DEMANDE DE `limit` LIGNES. D'une autre taille que la
  // demande en cours, il répond à une demande expirée : ni lui ni sa page ne
  // comptent. Réussi, la page se pose — les plus récentes remplacent tout,
  // une page plus ancienne s'ajoute sans les lignes qui ne la précèdent pas —
  // et `remaining` non nul dit qu'il reste des lignes plus anciennes. Refusé,
  // rien ne change. ⚠ RÉUSSI SANS SES `count` LIGNES — une page illisible ou
  // perdue —, rien ne change non plus, et la page est dite illisible.
  void ReceiveVerdict(std::uint32_t limit, bool done, std::uint16_t count, std::uint16_t remaining);

  // LA DEMANDE EN COURS N'A PAS EU DE VERDICT À TEMPS : elle n'attend plus, et
  // la suivante prend une autre taille, pour que la réponse en retard ne passe
  // pas pour la sienne.
  void Expire() noexcept;

  // Tout s'oublie, sauf la révision et les demandes expirées, dont une
  // réponse peut encore venir.
  void Forget();

  // LA TAILLE DE LA PROCHAINE DEMANDE, de `kArmoryLogPage` en descendant.
  [[nodiscard]] std::uint32_t next_limit() const noexcept;
  // Celle de la dernière demande ; zéro avant la première.
  [[nodiscard]] std::uint32_t asked_limit() const noexcept { return asked_limit_; }

  // Les plus récentes d'abord.
  [[nodiscard]] std::span<const ArmoryLogLine> lines() const noexcept { return lines_; }
  // LE CURSEUR DE LA PAGE SUIVANTE : celui de la plus ancienne ligne lue.
  [[nodiscard]] std::uint64_t oldest_cursor() const noexcept;
  // UNE DEMANDE EST EN COURS, sans verdict encore.
  [[nodiscard]] bool asking() const noexcept { return asking_; }
  // UNE PAGE AU MOINS A ÉTÉ LUE depuis le dernier oubli.
  [[nodiscard]] bool read() const noexcept { return read_; }
  // IL RESTE DES LIGNES PLUS ANCIENNES que la dernière lue.
  [[nodiscard]] bool more() const noexcept { return more_; }
  // LA DERNIÈRE PAGE, dite faite, n'est pas arrivée avec ses lignes.
  [[nodiscard]] bool unreadable() const noexcept { return unreadable_; }

  // CHANGE À CHAQUE PAGE, VERDICT OU OUBLI. Ne revient jamais en arrière.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

 private:
  std::vector<ArmoryLogLine> lines_;
  // La page arrivée, qui attend son verdict.
  std::vector<ArmoryLogLine> pending_;
  std::uint64_t asked_before_ = 0;
  std::uint32_t asked_limit_ = 0;
  std::uint32_t expired_asks_ = 0;
  std::uint32_t revision_ = 0;
  bool asking_ = false;
  bool read_ = false;
  bool more_ = false;
  bool unreadable_ = false;
};

}  // namespace ro::sim
