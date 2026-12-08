#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ro::sim {

// LA COLLECTION DE LOOKS DE L'ARMURERIE : le catalogue des costumes du serveur,
// et ceux que le compte Moonlight a acquis.
//
// UN LOOK EST UNE APPARENCE, PAS UN OBJET : les costumes qui portent le même
// sprite font un seul look, désigné par l'objet qui le REPRÉSENTE — le plus
// petit numéro du groupe. Un costume sans sprite est un look à lui seul. C'est
// le serveur qui ouvre un look, ranger une pièce ne le fait pas ; un look
// acquis le reste.
//
// 🔴 LE SERVEUR NE L'ENVOIE QU'À UNE SESSION QUI L'A DEMANDÉE une fois : la
// liste répond à la commande `LOOKS`, en morceaux par représentant croissant,
// puis le verdict. Ensuite, les looks que le serveur annonce ouverts arrivent
// SANS DEMANDE : avant le verdict d'un geste, avant celui d'une ouverture
// (ceux qu'un autre compte de jeu a vus s'ouvrir entre-temps), ou seuls, quand
// le staff lance son rattrapage.
//
// ⚠ ELLE N'EST SUIVIE QUE PENDANT QUE LA SESSION TIENT L'ARMURERIE : la rendre
// l'oublie, et la prochaine demande la renvoie entière.
//
// LA GARDE-ROBE (règle `kArmoryWardrobe`) : un look débloqué se porte à une
// place de costume sans équiper d'objet, et se débloque en liant au compte un
// costume rangé. Une session qui l'a annoncée dans sa demande reçoit, dans
// chaque entrée, où le personnage peut le porter, puis l'état porté
// (`ReceiveWorn`) avant le verdict, et de nouveau à chaque changement.

// Les drapeaux d'une entrée de la liste, aux valeurs du fil. Les quatre
// derniers ne se posent qu'à une session qui a annoncé la garde-robe.
inline constexpr std::uint8_t kArmoryLookAcquiredFlag = 0x01;
inline constexpr std::uint8_t kArmoryLookGarmentFlag = 0x02;
// Le personnage connecté peut le porter : un de ses costumes permet son job.
// Une photo prise à la demande : le verdict du port et l'état porté font foi.
inline constexpr std::uint8_t kArmoryLookWearableFlag = 0x04;
// Les étages d'une coiffe, ceux de ses costumes réunis.
inline constexpr std::uint8_t kArmoryLookTopFlag = 0x08;
inline constexpr std::uint8_t kArmoryLookMidFlag = 0x10;
inline constexpr std::uint8_t kArmoryLookLowFlag = 0x20;

// LES PLACES DE LA GARDE-ROBE, aux valeurs du fil : le rang du bit
// d'emplacement à l'étage Costume des sets.
enum class ArmoryLookPlace : std::uint8_t { kLow = 0, kGarment = 2, kTop = 8, kMid = 9 };
// Dans l'ordre où la fenêtre les montre.
inline constexpr std::array<ArmoryLookPlace, 4> kArmoryLookPlaces = {
    ArmoryLookPlace::kTop, ArmoryLookPlace::kMid, ArmoryLookPlace::kLow, ArmoryLookPlace::kGarment};
// La valeur du fil est-elle une place ?
[[nodiscard]] bool ArmoryLookPlaceKnown(std::uint32_t value) noexcept;

struct ArmoryLook {
  // L'objet qui représente le look : il donne son nom et son icône.
  std::uint32_t item_id = 0;
  // Le numéro de sprite que portent ses costumes ; zéro sans sprite.
  std::uint16_t sprite = 0;
  // DÉBLOQUÉ par le compte Moonlight.
  bool acquired = false;
  // Une cape ; une coiffe sinon.
  bool garment = false;
  // LA GARDE-ROBE : le job du personnage connecté le permet, et les étages
  // d'une coiffe. Faux sans garde-robe annoncée.
  bool wearable = false;
  bool at_top = false;
  bool at_mid = false;
  bool at_low = false;
};

// LE LOOK SE PORTE-T-IL À CETTE PLACE ? Une cape à la place cape seule, une
// coiffe aux étages de ses costumes ; un look sans sprite nulle part. Le job
// ne se juge pas ici : voir `wearable`.
[[nodiscard]] bool ArmoryLookFits(const ArmoryLook& look, ArmoryLookPlace place) noexcept;

// Le drapeau d'une place de l'état porté : le look y est retenu, mais le job
// du personnage ne le permet plus, et il ne se montre pas.
inline constexpr std::uint8_t kArmoryWornHiddenJobFlag = 0x01;

// UNE PLACE DE L'ÉTAT PORTÉ. ⚠ LE LOOK ET LE TRANSMOG DU STYLISTE ne s'y
// tiennent jamais ensemble : le dernier geste l'emporte.
struct ArmoryWornPlace {
  ArmoryLookPlace place = ArmoryLookPlace::kTop;
  // Le représentant du look porté ; zéro : aucun.
  std::uint32_t look_item_id = 0;
  // La vue que le styliste pose à cette place ; zéro : aucune. Jamais à la
  // cape.
  std::uint32_t transmog = 0;
  bool hidden_job = false;
};

// UN MORCEAU DE LA LISTE, décodé.
struct ArmoryLookChunk {
  // Les looks du catalogue, et ceux que le compte a acquis.
  std::uint16_t total = 0;
  std::uint16_t acquired = 0;
  // Le rang, dans le catalogue, du premier look du morceau.
  std::uint16_t first = 0;
  std::vector<ArmoryLook> looks;
};

// DES LOOKS QUI VIENNENT DE S'OUVRIR, d'un geste ou non, décodés : leurs
// représentants, et le compte des acquis après eux.
struct ArmoryLooksOpened {
  std::uint16_t acquired = 0;
  std::vector<std::uint32_t> item_ids;
};

class ArmoryLooks {
 public:
  // UN MORCEAU DE LA LISTE. Le rang zéro en commence une, qui remplace celle
  // d'avant ; les suivants s'y ajoutent dans l'ordre. La liste est ENTIÈRE
  // quand le dernier morceau atteint le total.
  //
  // ⚠ UN MORCEAU QUI NE SUIT PAS — un rang sauté, un total qui change, un
  // représentant qui ne croît pas, un morceau au-delà du total — ROMPT LA
  // LISTE : elle s'oublie, et seule une nouvelle demande la répare. Une liste à
  // moitié reçue passerait pour la collection entière.
  void ReceiveChunk(const ArmoryLookChunk& chunk);

  // DES LOOKS VIENNENT DE S'OUVRIR. Ignoré sans liste : rien n'est suivi. Un
  // représentant que la liste ne connaît pas est ignoré.
  void ReceiveOpened(const ArmoryLooksOpened& opened);

  // LE VERDICT DE LA DEMANDE. Réussi alors que la liste n'est pas entière, il
  // la dit ROMPUE : le serveur a fini d'envoyer.
  void ReceiveVerdict(bool done);

  // 🔴 L'ÉTAT PORTÉ, ENTIER : il REMPLACE celui d'avant, et une place qu'il ne
  // décrit pas n'a ni look ni transmog. Ignoré sans liste, comme les
  // ouvertures.
  void ReceiveWorn(std::vector<ArmoryWornPlace> worn);

  // Tout s'oublie, sauf la révision.
  void Forget();

  // Par représentant croissant.
  [[nodiscard]] std::span<const ArmoryLook> looks() const noexcept { return looks_; }
  [[nodiscard]] const ArmoryLook* Find(std::uint32_t item_id) const;

  // L'ÉTAT PORTÉ, par place croissante ; vide tant qu'il n'est pas venu.
  [[nodiscard]] std::span<const ArmoryWornPlace> worn() const noexcept { return worn_; }
  // La place décrite, ou rien : ni look ni transmog.
  [[nodiscard]] const ArmoryWornPlace* WornAt(ArmoryLookPlace place) const;
  // L'ÉTAT PORTÉ EST VENU depuis la dernière liste.
  [[nodiscard]] bool worn_known() const noexcept { return worn_known_; }

  // LA LISTE ARRIVE : son premier morceau est là, pas son dernier.
  [[nodiscard]] bool receiving() const noexcept { return receiving_; }
  // LA LISTE EST ENTIÈRE, et les ouvertures la tiennent à jour.
  [[nodiscard]] bool complete() const noexcept { return complete_; }
  // LA DERNIÈRE LISTE S'EST ROMPUE.
  [[nodiscard]] bool broken() const noexcept { return broken_; }

  // Ce que le serveur a compté : le catalogue, et les looks acquis. La vue
  // recompte depuis la liste ; ces deux-là ne servent qu'à vérifier.
  [[nodiscard]] int total() const noexcept { return total_; }
  [[nodiscard]] int acquired() const noexcept { return acquired_; }

  // CHANGE À CHAQUE MORCEAU, OUVERTURE, ÉTAT PORTÉ, RUPTURE OU OUBLI. Ne
  // revient jamais en arrière.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

 private:
  void Break();

  std::vector<ArmoryLook> looks_;
  std::vector<ArmoryWornPlace> worn_;
  bool worn_known_ = false;
  std::uint32_t revision_ = 0;
  int total_ = 0;
  int acquired_ = 0;
  bool receiving_ = false;
  bool complete_ = false;
  bool broken_ = false;
};

}  // namespace ro::sim
