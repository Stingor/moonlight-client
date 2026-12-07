#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "ro/formats/image.h"
#include "ro/render/actor_vignette.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_frame.h"

#include "items/armory_mannequins.h"

namespace moonclient {

// LA DIRECTION DE FACE, celle des mannequins des sets : zéro est la face tournée
// vers nous, et le tour se fait dans le sens des aiguilles d'une montre.
inline constexpr std::size_t kArmoryMannequinFacing = 0;

// LA POSE D'UN MANNEQUIN : tourné vers `direction` — de face par défaut —, à
// l'échelle un dans la boîte `kArmoryMannequin*Pixels`, ses pieds au bas ; en
// garde quand il tient une arme ou un bouclier — le jeu ne les montre pas au
// repos —, au repos sinon.
//
// 🔴 À L'ÉCHELLE UN, comme la silhouette de la fenêtre d'équipement : les
// cartes sont côte à côte, et un set à grand chapeau ne doit pas rapetisser son
// porteur à côté d'un set nu. Ce qui dépasse la boîte est coupé.
//
// ⚠ LE CORPS EST FIGÉ SUR L'IMAGE ZÉRO : sur un joueur, les images de
// l'attente sont les directions de la tête. Ce qu'il porte garde son horloge
// propre, au temps de la pose : une coiffe animée n'avance que si l'on repeint
// la pose à un autre instant — voir `ArmoryMannequinCanvas::Animate`.
[[nodiscard]] ro::render::ActorVignette::Pose ArmoryMannequinPose(
    const ro::render::ActorLook& look, std::size_t direction = kArmoryMannequinFacing);

// LA PIÈCE MONTRE-T-ELLE UN CALQUE qui se dessine, à une image au moins de
// `animation` vue vers `direction` ? Une action que son ACT ne porte pas ne
// montre rien.
[[nodiscard]] bool ArmoryPieceShows(const ro::render::ActorPiece& piece, std::size_t animation,
                                    std::size_t direction);

// LES POSES OÙ SE MONTRE UNE COIFFE OU UNE CAPE QUE `animation` CACHE, dans
// l'ordre où on les essaie : assise d'abord, morte ensuite.
inline constexpr std::array<std::size_t, 2> kArmoryMannequinFallbackAnimations = {
    ro::render::kAnimationSit, ro::render::kAnimationDie};

// L'ANIMATION OÙ CE QUE `outfit` PORTE SE MONTRE, vue vers `direction` :
// `animation` elle-même, sauf si une coiffe ou une cape n'y a aucune image dont
// un calque se dessine — un costume fait pour la pose assise ou couchée du
// joueur. C'est alors la première de `kArmoryMannequinFallbackAnimations` où
// cette pièce se montre. Une pièce qui ne se montre nulle part ne change rien.
[[nodiscard]] std::size_t ArmoryMannequinShownAnimation(const ro::render::ActorOutfit& outfit,
                                                        std::size_t animation,
                                                        std::size_t direction);

// LA POSE DU MANNEQUIN que `outfit` habille : celle d'au-dessus, dans
// `ArmoryMannequinShownAnimation`. Le corps et la tête prennent la pose avec ce
// qu'il porte : assis sur l'image zéro du regard droit, mort sur la DERNIÈRE
// image du corps, celle où il est à terre. Ce qu'il porte garde son horloge
// propre.
[[nodiscard]] ro::render::ActorVignette::Pose ArmoryMannequinPose(
    const ro::render::ActorOutfit& outfit, const ro::render::ActorLook& look,
    std::size_t direction = kArmoryMannequinFacing);

// LE MANNEQUIN ÉCRASÉ EN IMAGE, sans carte graphique : ce que la toile du jeu
// téléverse, pour le regarder hors du jeu. Vide sans corps à montrer.
[[nodiscard]] ro::formats::Image DrawArmoryMannequin(
    ro::render::ActorWardrobe& wardrobe, const ro::render::ActorLook& look,
    std::size_t direction = kArmoryMannequinFacing);

// LA TOILE DU JEU : une vignette d'acteur tournée vers `direction`, et sa
// texture.
//
// ⚠ LA GARDE-ROBE NE SERT QU'À PEINDRE : elle doit vivre tant que la toile
// peint, mais une toile qui ne peint plus peut lui survivre, avec sa texture.
// Sa destruction ne la touche pas.
[[nodiscard]] std::unique_ptr<ArmoryMannequinCanvas> MakeVignetteMannequinCanvas(
    ro::render::ActorWardrobe& wardrobe, std::size_t direction = kArmoryMannequinFacing);

}  // namespace moonclient
