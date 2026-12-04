#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "ro/render/effect_renderer.h"

namespace ro::render {

// UN SOMMET D'EFFET, tel que le tampon du renderer le porte : les attributs de
// ses nuanceurs, dans l'ordre de leurs emplacements.
struct EffectRenderer::EffectVertex {
  glm::vec3 position;
  glm::vec2 texture_uv;
  std::array<std::uint8_t, 4> tint;
  glm::vec3 depth_position;
  float fogged;
  // Voir `a_affine`.
  float affine = 0.0F;
  // Voir `a_lit`.
  float lit = 0.0F;
};

}  // namespace ro::render
