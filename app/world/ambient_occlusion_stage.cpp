#include "world/ambient_occlusion_stage.h"

#include <utility>

#include "ro/core/log.h"

namespace moonclient {

void AmbientOcclusionStage::Apply(const glm::mat4& projection, float strength) {
  if (strength <= 0.0F || refused_) {
    return;
  }
  if (!pass_.has_value()) {
    auto created = ro::render::AmbientOcclusionPass::Create();
    if (!created) {
      refused_ = true;
      ro::core::LogWarning("graphismes : l'occlusion ambiante ne s'est pas montée — {}",
                           ro::core::Describe(created.error()));
      return;
    }
    pass_ = std::move(*created);
  }
  pass_->Apply(projection, strength);
}

}  // namespace moonclient
