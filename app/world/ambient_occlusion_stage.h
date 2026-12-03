#pragma once

#include <optional>

#include <glm/glm.hpp>

#include "ro/render/ambient_occlusion_pass.h"

namespace moonclient {

// L'OCCLUSION AMBIANTE D'UNE SCÈNE DE CARTE, la partie comme la ville de fond
// de l'écran de connexion : la passe se monte à sa première demande, et un
// pilote qui la refuse laisse jouer sans elle, sans la retenter à chaque image.
class AmbientOcclusionStage {
 public:
  // Assombrit le tampon lié : voir `AmbientOcclusionPass::Apply`.
  void Apply(const glm::mat4& projection, float strength);

 private:
  std::optional<ro::render::AmbientOcclusionPass> pass_;
  bool refused_ = false;
};

}  // namespace moonclient
