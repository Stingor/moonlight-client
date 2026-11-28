#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

#include <glm/glm.hpp>

#include "ro/sim/survivors_geometry.h"
#include "ro/sim/survivors_rules.h"
#include "ro/sim/survivors_run.h"

#include "effects/effect_node_view.h"

namespace moonclient {

// LES TRAITS DE DÉVOTION DE L'ARÈNE : un par héros que protège un coéquipier
// (`ro::sim::DevotionGuardOf`), tendu du protecteur vers lui — l'effet 232 du
// client, le tube qui suit les deux corps. C'est la seule façon de lire qui est
// protégé.
//
// Le trait vit tant que la paire tient : il s'éteint quand le protégé tombe,
// sort de portée, ou change de protecteur, et un nouveau se tend.
class ArenaDevotionLinks {
 public:
  using GroundOf = std::function<glm::vec3(ro::sim::FieldPoint)>;

  // UNE IMAGE : tend les traits des paires nouvelles, éteint ceux des paires
  // défaites, et fait suivre leurs deux bouts aux héros. `shown` faux : tous
  // s'éteignent.
  void Keep(const ro::sim::SurvivorsField& field, const GroundOf& ground_of,
            EffectNodesInPlay& nodes, bool shown);

  // Une partie neuve, dont la troupe a déjà tout oublié.
  void Reset() noexcept { guard_of_ = {}; }

  // Le protecteur que le trait de chaque héros relie, rien sans trait.
  [[nodiscard]] const std::array<std::optional<std::size_t>, ro::sim::kMostHeroes>& guards()
      const noexcept {
    return guard_of_;
  }

 private:
  std::array<std::optional<std::size_t>, ro::sim::kMostHeroes> guard_of_{};
};

}  // namespace moonclient
