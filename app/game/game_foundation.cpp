// LE SOCLE DE LA PARTIE ET LA PARTIE, construits, et la partie détruite : ce
// qu'elles tiennent de la coquille, et ce qu'elle lui rend. Voir
// `game/game_foundation.h`.

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>

#include "ro/render/actor_wardrobe.h"
#include "ro/ui/armory_window.h"

#include "game/game.h"
#include "game/game_settings.h"
#include "game/settings_profiles.h"
#include "game/survivors_mode.h"
#include "items/armory_desk.h"
#include "items/armory_look_studio.h"
#include "items/armory_mannequin_canvas.h"
#include "options/armory_options.h"
#include "options/option_pages.h"
#include "options/quick_cast_options.h"

namespace moonclient {

GameFoundation::GameFoundation(ClientShell& shell, ro::net::Connection link, ro::sim::World world,
                               const ro::net::ZoneTicket& ticket, std::string web_origin)
    : shell_(shell),
      client_root_(shell.client_root()),
      vfs_(&shell.vfs()),
      gl_(&shell.gl()),
      settings_(&shell.settings()),
      windows_(shell.windows()),
      interface_(&shell.interface()),
      pieces_(shell.pieces()),
      audio_(shell.audio()),
      link_(std::move(link)),
      world_(std::move(world)),
      ticket_(ticket),
      web_origin_(std::move(web_origin)),
      targeting_(shell.settings().options().targeting().settings()),
      quick_cast_(shell.settings().options().quick_cast().look()),
      screenshot_(shell.client_root()) {}

Game::Game(ClientShell& shell, ro::net::Connection link, ro::sim::World world,
           const ro::net::ZoneTicket& ticket, std::string web_origin)
    : GameFoundation(shell, std::move(link), std::move(world), ticket, std::move(web_origin)),
      music_(shell.music()),
      card_album_(shell.client_root()) {
  // L'ARMURERIE SE REFERME, SANS UN MOT AU SERVEUR : la session d'avant est
  // finie, et son verrou avec elle.
  pieces_.armory->Forget(windows_.armory, settings_->options().pages().armory->store_replaced());
  // L'ONGLET, LES TRIS ET LES FILTRES retrouvés du fichier, une fois par partie.
  settings_->options().pages().armory->Recall(*windows_.armory);
  // LES MANNEQUINS DES SETS se peignent dans la garde-robe, qui vit plus
  // longtemps que l'armurerie : voir l'ordre de `GamePieces`.
  pieces_.armory->SeeMannequinCanvas(
      [wardrobe = &*pieces_.wardrobe]() -> std::unique_ptr<ArmoryMannequinCanvas> {
        return wardrobe->has_value() ? MakeVignetteMannequinCanvas(**wardrobe) : nullptr;
      });
  // LES PANTINS DES LOOKS se peignent dans un atelier à eux, que l'onglet crée
  // et détruit : voir `ArmoryLookStudio`. Son catalogue se tire de celui de
  // la garde-robe du jeu, au premier atelier.
  pieces_.armory->SeeLookStudio(
      [wardrobe = &*pieces_.wardrobe, vfs = vfs_,
       make =
           std::optional<ArmoryLookStudioMaker>()]() mutable -> std::unique_ptr<ArmoryLookStudio> {
        if (!wardrobe->has_value()) {
          return nullptr;
        }
        if (!make.has_value()) {
          make = WardrobeLookStudioMaker(
              *vfs, (*wardrobe)->catalog(),
              [](ro::render::ActorWardrobe& studio_wardrobe, std::size_t direction) {
                return MakeVignetteMannequinCanvas(studio_wardrobe, direction);
              });
        }
        return (*make)();
      });
  // LEURS EFFETS DE CHAPEAU vivent sur un porteur factice posé sur la carte
  // du jeu, comme ceux de l'aperçu d'une pièce de la boutique.
  pieces_.armory->SeeLookEffectPainter(
      [this] { return MakeDollLookEffectPainter(*vfs_, world_, stage_); });
}

Game::~Game() {
  // Le rappel des profils de réglages désigne cette partie.
  settings_->profiles().AfterPose({});
  // L'arène de survivors habille ses corps par la garde-robe de la partie.
  survivors_mode_->Forget();
  // L'ARMURERIE SE REFERME AVEC LA PARTIE, sans un mot au serveur : la session
  // finit, et son verrou avec elle. Ses mannequins, l'atelier des pantins et
  // leurs textures partent maintenant, pas à la partie suivante.
  pieces_.armory->Forget(windows_.armory, settings_->options().pages().armory->store_replaced());
}

}  // namespace moonclient
