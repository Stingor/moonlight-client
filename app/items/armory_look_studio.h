#pragma once

#include <cstddef>
#include <functional>
#include <memory>

#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_catalog.h"
#include "ro/vfs/vfs.h"

#include "items/armory_mannequins.h"

namespace moonclient {

// L'ATELIER DES PANTINS DE LOOKS : une garde-robe à eux seuls, et les toiles
// qui y peignent.
//
// 🔴 UNE GARDE-ROBE GARDE CHAQUE TENUE QU'ELLE A COMPOSÉE, et les sprites
// qu'elle a lus, jusqu'à sa destruction. Celle du jeu habille les acteurs de la
// carte et vit toute la partie : y peindre le catalogue — près de trois mille
// costumes — l'enflerait d'autant, pour des tenues que personne ne revoit.
// L'atelier en a donc une à lui, que le cache des pantins crée au premier
// pantin, renouvelle au-delà d'un nombre de peintures et détruit quand
// l'onglet ne se dessine plus. Voir `ArmoryLookVignettes`.
class ArmoryLookStudio {
 public:
  ArmoryLookStudio() = default;
  virtual ~ArmoryLookStudio() = default;
  ArmoryLookStudio(const ArmoryLookStudio&) = delete;
  ArmoryLookStudio& operator=(const ArmoryLookStudio&) = delete;
  ArmoryLookStudio(ArmoryLookStudio&&) = delete;
  ArmoryLookStudio& operator=(ArmoryLookStudio&&) = delete;

  // UNE TOILE NEUVE, tournée vers `direction`, qui peint dans la garde-robe
  // de l'atelier.
  //
  // ⚠ ELLE PEUT SURVIVRE À L'ATELIER, sans plus jamais peindre : elle garde
  // alors sa texture, et sa destruction ne touche pas la garde-robe morte.
  [[nodiscard]] virtual std::unique_ptr<ArmoryMannequinCanvas> MakeCanvas(
      std::size_t direction) = 0;
};

using ArmoryLookStudioMaker = std::function<std::unique_ptr<ArmoryLookStudio>()>;

// UNE TOILE QUI PEINT DANS CETTE GARDE-ROBE, tournée vers une direction :
// `MakeVignetteMannequinCanvas` dans le jeu, une image sans carte graphique au
// banc.
using ArmoryLookCanvasMaker = std::function<std::unique_ptr<ArmoryMannequinCanvas>(
    ro::render::ActorWardrobe& wardrobe, std::size_t direction)>;

// L'ATELIER ORDINAIRE : une garde-robe neuve, qui lit `vfs` et se fait sur
// une copie de `catalog`, SANS LES TAILLES D'OFFICE des créatures — un pantin
// est un joueur. `vfs` doit vivre plus longtemps que lui.
[[nodiscard]] std::unique_ptr<ArmoryLookStudio> MakeWardrobeLookStudio(
    ro::vfs::Vfs& vfs, const ro::render::SpriteCatalog& catalog, ArmoryLookCanvasMaker make_canvas);

// LE CATALOGUE D'UN ATELIER : les tables de sprites seules, SANS LA TABLE DES
// OBJETS. Le rendu n'y lit que l'apparence d'une arme ou d'un bouclier et la
// ressource d'un objet au sol ; un pantin n'a que son corps et un costume, que
// les tables de sprites suffisent à dessiner.
//
// 🔴 CHAQUE GARDE-ROBE COPIE SON CATALOGUE, et la table des objets — leurs
// noms et leurs descriptions — en est presque tout le poids : la copier à
// chaque atelier gèlerait l'onglet à chaque renouvellement.
[[nodiscard]] ro::render::SpriteCatalog ArmoryLookStudioCatalog(
    const ro::render::SpriteCatalog& full);

// LA FABRIQUE D'ATELIERS ORDINAIRES : le catalogue réduit se tire de `full`
// au premier atelier, une fois pour toutes, et chaque atelier en copie la
// réduction. `vfs` et `full` doivent vivre plus longtemps qu'elle.
[[nodiscard]] ArmoryLookStudioMaker WardrobeLookStudioMaker(ro::vfs::Vfs& vfs,
                                                            const ro::render::SpriteCatalog& full,
                                                            ArmoryLookCanvasMaker make_canvas);

}  // namespace moonclient
