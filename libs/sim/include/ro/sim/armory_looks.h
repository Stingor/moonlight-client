#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ro::sim {

// LA COLLECTION DE LOOKS DE L'ARMURERIE : le catalogue des costumes du serveur,
// et ceux que le compte Moonlight a acquis.
//
// UN LOOK EST UNE APPARENCE, PAS UN OBJET : les costumes qui portent le même
// sprite font un seul look, désigné par l'objet qui le REPRÉSENTE — le plus
// petit numéro du groupe. Un costume sans sprite est un look à lui seul. Un
// look est acquis dès qu'une pièce qui le porte a été rangée une fois dans
// l'armurerie, et il le reste.
//
// 🔴 LE SERVEUR NE L'ENVOIE QU'À UNE SESSION QUI L'A DEMANDÉE une fois : la
// liste répond à la commande `LOOKS`, en morceaux par représentant croissant,
// puis le verdict. Ensuite, les looks qui s'ouvrent arrivent SANS DEMANDE, et
// pas seulement après un geste : avant le verdict d'un geste qui en ouvre,
// avant celui d'une ouverture (ceux qu'un autre compte de jeu a ouverts
// entre-temps), ou seuls, quand le staff lance son rattrapage.
//
// ⚠ ELLE N'EST SUIVIE QUE PENDANT QUE LA SESSION TIENT L'ARMURERIE : la rendre
// l'oublie, et la prochaine demande la renvoie entière.

// Les drapeaux d'une entrée de la liste, aux valeurs du fil.
inline constexpr std::uint8_t kArmoryLookAcquiredFlag = 0x01;
inline constexpr std::uint8_t kArmoryLookGarmentFlag = 0x02;

struct ArmoryLook {
  // L'objet qui représente le look : il donne son nom et son icône.
  std::uint32_t item_id = 0;
  // Le numéro de sprite que portent ses costumes ; zéro sans sprite.
  std::uint16_t sprite = 0;
  bool acquired = false;
  // Une cape ; une coiffe sinon, qui tient les trois étages.
  bool garment = false;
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

  // Tout s'oublie, sauf la révision.
  void Forget();

  // Par représentant croissant.
  [[nodiscard]] std::span<const ArmoryLook> looks() const noexcept { return looks_; }
  [[nodiscard]] const ArmoryLook* Find(std::uint32_t item_id) const;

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

  // CHANGE À CHAQUE MORCEAU, OUVERTURE, RUPTURE OU OUBLI. Ne revient jamais en
  // arrière.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

 private:
  void Break();

  std::vector<ArmoryLook> looks_;
  std::uint32_t revision_ = 0;
  int total_ = 0;
  int acquired_ = 0;
  bool receiving_ = false;
  bool complete_ = false;
  bool broken_ = false;
};

}  // namespace ro::sim
