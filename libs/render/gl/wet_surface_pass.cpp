#include "ro/render/wet_surface_pass.h"

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";

// Le triangle plein écran, déduit du rang du sommet.
constexpr std::string_view kVertexShader = R"GLSL(
void main() {
    vec2 corner = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1));
    gl_Position = vec4(corner - 1.0, 0.0, 1.0);
}
)GLSL";
constexpr int kFullScreenVertices = 3;

// LE MÉLANGE PREND DEUX PARTS : la couleur de l'image se multiplie par l'alpha
// du fragment — ce que l'eau fonce —, et sa couleur s'y ajoute — ce qu'elle
// renvoie du ciel.
constexpr std::string_view kFragmentShader = R"GLSL(
uniform sampler2D u_depth;
uniform mat4 u_inverse_view_projection;
uniform vec3 u_eye;
uniform vec2 u_origin;
uniform float u_wetness;
uniform vec3 u_sky_light;

out vec4 frag_color;

// Ce qu'une surface trempée garde de sa couleur.
const float kSoakedShade = 0.55;
// Ce qu'un mur prend de ce que prend un toit.
const float kWallShare = 0.4;
// Les taches par lesquelles le sol se mouille puis sèche, en unités du monde.
const float kPatchSize = 9.0;
const vec3 kSkyColor = vec3(0.62, 0.70, 0.80);
const float kSheen = 0.5;

vec3 WorldAt(ivec2 texel) {
    ivec2 size = textureSize(u_depth, 0);
    ivec2 held = clamp(texel, ivec2(0), size - 1);
    float depth = texelFetch(u_depth, held, 0).r;
    vec4 clip = vec4((vec2(held) + 0.5) / vec2(size) * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 world = u_inverse_view_projection * clip;
    return world.xyz / world.w;
}

// Des deux voisins d'un axe, celui de la MÊME surface : le plus proche.
vec3 Along(vec3 here, ivec2 texel, ivec2 axis) {
    vec3 after = WorldAt(texel + axis) - here;
    vec3 before = here - WorldAt(texel - axis);
    return dot(after, after) < dot(before, before) ? after : before;
}

float Hash(vec2 cell) {
    vec3 mixed = fract(vec3(cell.xyx) * 0.1031);
    mixed += dot(mixed, mixed.yzx + 33.33);
    return fract((mixed.x + mixed.y) * mixed.z);
}

float Patches(vec2 point) {
    vec2 cell = floor(point);
    vec2 share = smoothstep(0.0, 1.0, point - cell);
    return mix(mix(Hash(cell), Hash(cell + vec2(1.0, 0.0)), share.x),
               mix(Hash(cell + vec2(0.0, 1.0)), Hash(cell + vec2(1.0, 1.0)), share.x), share.y);
}

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy - u_origin);
    if (texelFetch(u_depth, texel, 0).r >= 1.0) {
        discard;
    }
    vec3 world = WorldAt(texel);
    vec3 normal = normalize(cross(Along(world, texel, ivec2(1, 0)), Along(world, texel, ivec2(0, 1))));
    vec3 toward_eye = normalize(u_eye - world);
    normal = dot(normal, toward_eye) < 0.0 ? -normal : normal;

    // IL SE MOUILLE ET SÈCHE PAR TACHES, au lieu de foncer d'un bloc.
    float patches = 0.65 * Patches(world.xz / kPatchSize) + 0.35 * Patches(world.xz / kPatchSize * 3.1);
    float soaked = smoothstep(patches * 0.7, patches * 0.7 + 0.3, u_wetness);
    float wet = soaked * SkyExposure(world) * mix(kWallShare, 1.0, smoothstep(0.1, 0.6, normal.y));
    if (wet <= 0.0) {
        discard;
    }
    float grazing = 1.0 - max(dot(normal, toward_eye), 0.0);
    float mirrored = 0.03 + 0.97 * pow(grazing, 5.0);
    frag_color = vec4(kSkyColor * u_sky_light * (mirrored * kSheen * wet * max(normal.y, 0.0)),
                      mix(1.0, kSoakedShade, wet));
}
)GLSL";

constexpr int kDepthUnit = 0;
constexpr int kCoverUnit = 1;

}  // namespace

WetSurfacePass::WetSurfacePass(WetSurfacePass&& other) noexcept { *this = std::move(other); }

WetSurfacePass& WetSurfacePass::operator=(WetSurfacePass&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    framebuffer_ = std::exchange(other.framebuffer_, 0);
    depth_texture_ = std::exchange(other.depth_texture_, 0);
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
  }
  return *this;
}

WetSurfacePass::~WetSurfacePass() { Release(); }

void WetSurfacePass::ReleaseDepth() noexcept {
  if (framebuffer_ != 0) {
    glDeleteFramebuffers(1, &framebuffer_);
    framebuffer_ = 0;
  }
  if (depth_texture_ != 0) {
    glDeleteTextures(1, &depth_texture_);
    depth_texture_ = 0;
  }
  width_ = 0;
  height_ = 0;
}

void WetSurfacePass::Release() noexcept {
  ReleaseDepth();
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<WetSurfacePass> WetSurfacePass::Create() {
  auto program = GlProgram::Link(
      std::string(kVersion) + std::string(kVertexShader),
      std::string(kVersion) + std::string(kSkyCoverGlsl) + std::string(kFragmentShader));
  if (!program) {
    return std::unexpected(program.error());
  }
  WetSurfacePass pass;
  pass.program_ = std::move(*program);
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

bool WetSurfacePass::EnsureDepth(int width, int height) {
  if (framebuffer_ != 0 && width == width_ && height == height_) {
    return true;
  }
  ReleaseDepth();
  glActiveTexture(GL_TEXTURE0);
  glGenTextures(1, &depth_texture_);
  glBindTexture(GL_TEXTURE_2D, depth_texture_);
  // AU FORMAT DE LA SCÈNE : la copie d'un tampon à l'autre l'exige.
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0, GL_DEPTH_STENCIL,
               GL_UNSIGNED_INT_24_8, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);
  glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                         depth_texture_, 0);
  glDrawBuffer(GL_NONE);
  if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    ReleaseDepth();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

void WetSurfacePass::Apply(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                           float wetness, const glm::vec3& sky_light) {
  if (wetness <= 0.0F || vertex_array_ == 0) {
    return;
  }
  GLint scene = 0;
  GLint read = 0;
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  // La fenêtre ne promet pas le format de sa profondeur : rien ne s'y fait. Et
  // une cible multiéchantillonnée ne se copie que d'un coin commun.
  if (scene == 0 || viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0) {
    return;
  }
  if (!EnsureDepth(viewport[2], viewport[3])) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(scene));
    return;
  }
  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(scene));
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_);
  glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(scene));
  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));

  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);

  program_.Use();
  glBindSampler(kDepthUnit, 0);
  glActiveTexture(GL_TEXTURE0 + kDepthUnit);
  glBindTexture(GL_TEXTURE_2D, depth_texture_);
  program_.SetInt("u_depth", kDepthUnit);
  program_.SetMatrix4("u_inverse_view_projection",
                      glm::inverse(camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix()));
  program_.SetVector3("u_eye", camera.Position());
  program_.SetVector2("u_origin", glm::vec2(0.0F));
  program_.SetFloat("u_wetness", wetness);
  program_.SetVector3("u_sky_light", sky_light);
  cover.SetUniforms(program_, kCoverUnit);
  glBindVertexArray(vertex_array_);
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);

  glBindVertexArray(0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
