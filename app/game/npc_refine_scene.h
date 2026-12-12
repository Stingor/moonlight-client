#pragma once

// LA MISE EN SCÈNE DE L'AFFINAGE PAR PNJ : l'état que montre la fenêtre, l'image
// de son fond animé, et les sons qu'elle doit jouer. Pure : l'instant vient de
// l'appelant, et rien n'est joué ici.
//
// Un état avance d'une image tous les cent millisecondes au plus, une seule par
// appel. L'attente tourne en boucle, la pièce prête s'arrête sur sa dernière
// image ; le travail s'achève sur le son du résultat et passe à l'état du
// résultat, qui boucle sur ses dernières images.
//
// 🔴 LE TRAVAIL COMMENCE À LA RÉCEPTION DU RÉSULTAT : il met en scène un
// résultat connu, et ne retarde rien de ce que le serveur a fait.

#include <cstdint>
#include <string>

#include "ro/ui/npc_refine_window.h"

namespace moonclient {

// Les sons que l'image a déclenchés, dans l'ordre où ils sonnent.
struct NpcRefineCues {
  bool hammer_first = false;
  bool hammer_second = false;
  bool success = false;
  bool failure = false;
  // Le travail vient de s'achever : l'état du résultat commence.
  bool work_over = false;
};

// Les quatre sons, sous le dossier des sons du jeu.
inline constexpr const char* kRefineHammerFirstSound = "effect\\refine\\bs_refine_1.wav";
inline constexpr const char* kRefineHammerSecondSound = "effect\\refine\\bs_refine_2.wav";
inline constexpr const char* kRefineSuccessSound = "effect\\refine\\bs_refine_success.wav";
inline constexpr const char* kRefineFailureSound = "effect\\refine\\bs_refine_failed.wav";

class NpcRefineScene {
 public:
  [[nodiscard]] ro::ui::RefinePhase phase() const noexcept { return phase_; }
  [[nodiscard]] int frame() const noexcept { return frame_; }
  // L'état qui suivra le travail.
  [[nodiscard]] ro::ui::RefinePhase outcome() const noexcept { return outcome_; }

  // Passe à cet état, première image. ⚠ PAS AU TRAVAIL : voir `Work`.
  void Enter(ro::ui::RefinePhase phase, std::uint32_t now_ms) noexcept;
  // Le résultat est arrivé : le travail commence, puis cet état.
  void Work(ro::ui::RefinePhase outcome, std::uint32_t now_ms) noexcept;
  // Une image de plus si son temps est venu.
  [[nodiscard]] NpcRefineCues Advance(std::uint32_t now_ms) noexcept;

 private:
  ro::ui::RefinePhase phase_ = ro::ui::RefinePhase::kWait;
  ro::ui::RefinePhase outcome_ = ro::ui::RefinePhase::kWait;
  int frame_ = 0;
  std::uint32_t frame_since_ms_ = 0;
};

// LE FOND DE CET ÉTAT À CETTE IMAGE, sous le dossier d'interface. `blessing_asked`
// : la proposition exige de la bénédiction ; `blessing_used` : elle est cochée.
[[nodiscard]] std::string NpcRefineBackground(ro::ui::RefinePhase phase, int frame,
                                              bool blessing_asked, bool blessing_used);

}  // namespace moonclient
