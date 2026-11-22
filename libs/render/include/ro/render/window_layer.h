#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ro/formats/act.h"
#include "ro/formats/image.h"
#include "ro/formats/spr.h"

namespace ro::render {

// ── UN .act PEINT DANS UNE FENÊTRE DU JEU ──────────────────────────────────
//
// Une fenêtre ne compose pas un .act comme le monde compose un acteur : chaque
// calque y tombe par son COIN haut-gauche, à sa taille d'image, sans teinte,
// sans échelle ni rotation — seul le miroir le retourne.

// Le coin haut-gauche d'un calque, en pixels, depuis l'origine de son image
// d'animation.
struct WindowLayerCorner {
  std::int32_t x = 0;
  std::int32_t y = 0;
};

// LE COIN D'UN CALQUE, tel que le jeu le range en lisant le .act : dès la 2.0,
// l'écart moins la moitié ARRONDIE VERS LE HAUT de la taille mise à l'échelle,
// ramené à l'échelle un et tronqué vers zéro. La taille est celle que le calque
// déclare (2.5), sinon celle de son image ; avant la 2.0, l'écart reste tel
// quel. Vide pour une échelle nulle, ou un coin hors de portée.
[[nodiscard]] std::optional<WindowLayerCorner> LayerCornerOf(const formats::ActLayer& layer,
                                                             std::int32_t act_version,
                                                             std::int32_t image_width,
                                                             std::int32_t image_height) noexcept;

// Pose `source` dans `into`, son coin haut-gauche en (left, top), par
// recouvrement alpha, sans teinte. Ce qui dépasse est coupé.
//
// ⚠ LE MIROIR RETOURNE LA PARTIE VISIBLE, et non l'image entière : la colonne
// posée le plus à gauche montre la dernière colonne que la coupe laisse.
void BlitLayerImage(formats::Image& into, const formats::Image& source, std::int32_t left,
                    std::int32_t top, bool mirrored);

// LES IMAGES D'UNE ACTION, chacune sur une toile de `width` × `height` pixels
// transparente : chaque calque tombe par son coin, compté depuis le CENTRE de la
// toile (la moitié entière de chaque côté). Ce qui dépasse est coupé. Une image
// au-delà de la dernière n'existe pas : l'appelant la borne.
//
// Vide quand l'action manque.
[[nodiscard]] std::vector<formats::Image> ComposeWindowAction(
    const formats::SprSprite& sprite, const formats::ActAnimation& animation,
    std::size_t action_index, std::int32_t width, std::int32_t height);

}  // namespace ro::render
