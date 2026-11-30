#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "ro/render/effect_node_pool.h"
#include "ro/render/flame.h"

// LES FLAMMES CALCULÉES DE LA TROUPE : les nœuds qui se dessinent en flamme et
// non en sprite — ceux des torches, voir `ro/render/flame.h`.
//
// Un tel nœud vit comme les autres : il a sa vie, son semeur, son porteur, et
// la porte de dessin le juge. À la composition il ne rend ni image ni quad ; il
// dit seulement « une flamme brûle ici », et ceci en fait la flamme de
// l'image.
namespace moonclient {

class EffectNodeFlames {
 public:
  // Oublie ce que les nœuds de l'image précédente demandaient.
  void BeginFrame() { burning_.clear(); }

  // PREND LE NŒUD S'IL SE DESSINE EN FLAMME, au poids `weight` du tic courant.
  // Faux pour tout autre, que l'appelant compose alors comme d'habitude.
  bool Take(const ro::render::PooledEffectNode& pooled, float weight);

  // Fait vivre les flammes jusqu'à `now_ms` de ce que les nœuds ont demandé.
  void EndFrame(std::uint32_t now_ms) { lit_.Step(burning_, now_ms); }

  // Les flammes à peindre depuis le dernier `EndFrame`.
  [[nodiscard]] std::span<const ro::render::DrawnFlame> drawn() const noexcept {
    return lit_.drawn();
  }

  // La troupe s'oublie, ou le monde se déplace : voir `EffectNodesInPlay`.
  void Forget();
  void Shift(glm::vec3 world_delta) { lit_.Shift(world_delta); }

 private:
  std::vector<ro::render::BurningFlame> burning_;
  ro::render::LitFlames lit_;
};

}  // namespace moonclient
