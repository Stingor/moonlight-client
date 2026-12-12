#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace ro::sim {

class Inventory;
struct InventoryItem;

// L'AFFINAGE PAR PNJ : un forgeron ouvre une fenêtre où une pièce du sac monte
// d'un niveau d'affinage contre un minerai et des zenys, la Bénédiction du
// forgeron épargnant la pièce quand elle est exigée.
//
// 🔴 LE SERVEUR DIT CE QU'UNE PIÈCE COÛTE, PAS CE QUI SE CHOISIT : la pièce
// choisie part sur le fil (`TakeSelection`), et c'est sa réponse (`TellOffer`)
// qui porte les minerais, leur chance et leur prix.
//
// 🔴 SES REFUS SONT MUETS : une pièce qu'il n'admet pas, une demande qu'il
// rejette, ne reçoivent aucune réponse. D'où le tri des pièces
// (`JudgeRefinePiece`) et le jugement complet AVANT l'envoi
// (`CheckNpcRefineRequest`).
//
// 🔴 TANT QUE LE SERVEUR TIENT LA FENÊTRE POUR OUVERTE, LE JOUEUR NE PEUT NI
// AGIR NI LA ROUVRIR : toute fermeture du joueur se dit donc au serveur. Un
// changement de carte la ferme des deux côtés, en silence.

// LA BÉNÉDICTION DU FORGERON, le seul objet qui épargne la pièce.
inline constexpr std::uint32_t kBlacksmithBlessingId = 6635;

// Le plus haut niveau d'affinage du serveur (`MAX_REFINE`).
inline constexpr std::uint8_t kRefineCap = 20;

// Les familles sur le fil qui s'affinent : armure et arme. L'équipement d'ombre
// y arrive replié ; l'équipement de familier, à part, ne s'affine pas.
inline constexpr std::uint8_t kRefineArmorType = 4;
inline constexpr std::uint8_t kRefineWeaponType = 5;

// CE QUE LE SERVEUR RÉPOND À UNE TENTATIVE, dans ses valeurs.
enum class NpcRefineResult : std::uint8_t {
  kSucceeded = 0,
  // 🔴 LA PIÈCE EST DÉTRUITE ; sa disparition du sac suit par sa propre trame.
  kBroken = 1,
  kDowngraded = 2,
  // Échouée, sans perte : la bénédiction a protégé la pièce, ou le minerai ne
  // risquait rien.
  kFailed = 3,
};
inline constexpr std::uint16_t kMostNpcRefineResult = 3;

// UN RÉSULTAT, tel que le sac l'a vu passer.
struct NpcRefineOutcome {
  NpcRefineResult result = NpcRefineResult::kSucceeded;
  std::uint16_t client_slot = 0;
  // La pièce, son niveau avant et après. ⚠ AVANT N'EST CONNU que si la pièce
  // était au sac : un résultat d'une case vide ne le dit pas.
  std::uint32_t item_id = 0;
  bool level_before_known = false;
  std::uint8_t level_before = 0;
  std::uint8_t level_after = 0;
};

// UN MINERAI QUE LE SERVEUR OFFRE pour la pièce choisie.
struct NpcRefineMaterial {
  std::uint32_t item_id = 0;
  std::uint32_t chance_percent = 0;
  std::int64_t zeny = 0;
};

// CE QUE LE SERVEUR PROPOSE POUR LA PIÈCE CHOISIE.
struct NpcRefineOffer {
  std::uint16_t client_slot = 0;
  // Les doses de bénédiction qu'exige ce niveau ; zéro quand elle n'y sert pas.
  std::uint32_t blessing_needed = 0;
  // Vide : la pièce ne s'affine pas, ou plus.
  std::vector<NpcRefineMaterial> materials;

  [[nodiscard]] const NpcRefineMaterial* Find(std::uint32_t item_id) const noexcept;
};

// CE QU'UN ÉCHEC COÛTE avec ce minerai, sans bénédiction. Le serveur ne le dit
// pas : c'est la règle des minerais, que le client annonce au choix.
enum class RefineFailureRisk : std::uint8_t {
  kUnknown,
  kVanishes,
  kDowngrades,
  kVanishesOrDowngrades,
};
[[nodiscard]] RefineFailureRisk RefineFailureRiskOf(std::uint32_t material_id) noexcept;

// POURQUOI UNE PIÈCE OU UNE DEMANDE NE PART PAS.
enum class NpcRefineRefusal : std::uint8_t {
  kNone,
  kNotOpen,
  // Une demande attend déjà sa réponse.
  kWaiting,
  kNothingChosen,
  // La pièce montrée n'est plus la pièce choisie.
  kChoiceChanged,
  // La pièce choisie a quitté le sac entre-temps.
  kPieceGone,
  kNotEquipment,
  // Portée, elle ne se choisit pas : on l'ôte d'abord.
  kWorn,
  kUnidentified,
  kDamaged,
  // L'item_db du serveur la dit non raffinable.
  kNotRefinable,
  kAtCap,
  // La proposition du serveur n'est pas encore arrivée.
  kAwaitingOffer,
  // Le serveur n'offre aucun minerai pour ce niveau.
  kNoMaterial,
  kNothingSelected,
  kNoSuchMaterial,
  kMissingMaterial,
  // Bénédiction cochée à un niveau qui ne la prend pas.
  kBlessingUnused,
  kMissingBlessing,
  kNotEnoughZeny,
};

// Ce que le serveur dirait de cette pièce, minerais mis à part. `refineable` :
// ce qu'en dit l'item_db du serveur, vrai quand on ne le sait pas.
[[nodiscard]] NpcRefineRefusal JudgeRefinePiece(const InventoryItem& item, bool refineable);

class NpcRefine {
 public:
  [[nodiscard]] bool open() const noexcept { return open_; }
  // Change à chaque ouverture : c'est lui qui remet la fenêtre à zéro.
  [[nodiscard]] std::uint32_t opening_seq() const noexcept { return opening_seq_; }

  // Le paquet du serveur. Une ouverture par-dessus une autre la remplace.
  void TellOpening();

  // ── LA PIÈCE CHOISIE, PAR CASE DU SAC ─────────────────────────────────────
  [[nodiscard]] std::optional<std::uint16_t> chosen_slot() const noexcept { return chosen_; }
  // Change à chaque choix et à chaque proposition : une demande s'y rapporte.
  [[nodiscard]] std::uint32_t choice_seq() const noexcept { return choice_seq_; }
  // Faux si la fenêtre est fermée ou en attente. Choisir la même case la
  // redemande. La proposition précédente tombe.
  bool Choose(std::uint16_t client_slot);
  // Le choix tombe : pièce sortie du sac, retirée par le joueur, ou serveur muet.
  void Forget() noexcept;
  // La case à demander au serveur, une fois par choix.
  [[nodiscard]] std::optional<std::uint16_t> TakeSelection() noexcept;

  // ── LA PROPOSITION ────────────────────────────────────────────────────────
  [[nodiscard]] const std::optional<NpcRefineOffer>& offer() const noexcept { return offer_; }
  // Celle d'une autre pièce que la choisie est périmée, et s'oublie.
  void TellOffer(NpcRefineOffer offer);

  // ── LA DEMANDE ET SA RÉPONSE ──────────────────────────────────────────────
  [[nodiscard]] bool waiting() const noexcept { return waiting_; }
  void MarkRequestSent() noexcept { waiting_ = true; }
  // Le serveur s'est tu, ou a refusé par une autre trame : l'attente tombe, et
  // la proposition se redemande.
  void ReleaseWait() noexcept;
  // LE SERVEUR A REFUSÉ LA DEMANDE FAUTE DE ZENYS, par la trame des achats :
  // l'attente tombe, et le refus se compte pour être dit.
  void TellZenyRefused() noexcept;
  [[nodiscard]] std::uint32_t zeny_refused_seq() const noexcept { return zeny_refused_seq_; }
  // Le résultat. Arrivé sur la pièce choisie, il clôt l'attente et fait tomber
  // la proposition : le serveur renvoie la suivante de lui-même, sauf après une
  // casse. ⚠ SUR UNE AUTRE CASE — un affinage par script —, l'attente reste.
  void TellResult(const NpcRefineOutcome& outcome);
  [[nodiscard]] const NpcRefineOutcome& outcome() const noexcept { return outcome_; }
  // ⚠ ZÉRO VEUT DIRE « AUCUN RÉSULTAT ENCORE ».
  [[nodiscard]] std::uint32_t result_seq() const noexcept { return result_seq_; }

  // ── LA FERMETURE ──────────────────────────────────────────────────────────
  // Le joueur ferme : la fermeture se dit au serveur.
  void Close();
  // Changement de carte ou de serveur : RIEN À DIRE.
  void CloseSilently() noexcept;
  // Vrai une fois quand une fermeture est due.
  [[nodiscard]] bool TakeFarewell() noexcept;

 private:
  void Reset() noexcept;

  bool open_ = false;
  std::uint32_t opening_seq_ = 0;
  std::optional<std::uint16_t> chosen_;
  std::uint32_t choice_seq_ = 0;
  bool selection_due_ = false;
  std::optional<NpcRefineOffer> offer_;
  bool waiting_ = false;
  NpcRefineOutcome outcome_;
  std::uint32_t result_seq_ = 0;
  std::uint32_t zeny_refused_seq_ = 0;
  bool farewell_due_ = false;
};

// LA TENTATIVE QUE LE JOUEUR VEUT : sur quelle pièce, quel minerai, et la
// bénédiction ou non.
//
// 🔴 LA PIÈCE EST CELLE QUE LE JOUEUR VOIT : si la pièce choisie a changé
// depuis, la demande ne part pas — « Encore » sur l'écran d'une réussite
// affinerait sinon une autre pièce que celle montrée.
struct NpcRefineAttempt {
  std::uint16_t client_slot = 0;
  std::uint32_t material_id = 0;
  bool blessing = false;
};

// Ce qui retient la demande, et l'objet en cause.
struct NpcRefineCheck {
  NpcRefineRefusal refusal = NpcRefineRefusal::kNone;
  std::uint32_t item_id = 0;

  [[nodiscard]] bool passed() const noexcept { return refusal == NpcRefineRefusal::kNone; }
};

// Toute la demande, contre le sac et la bourse : la garde du verbe qui l'envoie.
// `refineable` : ce que l'item_db du serveur dit de la pièce choisie.
// ⚠ LE SERVEUR NE COMPTE QUE LA PREMIÈRE PILE du minerai et de la bénédiction.
[[nodiscard]] NpcRefineCheck CheckNpcRefineRequest(const NpcRefine& refine,
                                                   NpcRefineAttempt attempt,
                                                   const Inventory& inventory, std::int64_t zeny,
                                                   bool refineable);

}  // namespace ro::sim
