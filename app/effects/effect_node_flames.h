#pragma once

#include <cstdint>
#include <span>
#include <utility>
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

// L'ÉCART AU SOL, en unités du monde, sous lequel un nœud prend le réglage d'une
// flamme de la carte : bien moins qu'une case, bien plus que l'arrondi d'une
// conversion de repère.
inline constexpr float kFlameLookReachWorld = 1.0F;

class EffectNodeFlames {
 public:
  // Oublie ce que les nœuds de l'image précédente demandaient.
  void BeginFrame() { burning_.clear(); }

  // PREND LE NŒUD S'IL SE DESSINE EN FLAMME, au poids `weight` du tic courant.
  // Faux pour tout autre, que l'appelant compose alors comme d'habitude.
  bool Take(const ro::render::PooledEffectNode& pooled, float weight);

  // LE DESSIN QUE L'ÉDITEUR A DONNÉ AUX FLAMMES DE LA CARTE, à leur place dans
  // NOTRE repère : un nœud qui brûle à moins de `kFlameLookReachWorld` au sol
  // de l'une prend son réglage, les autres gardent la flamme ordinaire.
  //
  // ⚠ AU SOL SEULEMENT : le nœud se dresse au-dessus de son objet, à la hauteur
  // que le patron lui donne.
  void SetLooks(std::vector<ro::render::PlacedFlameLook> looks) { looks_ = std::move(looks); }

  // Fait vivre les flammes jusqu'à `now_ms` de ce que les nœuds ont demandé.
  void EndFrame(std::uint32_t now_ms) { lit_.Step(burning_, now_ms); }

  // Les flammes à peindre depuis le dernier `EndFrame`.
  [[nodiscard]] std::span<const ro::render::DrawnFlame> drawn() const noexcept {
    return lit_.drawn();
  }

  // La troupe s'oublie, ou le monde se déplace : voir `EffectNodesInPlay`.
  void Forget();
  void Shift(glm::vec3 world_delta) {
    lit_.Shift(world_delta);
    for (ro::render::PlacedFlameLook& placed : looks_) {
      placed.position += world_delta;
    }
  }

 private:
  [[nodiscard]] ro::mapedit::FlameLook LookAt(glm::vec3 place) const;

  std::vector<ro::render::PlacedFlameLook> looks_;
  std::vector<ro::render::BurningFlame> burning_;
  ro::render::LitFlames lit_;
};

}  // namespace moonclient
