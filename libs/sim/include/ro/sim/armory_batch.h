#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ro/sim/armory_protocol.h"

namespace ro::sim {

// UN GESTE GROUPÉ DE L'ARMURERIE : prendre ou ranger tout un groupe de pièces
// identiques, par les commandes `kWithdrawMany` et `kDepositMany`.
//
// Le groupe se découpe en commandes d'au plus `kArmoryManyMost` entrées, et
// une seule est en vol à la fois : la suivante part après le verdict de la
// précédente, au pas que le serveur tolère. Chaque commande porte un numéro
// de requête que son verdict rend tel quel.
//
// 🔴 LE VERDICT D'UNE COMMANDE dit les entrées faites (`count`), les autres,
// le premier refus (`result`), et dans `piece_no` le RANG de l'entrée refusée
// (de 1 à n), puis le rang et le refus de l'entrée qui a ARRÊTÉ la commande.
// Un refus propre à une entrée n'arrête pas le groupe ; un refus qui tient à
// la session (armurerie fermée, échange en cours, Inventory plein…) l'arrête,
// et rien de ce qui est fait n'est défait. L'arrêt se lit à part du premier
// refus : un refus de pièce peut le précéder dans la même commande. Un refus
// pour la vitesse rejoue la même commande, au pas suivant.
//
// ⚠ IL N'APPLIQUE RIEN : les pièces bougent quand leurs trames arrivent dans
// `Armory`. Il ne tient que la file, la commande en vol et le bilan.

// LE PAS DU SERVEUR pour les gestes groupés : sa cadence, et le prix d'une
// commande dans son budget, par entrée.
inline constexpr std::uint32_t kArmoryManyCadenceMs = 1000;
inline constexpr std::uint32_t kArmoryBudgetUnitMs = 25;
// Prendre coûte 2 unités par entrée, plus 1 ; ranger en coûte 3, plus 2, et
// une de plus par look qu'une entrée peut ouvrir — au pire chacune.
inline constexpr std::uint32_t kArmoryWithdrawManyUnitsPerEntry = 2;
inline constexpr std::uint32_t kArmoryWithdrawManyUnitsBase = 1;
inline constexpr std::uint32_t kArmoryDepositManyUnitsPerEntry = 4;
inline constexpr std::uint32_t kArmoryDepositManyUnitsBase = 2;

// LE `piece_no` DU VERDICT D'UNE COMMANDE GROUPÉE : le rang du premier refus
// dans ses seize bits bas, le rang de l'entrée qui a arrêté la commande dans
// l'octet 2, et ce refus dans l'octet 3. Sans arrêt, ces deux octets sont
// nuls.
inline constexpr std::uint32_t kArmoryManyRankMask = 0xFFFF;
inline constexpr unsigned kArmoryManyStopShift = 16;
inline constexpr unsigned kArmoryManyStopResultShift = 24;
inline constexpr std::uint32_t kArmoryManyByteMask = 0xFF;

// Le délai entre deux commandes d'un groupe, `entries` étant la taille de
// celle qui vient de partir.
[[nodiscard]] std::uint32_t ArmoryManyPaceMs(ArmoryCommand command, std::size_t entries) noexcept;

// UN REFUS QUI NE TIENT QU'À SON ENTRÉE : le groupe continue après lui.
[[nodiscard]] bool ArmoryRefusalIsPerEntry(ArmoryResult result) noexcept;

// La prochaine commande d'un groupe : ses entrées et son numéro.
struct ArmoryBatchChunk {
  ArmoryCommand command = ArmoryCommand::kWithdrawMany;
  std::uint32_t request_no = 0;
  std::vector<std::uint32_t> entries;
};

// LE BILAN d'un groupe, en cours ou fini.
struct ArmoryBatchTally {
  ArmoryCommand command = ArmoryCommand::kWithdrawMany;
  int asked = 0;
  int done = 0;
  int not_done = 0;
  // Le premier refus, et l'entrée qu'il vise ; `kOk` et zéro sans refus.
  // Un refus qui ne tient pas à son entrée (`ArmoryRefusalIsPerEntry`) n'en
  // vise aucune.
  ArmoryResult first_refusal = ArmoryResult::kOk;
  std::uint32_t first_refused_entry = 0;
  // Arrêté avant la fin : un refus de session, ou plus de réponse.
  bool stopped = false;
  // LE REFUS QUI A ARRÊTÉ LE GROUPE, que le premier refus peut masquer ;
  // `kOk` sans arrêt du serveur, `kFail` pour un arrêt qu'il ne motive pas.
  ArmoryResult stop_refusal = ArmoryResult::kOk;
};

class ArmoryBatch {
 public:
  // Commence un groupe de `kWithdrawMany` (des `piece_no`) ou de
  // `kDepositMany` (des places du sac). Faux, et rien ne change, si un groupe
  // court déjà, si la commande n'est pas groupée, ou sans entrée.
  [[nodiscard]] bool Start(ArmoryCommand command, std::vector<std::uint32_t> entries);

  // LA COMMANDE À ENVOYER, quand elle est due : aucune en vol, et le pas
  // écoulé depuis la précédente.
  [[nodiscard]] std::optional<ArmoryBatchChunk> Due(std::uint32_t now_ms) const;
  // Elle est partie.
  void NoteSent(std::uint32_t request_no, std::uint32_t now_ms);

  // LE VERDICT d'une commande groupée. Vrai s'il répond à la commande en vol
  // de ce groupe.
  bool ReceiveVerdict(const ArmoryVerdict& verdict);
  // PLUS DE RÉPONSE, envoi impossible : ce qui reste est compté non fait, et
  // le groupe s'arrête.
  void Abort();
  // UNE ENTRÉE QUI NE PEUT PLUS PARTIR — la place du sac ne tient plus l'objet
  // choisi — sort de la file, comptée non faite sous `reason`. Sans effet sur
  // la commande en vol.
  void Skip(std::uint32_t entry, ArmoryResult reason);
  // L'ARMURERIE RENDUE : le groupe s'oublie, sans bilan.
  void Forget() noexcept;

  [[nodiscard]] bool running() const noexcept { return running_; }
  // L'entrée attend encore : en file ou dans la commande en vol.
  [[nodiscard]] bool Holds(ArmoryCommand command, std::uint32_t entry) const noexcept;
  [[nodiscard]] const ArmoryBatchTally& tally() const noexcept { return tally_; }
  // Change à chaque groupe fini : son bilan se dit une fois.
  [[nodiscard]] std::uint32_t finished_revision() const noexcept { return finished_revision_; }

 private:
  [[nodiscard]] std::size_t NextChunkSize() const noexcept;
  void Finish(bool stopped);

  bool running_ = false;
  ArmoryBatchTally tally_;
  std::vector<std::uint32_t> entries_;
  // Le début de la commande en vol, ou de la prochaine.
  std::size_t next_ = 0;
  // La taille de la commande en vol ; zéro, aucune.
  std::size_t in_flight_ = 0;
  std::uint32_t request_no_ = 0;
  std::uint32_t last_request_no_ = 0;
  std::uint32_t sent_ms_ = 0;
  std::optional<std::uint32_t> due_ms_;
  std::uint32_t finished_revision_ = 0;
};

}  // namespace ro::sim
