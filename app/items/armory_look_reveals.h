#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ro/sim/armory.h"

namespace moonclient {

// LA RÉVÉLATION D'UN LOOK : le petit panneau que la fenêtre de l'armurerie
// montre, quel que soit l'onglet, quand un geste du joueur vient d'ouvrir un
// look. La vignette passe de la silhouette à la couleur, avec son nom et son
// rang dans la collection.
//
// 🔴 ELLE NE NAÎT QUE D'UN 0x0F85 REÇU pour un look NEUF pour le compte, en
// réponse à une commande qui RANGE (`ArmoryLookNews::by_storing`). Un look
// déjà acquis n'est pas relevé ; un look qu'un autre compte de jeu a ouvert
// arrive avant le verdict d'une ouverture, et un rattrapage du staff sans
// commande en vol : tous deux n'ont que leur phrase.
//
// La collection reste un album : la révélation ne fait que montrer.

// Les looks montrés côte à côte ; au-delà, le panneau les compte.
inline constexpr std::size_t kArmoryRevealShown = 4;
// LES LOOKS QUE LA FILE GARDE, nom compris. Au-delà, elle ne fait que les
// compter : un lot qui en ouvre des centaines ne la fait pas enfler.
inline constexpr std::size_t kArmoryRevealHeld = 64;
// LE FONDU de la silhouette à la couleur.
inline constexpr std::uint32_t kArmoryRevealFadeMs = 1000;

struct ArmoryLookRevealed {
  std::uint32_t item_id = 0;
  // SON RANG D'ACQUISITION : le compte des looks acquis une fois celui-ci
  // ouvert. « Look 37 / 2 820 ».
  int rank = 0;
  // Quand le panneau l'a reçu : le fondu part de là.
  std::uint32_t revealed_ms = 0;
  // Son nom, composé à l'entrée : la phrase le relit sans le refaire.
  std::string name;
};

class ArmoryLookReveals {
 public:
  // DES LOOKS NEUFS. Seuls ceux d'une commande qui range entrent, dans
  // l'ordre de la trame, et un look déjà dans la file n'y entre pas deux fois.
  // `names` : le nom de chacun, dans l'ordre de `news.item_ids`.
  void Receive(const ro::sim::ArmoryLookNews& news, std::span<const std::string> names,
               std::uint32_t now_ms);

  // LE JOUEUR L'A FERMÉ, ou la fenêtre s'est fermée : tout s'oublie.
  void Close() noexcept;

  [[nodiscard]] bool empty() const noexcept { return revealed_.empty(); }
  // Ceux que le panneau montre, dans l'ordre d'arrivée.
  [[nodiscard]] std::span<const ArmoryLookRevealed> shown() const noexcept;
  // Ceux que la file garde, dans l'ordre d'arrivée : la phrase les nomme.
  [[nodiscard]] std::span<const ArmoryLookRevealed> all() const noexcept { return revealed_; }
  // Ceux qu'elle n'a fait que compter, au-delà de `kArmoryRevealHeld`.
  [[nodiscard]] std::size_t untold() const noexcept { return untold_; }
  // Ceux qu'il ne montre pas, comptés compris : « +N looks ».
  [[nodiscard]] int more() const noexcept;
  // CHANGE À CHAQUE ENTRÉE ET À LA FERMETURE : la phrase ne se recompose
  // qu'alors.
  [[nodiscard]] std::uint32_t revision() const noexcept { return revision_; }

  // LA PART DU FONDU ÉCOULÉE, de 0 — la silhouette — à 1 — la couleur.
  [[nodiscard]] static float ColourOf(const ArmoryLookRevealed& look,
                                      std::uint32_t now_ms) noexcept;

 private:
  std::vector<ArmoryLookRevealed> revealed_;
  std::size_t untold_ = 0;
  std::uint32_t revision_ = 0;
};

}  // namespace moonclient
