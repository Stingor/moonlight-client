#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "ro/formats/act.h"
#include "ro/formats/spr.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/sprite_renderer.h"
#include "ro/sim/survivors_run.h"
#include "ro/vfs/vfs.h"

#include "survivors/horde_poses.h"

// LES ÉTOILES DES ÉTOURDIS : au-dessus de chaque monstre que l'étourdissement
// tient (`SurvivorsFoe::stun_until_step`), le sprite d'étourdissement du
// client, `kStunStarsRiseUnits` au-dessus de ses pieds, en boucle à sa cadence.
//
// 🔴 RIEN N'ENTRE DANS LA SIMULATION : l'état y est déjà, et ce n'en est que le
// dessin.
namespace moonclient {

class ArenaStunStars {
 public:
  // Le sol sous une position en cases continues.
  using GroundOfCell = std::function<glm::vec3(glm::vec2)>;

  // ⚠ LE VFS DOIT SURVIVRE AUX ÉTOILES : le sprite s'y lit à la première
  // demande.
  explicit ArenaStunStars(ro::vfs::Vfs& vfs) : vfs_(&vfs) {}

  // LES ÉTOILES DE CETTE IMAGE, sur les monstres posés (`poses`) qu'un
  // étourdissement tient, à `now_ms` de l'horloge de présentation.
  void Compose(const ro::sim::SurvivorsField& field, std::span<const HordePose> poses,
               const GroundOfCell& ground_of, std::uint32_t now_ms);

  [[nodiscard]] std::span<const ro::render::DrawnActor> drawn() const noexcept { return drawn_; }

 private:
  // Le sprite, lu une fois ; faux s'il ne se lit pas, et l'on ne réessaie pas.
  [[nodiscard]] bool Loaded();

  ro::vfs::Vfs* vfs_ = nullptr;
  bool tried_ = false;
  std::optional<ro::formats::SprSprite> sprite_;
  std::optional<ro::formats::ActAnimation> animation_;
  // Une composition par étourdi dessiné : `drawn_` en garde l'adresse.
  std::vector<ro::render::ComposedActor> frames_;
  std::vector<ro::render::DrawnActor> drawn_;
  std::vector<std::uint32_t> stunned_serials_;
};

}  // namespace moonclient
