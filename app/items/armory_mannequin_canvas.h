#pragma once

#include <cstddef>
#include <memory>

#include "ro/formats/image.h"
#include "ro/render/actor_vignette.h"
#include "ro/render/actor_wardrobe.h"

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
// ⚠ FIGÉE SUR L'IMAGE ZÉRO : sur un joueur, les images de l'attente sont les
// directions de la tête. Une image de galerie ne se repeint pas à chaque image
// de jeu : une coiffe animée y reste à sa première image.
[[nodiscard]] ro::render::ActorVignette::Pose ArmoryMannequinPose(
    const ro::render::ActorLook& look, std::size_t direction = kArmoryMannequinFacing);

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
