#include "ro/render/effect_mirror.h"

namespace ro::render {
namespace {

// La part horizontale la plus faible d'une visée qui voit encore un plan
// vertical : le cosinus de la plongée, soixante-quinze degrés.
constexpr float kMinimumLevelSight = 0.26F;

}  // namespace

glm::mat4 MirrorAcrossWater(std::optional<float> water_level) {
  glm::mat4 mirror(1.0F);
  if (water_level.has_value()) {
    mirror[1][1] = -1.0F;
    mirror[3][1] = 2.0F * *water_level;
  }
  return mirror;
}

float LowestMirroredHeight(std::optional<float> water_level) {
  constexpr float kAboveWater = 0.4F;
  constexpr float kNoLowestHeight = -1.0e9F;
  return water_level.has_value() ? *water_level + kAboveWater : kNoLowestHeight;
}

glm::vec3 MirroredEye(const glm::vec3& eye, std::optional<float> water_level) {
  return water_level.has_value() ? glm::vec3(eye.x, 2.0F * *water_level - eye.y, eye.z) : eye;
}

glm::vec3 StandOnSightLine(const glm::vec3& corner, const glm::vec3& eye, const glm::vec3& foot,
                           const glm::vec3& view_forward) {
  const glm::vec3 level(view_forward.x, 0.0F, view_forward.z);
  const glm::vec3 sight = corner - eye;
  const float toward = glm::dot(sight, level);
  if (toward <= kMinimumLevelSight * glm::length(sight) * glm::length(level)) {
    return corner;
  }
  return eye + sight * (glm::dot(foot - eye, level) / toward);
}

EffectWorldQuad StandQuadUp(const EffectWorldQuad& quad, const glm::vec3& eye,
                            const glm::vec3& view_forward) {
  EffectWorldQuad upright = quad;
  const glm::vec3 centre =
      (quad.corners[0] + quad.corners[1] + quad.corners[2] + quad.corners[3]) * 0.25F;
  for (glm::vec3& corner : upright.corners) {
    corner = StandOnSightLine(corner, eye, centre, view_forward);
  }
  return upright;
}

}  // namespace ro::render
