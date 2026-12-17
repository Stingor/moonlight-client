#include "ro/render/ground_mark_map.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

constexpr std::string_view kVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec4 a_box;
layout(location = 1) in vec4 a_look;

uniform vec3 u_square;

out vec2 v_plane;
out vec2 v_world;
flat out float v_strength;
flat out int v_kind;

const vec2 kCorners[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
                                 vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
// Le bord d'une grande marque ondule : son dessin déborde d'autant.
const float kRoom = 1.25;

void main() {
    v_plane = kCorners[gl_VertexID] * kRoom;
    vec2 local = v_plane * a_box.zw;
    v_world = a_box.xy + vec2(a_look.x * local.x - a_look.y * local.y,
                              a_look.y * local.x + a_look.x * local.y);
    v_strength = a_look.z;
    v_kind = int(a_look.w + 0.5);
    gl_Position = vec4((v_world - u_square.xy) / u_square.z, 0.0, 1.0);
}
)GLSL";

// CHAQUE SORTE ÉCRIT SON CANAL, et le plus fort l'emporte : deux pas l'un sur
// l'autre ne creusent pas deux fois.
constexpr std::string_view kFragmentShader = R"GLSL(#version 330 core
in vec2 v_plane;
in vec2 v_world;
flat in float v_strength;
flat in int v_kind;
out vec4 marks;

float Hash(vec2 cell) {
    vec3 mixed = fract(vec3(cell.xyx) * 0.1031);
    mixed += dot(mixed, mixed.yzx + 33.33);
    return fract((mixed.x + mixed.y) * mixed.z);
}

float Noise(vec2 point) {
    vec2 cell = floor(point);
    vec2 share = smoothstep(0.0, 1.0, point - cell);
    return mix(mix(Hash(cell), Hash(cell + vec2(1.0, 0.0)), share.x),
               mix(Hash(cell + vec2(0.0, 1.0)), Hash(cell + vec2(1.0, 1.0)), share.x), share.y);
}

void main() {
    float away = length(v_plane);
    float ragged = away + (Noise(v_world * 0.45) - 0.5) * 0.35 + (Noise(v_world * 1.7) - 0.5) * 0.16;
    marks = vec4(0.0);
    if (v_kind == 0) {
        marks.r = v_strength * (1.0 - smoothstep(0.55, 1.0, away));
    } else if (v_kind == 1) {
        marks.g = v_strength * (1.0 - smoothstep(0.45, 1.0, ragged));
    } else if (v_kind == 2) {
        // UN GLAÇON a des arêtes : six pans, dont la pente porte le relief.
        float turn = atan(v_plane.y, v_plane.x);
        float side = 3.14159265 / 3.0;
        float facet = cos(mod(turn + side * 0.5, side) - side * 0.5) * away;
        marks.b = v_strength * clamp((1.0 - facet) * 2.4, 0.0, 1.0);
    } else {
        // UNE COUCHE PLEINE, dont le bord seul s'effrange.
        marks.a = v_strength * (1.0 - smoothstep(0.75, 1.05, ragged));
    }
}
)GLSL";

constexpr int kVerticesPerMark = 6;

}  // namespace

GroundMarkMap::GroundMarkMap(GroundMarkMap&& other) noexcept { *this = std::move(other); }

GroundMarkMap& GroundMarkMap::operator=(GroundMarkMap&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    framebuffer_ = std::exchange(other.framebuffer_, 0);
    texture_ = std::exchange(other.texture_, 0);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    vertex_buffer_ = std::exchange(other.vertex_buffer_, 0);
    center_ = other.center_;
    empty_ = other.empty_;
    instances_ = std::move(other.instances_);
  }
  return *this;
}

GroundMarkMap::~GroundMarkMap() { Release(); }

void GroundMarkMap::Release() noexcept {
  if (framebuffer_ != 0) glDeleteFramebuffers(1, &framebuffer_);
  if (texture_ != 0) glDeleteTextures(1, &texture_);
  if (vertex_buffer_ != 0) glDeleteBuffers(1, &vertex_buffer_);
  if (vertex_array_ != 0) glDeleteVertexArrays(1, &vertex_array_);
  framebuffer_ = 0;
  texture_ = 0;
  vertex_buffer_ = 0;
  vertex_array_ = 0;
}

core::Result<GroundMarkMap> GroundMarkMap::Create() {
  auto program = GlProgram::Link(kVertexShader, kFragmentShader);
  if (!program) {
    return std::unexpected(program.error());
  }
  GroundMarkMap map;
  map.program_ = std::move(*program);
  GLint bound = 0;
  GLint framebuffer = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  glGenTextures(1, &map.texture_);
  glBindTexture(GL_TEXTURE_2D, map.texture_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kGroundMarkTexels, kGroundMarkTexels, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
  glGenFramebuffers(1, &map.framebuffer_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, map.framebuffer_);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, map.texture_, 0);
  const bool complete = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  constexpr std::array<GLfloat, 4> kUnmarked = {0.0F, 0.0F, 0.0F, 0.0F};
  glClearBufferfv(GL_COLOR, 0, kUnmarked.data());
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
  if (!complete) {
    return core::Fail(core::ErrorCode::kIoFailure, "marques du sol : cible incomplète");
  }
  glGenVertexArrays(1, &map.vertex_array_);
  glGenBuffers(1, &map.vertex_buffer_);
  glBindVertexArray(map.vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, map.vertex_buffer_);
  const auto stride = static_cast<GLsizei>(sizeof(Instance));
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(Instance, box)));
  glVertexAttribDivisor(0, 1);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(Instance, look)));
  glVertexAttribDivisor(1, 1);
  glBindVertexArray(0);
  return map;
}

void GroundMarkMap::Print(const GroundMarks& marks, const glm::vec3& look_at,
                          std::uint32_t now_ms) {
  if (framebuffer_ == 0) {
    return;
  }
  // LE CENTRE SAUTE DE TEXEL EN TEXEL : une marque ne tremble pas sous une caméra
  // qui glisse.
  constexpr float kTexel = 2.0F * kGroundMarkHalfSide / static_cast<float>(kGroundMarkTexels);
  center_ = glm::floor(glm::vec2(look_at.x, look_at.z) / kTexel) * kTexel;
  instances_.clear();
  const auto print = [this](const GroundMark& mark, float strength) {
    const glm::vec2 away = glm::abs(mark.place - center_) - glm::vec2(mark.half_size.x * 1.5F);
    if (strength <= 0.0F || away.x > kGroundMarkHalfSide || away.y > kGroundMarkHalfSide) {
      return;
    }
    instances_.push_back(Instance{.box = glm::vec4(mark.place, mark.half_size),
                                  .look = glm::vec4(std::cos(mark.turn), std::sin(mark.turn),
                                                    strength, static_cast<float>(mark.kind))});
  };
  for (const GroundMark& mark : marks.all()) {
    print(mark, GroundMarkStrength(mark, now_ms));
  }
  marks.EachFire(print);
  if (instances_.empty() && empty_) {
    return;
  }
  empty_ = instances_.empty();

  GLint framebuffer = 0;
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glViewport(0, 0, kGroundMarkTexels, kGroundMarkTexels);
  constexpr std::array<GLfloat, 4> kUnmarked = {0.0F, 0.0F, 0.0F, 0.0F};
  glClearBufferfv(GL_COLOR, 0, kUnmarked.data());
  if (!instances_.empty()) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_MAX);
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances_.size() * sizeof(Instance)),
                 instances_.data(), GL_STREAM_DRAW);
    program_.Use();
    program_.SetVector3("u_square", glm::vec3(center_, kGroundMarkHalfSide));
    glDrawArraysInstanced(GL_TRIANGLES, 0, kVerticesPerMark,
                          static_cast<GLsizei>(instances_.size()));
    glBindVertexArray(0);
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void GroundMarkMap::SetUniforms(const GlProgram& program, int texture_unit) const {
  glBindSampler(static_cast<GLuint>(texture_unit), 0);
  glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(texture_unit));
  glBindTexture(GL_TEXTURE_2D, texture_);
  glActiveTexture(GL_TEXTURE0);
  program.SetInt("u_ground_marks", texture_unit);
  program.SetVector3("u_ground_mark_square", glm::vec3(center_, kGroundMarkHalfSide));
}

}  // namespace ro::render
