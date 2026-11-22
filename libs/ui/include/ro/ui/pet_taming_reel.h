#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ro::ui {

// ── LA MACHINE À SOUS DE LA CAPTURE ────────────────────────────────────────
//
// Elle s'ouvre sur le monstre visé, la bobine tournant à pleine vitesse. Le
// joueur la clique : le levier tombe, la demande part — une seule fois —, et la
// bobine ralentit d'un cran à chaque tour. La réponse du serveur la fait tourner
// à sept pas par image jusqu'à son issue — l'image 7 dit « Success », la 3
// « Failure » —, et elle se ferme deux secondes après s'y être arrêtée.
//
// 🔴 ELLE AVANCE D'UN PAS PAR IMAGE PRÉSENTÉE, et non au temps écoulé : le jeu
// la fait progresser à chaque dessin, au rythme de l'écran. `Step` est ce
// dessin ; l'appelant le cadence. Seule la fermeture se compte en millisecondes.
//
// ⚠ AVANT LE CLIC, LA BOBINE N'A PAS D'ISSUE et la fenêtre ne se ferme jamais
// d'elle-même.

// Les deux actions du .act que la machine montre : la bobine et son levier au
// repos, puis la bobine seule, levier tiré.
inline constexpr std::size_t kTamingIdleAction = 0;
inline constexpr std::size_t kTamingPulledAction = 1;
// Les images où la bobine s'arrête.
inline constexpr std::size_t kTamingSuccessFrame = 7;
inline constexpr std::size_t kTamingFailureFrame = 3;
// Le temps que la machine reste ouverte une fois arrêtée.
inline constexpr std::uint32_t kTamingLingerMs = 2000;

// L'image à montrer : l'action, et son rang dans l'action.
struct TamingReelShown {
  std::size_t action = kTamingIdleAction;
  std::size_t frame = 0;

  friend bool operator==(const TamingReelShown&, const TamingReelShown&) = default;
};

class PetTamingReel {
 public:
  // Ouvre la machine sur ce monstre, à son état de départ.
  void Open(std::uint32_t target_id) noexcept;
  void Close() noexcept { open_ = false; }

  [[nodiscard]] bool open() const noexcept { return open_; }
  [[nodiscard]] std::uint32_t target_id() const noexcept { return target_id_; }

  // Le clic sur la machine. Vrai UNE SEULE FOIS par ouverture : c'est alors que
  // la demande de capture doit partir.
  [[nodiscard]] bool Pull() noexcept;

  // La réponse du serveur : l'issue sur laquelle la bobine s'arrêtera.
  void Settle(bool caught) noexcept;

  // UN PAS, celui d'une image présentée : la fermeture due d'abord, puis l'image
  // dessinée et l'avance de la bobine. `frame_counts` donne le nombre d'images
  // de chaque action du .act. Rend l'image dessinée à ce pas, rien une fois la
  // machine fermée.
  [[nodiscard]] std::optional<TamingReelShown> Step(std::uint32_t now_ms,
                                                    std::span<const std::size_t> frame_counts);

 private:
  bool open_ = false;
  std::uint32_t target_id_ = 0;
  // Le nombre de pas que chaque image dure.
  int delay_ = 1;
  std::size_t action_ = kTamingIdleAction;
  int tick_ = 0;
  // L'image où la bobine doit s'arrêter, ou -1 tant qu'elle n'en a pas.
  int stop_frame_ = -1;
  // Le ralentissement au-delà duquel la bobine ne s'arrête plus sur son image.
  int most_delay_ = 0;
  std::optional<std::uint32_t> stopped_since_ms_;
  bool pulled_ = false;
};

}  // namespace ro::ui
