#include "ro/render/ambient_occlusion_pass.h"

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/ambient_occlusion.h"

namespace ro::render {
namespace {

// AUCUN SOMMET N'EST TÉLÉVERSÉ : le triangle plein écran se déduit du rang du
// sommet. Le rang 0 donne (-1, -1), le 1 (3, -1), le 2 (-1, 3), et le
// découpage rend exactement le rectangle.
constexpr std::string_view kVertexShader = R"GLSL(
#version 330 core
void main() {
    vec2 corner = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1));
    gl_Position = vec4(corner - 1.0, 0.0, 1.0);
}
)GLSL";

constexpr int kFullScreenVertices = 3;

// LA PREMIÈRE PASSE : l'occlusion de chaque pixel, dans une image à elle.
constexpr std::string_view kOcclusionMain = R"GLSL(
out vec4 frag_color;
void main() {
    frag_color = vec4(OcclusionAt(ivec2(gl_FragCoord.xy)), 0.0, 0.0, 1.0);
}
)GLSL";

// LA SECONDE : le flou, multiplié dans la scène par le mélange. `u_origin` est
// le coin de la zone d'affichage de la scène.
constexpr std::string_view kBlurMain = R"GLSL(
uniform sampler2D u_occlusion;
uniform vec2 u_origin;
out vec4 frag_color;
void main() {
    float kept = OcclusionBlurAt(u_occlusion, ivec2(gl_FragCoord.xy - u_origin));
    frag_color = vec4(vec3(kept), 1.0);
}
)GLSL";

// Les unités de texture des deux passes.
constexpr GLuint kDepthUnit = 0;
constexpr GLuint kOcclusionUnit = 1;

void DeleteTexture(unsigned int& texture) {
  if (texture != 0) {
    glDeleteTextures(1, &texture);
    texture = 0;
  }
}

void DeleteFramebuffer(unsigned int& framebuffer) {
  if (framebuffer != 0) {
    glDeleteFramebuffers(1, &framebuffer);
    framebuffer = 0;
  }
}

// Une texture lue texel par texel, bornée à ses bords.
unsigned int CreateTexture(GLint internal_format, int width, int height, GLenum format,
                           GLenum type) {
  unsigned int texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, type, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  return texture;
}

bool Complete() { return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; }

// L'ÉTAT QUE LA PASSE TOUCHE, rendu tel quel à la fin.
struct SavedState {
  GLint draw_framebuffer = 0;
  GLint read_framebuffer = 0;
  std::array<GLint, 4> viewport{};
  GLboolean depth_test = GL_FALSE;
  GLboolean depth_write = GL_TRUE;
  GLboolean blend = GL_FALSE;
  GLboolean stencil_test = GL_FALSE;
  GLboolean cull_face = GL_FALSE;
  GLboolean scissor_test = GL_FALSE;
  std::array<GLint, 4> blend_factors{};

  static SavedState Read() {
    SavedState state;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &state.draw_framebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &state.read_framebuffer);
    glGetIntegerv(GL_VIEWPORT, state.viewport.data());
    state.depth_test = glIsEnabled(GL_DEPTH_TEST);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &state.depth_write);
    state.blend = glIsEnabled(GL_BLEND);
    state.stencil_test = glIsEnabled(GL_STENCIL_TEST);
    state.cull_face = glIsEnabled(GL_CULL_FACE);
    state.scissor_test = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_BLEND_SRC_RGB, &state.blend_factors[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &state.blend_factors[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &state.blend_factors[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &state.blend_factors[3]);
    return state;
  }

  void Restore() const {
    const auto toggle = [](GLenum capability, GLboolean on) {
      if (on == GL_TRUE) {
        glEnable(capability);
      } else {
        glDisable(capability);
      }
    };
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_framebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_framebuffer));
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    toggle(GL_DEPTH_TEST, depth_test);
    glDepthMask(depth_write);
    toggle(GL_BLEND, blend);
    toggle(GL_STENCIL_TEST, stencil_test);
    toggle(GL_CULL_FACE, cull_face);
    toggle(GL_SCISSOR_TEST, scissor_test);
    glBlendFuncSeparate(
        static_cast<GLenum>(blend_factors[0]), static_cast<GLenum>(blend_factors[1]),
        static_cast<GLenum>(blend_factors[2]), static_cast<GLenum>(blend_factors[3]));
  }
};

}  // namespace

AmbientOcclusionPass::AmbientOcclusionPass(AmbientOcclusionPass&& other) noexcept {
  *this = std::move(other);
}

AmbientOcclusionPass& AmbientOcclusionPass::operator=(AmbientOcclusionPass&& other) noexcept {
  if (this != &other) {
    Release();
    occlusion_program_ = std::move(other.occlusion_program_);
    blur_program_ = std::move(other.blur_program_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    depth_framebuffer_ = std::exchange(other.depth_framebuffer_, 0);
    depth_texture_ = std::exchange(other.depth_texture_, 0);
    occlusion_framebuffer_ = std::exchange(other.occlusion_framebuffer_, 0);
    occlusion_texture_ = std::exchange(other.occlusion_texture_, 0);
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
  }
  return *this;
}

AmbientOcclusionPass::~AmbientOcclusionPass() { Release(); }

void AmbientOcclusionPass::ReleaseTargets() noexcept {
  DeleteFramebuffer(depth_framebuffer_);
  DeleteTexture(depth_texture_);
  DeleteFramebuffer(occlusion_framebuffer_);
  DeleteTexture(occlusion_texture_);
  width_ = 0;
  height_ = 0;
}

void AmbientOcclusionPass::Release() noexcept {
  ReleaseTargets();
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<AmbientOcclusionPass> AmbientOcclusionPass::Create() {
  const std::string shared = "#version 330 core\n" + AmbientOcclusionGlsl();
  auto occlusion = GlProgram::Link(kVertexShader, shared + std::string(kOcclusionMain));
  if (!occlusion) {
    return std::unexpected(occlusion.error());
  }
  auto blur = GlProgram::Link(kVertexShader, shared + std::string(kBlurMain));
  if (!blur) {
    return std::unexpected(blur.error());
  }
  AmbientOcclusionPass pass;
  pass.occlusion_program_ = std::move(*occlusion);
  pass.blur_program_ = std::move(*blur);
  // ⚠ UN TABLEAU DE SOMMETS VIDE, MAIS IL EN FAUT UN : le profil « core »
  // refuse de dessiner sans, même quand le nuanceur ne lit aucun attribut.
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

bool AmbientOcclusionPass::Ensure(int width, int height) {
  if (depth_framebuffer_ != 0 && width == width_ && height == height_) {
    return true;
  }
  ReleaseTargets();
  // LA COPIE DE LA PROFONDEUR, au format du tampon de la scène : la copie d'un
  // tampon à l'autre l'exige.
  depth_texture_ =
      CreateTexture(GL_DEPTH24_STENCIL8, width, height, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8);
  glGenFramebuffers(1, &depth_framebuffer_);
  glBindFramebuffer(GL_FRAMEBUFFER, depth_framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth_texture_,
                         0);
  glDrawBuffer(GL_NONE);
  glReadBuffer(GL_NONE);
  bool complete = Complete();
  if (complete) {
    occlusion_texture_ = CreateTexture(GL_R8, width, height, GL_RED, GL_UNSIGNED_BYTE);
    glGenFramebuffers(1, &occlusion_framebuffer_);
    glBindFramebuffer(GL_FRAMEBUFFER, occlusion_framebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, occlusion_texture_,
                           0);
    complete = Complete();
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!complete) {
    ReleaseTargets();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

void AmbientOcclusionPass::Apply(const glm::mat4& projection, float strength) {
  if (strength <= 0.0F || vertex_array_ == 0) {
    return;
  }
  const SavedState saved = SavedState::Read();
  const int width = saved.viewport[2];
  const int height = saved.viewport[3];
  // La fenêtre ne promet pas le format de sa profondeur : rien ne s'y fait.
  if (saved.draw_framebuffer == 0 || width <= 0 || height <= 0) {
    return;
  }
  if (!Ensure(width, height)) {
    saved.Restore();
    return;
  }
  const auto scene = static_cast<GLuint>(saved.draw_framebuffer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, scene);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, depth_framebuffer_);
  glBlitFramebuffer(saved.viewport[0], saved.viewport[1], saved.viewport[0] + width,
                    saved.viewport[1] + height, 0, 0, width, height, GL_DEPTH_BUFFER_BIT,
                    GL_NEAREST);

  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_SCISSOR_TEST);
  // ⚠ UN ÉCHANTILLONNEUR LIÉ PAR UN AUTRE RENDERER écraserait le filtrage de
  // ces textures, qui se lisent texel par texel.
  glBindSampler(kDepthUnit, 0);
  glBindSampler(kOcclusionUnit, 0);
  glActiveTexture(GL_TEXTURE0 + kDepthUnit);
  glBindTexture(GL_TEXTURE_2D, depth_texture_);
  glBindVertexArray(vertex_array_);

  const glm::mat4 inverse_projection = glm::inverse(projection);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, occlusion_framebuffer_);
  glViewport(0, 0, width, height);
  glDisable(GL_BLEND);
  occlusion_program_.Use();
  occlusion_program_.SetInt("u_depth", static_cast<int>(kDepthUnit));
  occlusion_program_.SetMatrix4("u_projection", projection);
  occlusion_program_.SetMatrix4("u_inverse_projection", inverse_projection);
  occlusion_program_.SetFloat("u_strength", strength);
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);

  // LE FLOU, MULTIPLIÉ DANS LA SCÈNE : sa couleur par l'occlusion, son alpha
  // tel quel.
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scene);
  glViewport(saved.viewport[0], saved.viewport[1], width, height);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
  glActiveTexture(GL_TEXTURE0 + kOcclusionUnit);
  glBindTexture(GL_TEXTURE_2D, occlusion_texture_);
  blur_program_.Use();
  blur_program_.SetInt("u_depth", static_cast<int>(kDepthUnit));
  blur_program_.SetInt("u_occlusion", static_cast<int>(kOcclusionUnit));
  blur_program_.SetMatrix4("u_inverse_projection", inverse_projection);
  blur_program_.SetVector2("u_origin", glm::vec2(static_cast<float>(saved.viewport[0]),
                                                 static_cast<float>(saved.viewport[1])));
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);

  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0 + kDepthUnit);
  glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0);
  saved.Restore();
}

}  // namespace ro::render
