#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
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
// LE FONDU de la silhouette à la couleur.
inline constexpr std::uint32_t kArmoryRevealFadeMs = 1000;

struct ArmoryLookRevealed {
  std::uint32_t item_id = 0;
  // SON RANG D'ACQUISITION : le compte des looks acquis une fois celui-ci
  // ouvert. « Look 37 / 2 820 ».
  int rank = 0;
  // Quand le panneau l'a reçu : le fondu part de là.
  std::uint32_t revealed_ms = 0;
};

class ArmoryLookReveals {
 public:
  // DES LOOKS NEUFS. Seuls ceux d'une commande qui range entrent, dans
  // l'ordre de la trame, et un look déjà dans la file n'y entre pas deux fois.
  void Receive(const ro::sim::ArmoryLookNews& news, std::uint32_t now_ms);

  // LE JOUEUR L'A FERMÉ, ou la fenêtre s'est fermée : tout s'oublie.
  void Close() noexcept { revealed_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return revealed_.empty(); }
  // Ceux que le panneau montre, dans l'ordre d'arrivée.
  [[nodiscard]] std::span<const ArmoryLookRevealed> shown() const noexcept;
  // Tous, dans l'ordre d'arrivée : la phrase les nomme.
  [[nodiscard]] std::span<const ArmoryLookRevealed> all() const noexcept { return revealed_; }
  // Ceux qu'il ne montre pas : « +N looks ».
  [[nodiscard]] int more() const noexcept;

  // LA PART DU FONDU ÉCOULÉE, de 0 — la silhouette — à 1 — la couleur.
  [[nodiscard]] static float ColourOf(const ArmoryLookRevealed& look,
                                      std::uint32_t now_ms) noexcept;

 private:
  std::vector<ArmoryLookRevealed> revealed_;
};

}  // namespace moonclient
