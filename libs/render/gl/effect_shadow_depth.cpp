// LA SILHOUETTE DE LA MATIÈRE DES EFFETS dans la carte d'ombre du soleil : une
// pointe de terre ombre le sol où elle se dresse, comme un rocher du décor.

#include <string_view>

#include <glad/glad.h>

#include "ro/render/effect_quad_depth.h"
#include "ro/render/effect_render_word.h"
#include "ro/render/effect_renderer.h"

#include "effect_vertex.h"

namespace ro::render {
namespace {

constexpr std::string_view kDepthVertexShader = R"GLSL(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texture_uv;
layout(location = 2) in vec4 a_tint;

uniform mat4 u_view_projection;

out vec2 v_texture_uv;
out float v_alpha;

void main() {
    v_texture_uv = a_texture_uv;
    v_alpha = a_tint.a;
    gl_Position = u_view_projection * vec4(a_position, 1.0);
}
)GLSL";

// LA SILHOUETTE COUPE AU DEMI, comme celle d'un acteur : un bord adouci ne
// porte pas d'ombre.
constexpr std::string_view kDepthFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
in float v_alpha;

uniform sampler2D u_texture;

const float kCastingAlpha = 0.5;

void main() {
    if (texture(u_texture, v_texture_uv).a * v_alpha < kCastingAlpha) {
        discard;
    }
}
)GLSL";

}  // namespace

core::Result<GlProgram> EffectRenderer::LinkDepthProgram() {
  return GlProgram::Link(kDepthVertexShader, kDepthFragmentShader);
}

void EffectRenderer::DrawWorldQuadsDepth(const glm::mat4& light_view_projection,
                                         std::span<const DrawnWorldQuads> lots) {
  if (lots.empty() || !depth_program_.has_value()) {
    return;
  }
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  depth_program_->Use();
  depth_program_->SetMatrix4("u_view_projection", light_view_projection);
  depth_program_->SetInt("u_texture", 0);
  glBindVertexArray(vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
  for (const DrawnWorldQuads& lot : lots) {
    if (lot.texture == nullptr || lot.texture_path == nullptr) {
      continue;
    }
    vertices_.clear();
    for (const EffectWorldQuad& quad : lot.quads) {
      // UN QUAD APLATI AU PREMIER PLAN n'a plus de place dans le monde.
      if (EffectQuadDepthIsFrontmost(quad.depth)) {
        continue;
      }
      // ⚠ LE SEAU PEUT IMPOSER SON MÉLANGE, et celui du quad ne compte plus.
      const EffectRenderBlend blend =
          EffectWorldQuadBlend(quad.blend_source, quad.blend_destination, lot.render_word);
      if (!EffectBlendReceivesLight(blend.source, blend.destination)) {
        continue;
      }
      for (std::size_t vertex = 0; vertex < kEffectQuadVertexCount; ++vertex) {
        const std::size_t corner = kEffectQuadVertexCorners[vertex];
        vertices_.push_back(EffectVertex{quad.corners[corner], quad.texture_uv[corner], quad.tint,
                                         quad.corners[corner], 0.0F});
      }
    }
    if (vertices_.empty()) {
      continue;
    }
    const GlTexture* texture = TextureFor(*lot.texture_path, *lot.texture);
    if (texture == nullptr) {
      continue;
    }
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(EffectVertex)),
                 vertices_.data(), GL_STREAM_DRAW);
    texture->Bind(0);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
  }
  glBindVertexArray(0);
}

}  // namespace ro::render
