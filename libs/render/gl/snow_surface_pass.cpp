#include "ro/render/snow_surface_pass.h"

#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/point_light_shader.h"

#include "scene_surface_glsl.h"
#include "water_scene_copy.h"

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";
constexpr std::string_view kFragmentShader = R"GLSL(
uniform sampler2D u_color;
uniform float u_cover;
uniform bool u_marked;
uniform vec3 u_sky_light;

out vec4 frag_color;

const vec3 kSnowColor = vec3(0.97, 0.985, 1.0);
// Ce que la neige laisse deviner de ce qu'elle couvre, au plus épais.
const float kDeepest = 0.93;
// Ce qu'une face verticale en garde : le haut d'un mur, une branche.
const float kSteepShare = 0.22;
// La luminosité de l'image, ramenée au plein jour, sous laquelle la neige est à
// l'ombre, et la neige d'une ombre pleine.
const float kLitGround = 0.5;
const float kShadedSnow = 0.60;
const vec3 kLumaWeights = vec3(0.299, 0.587, 0.114);
// Le ciel le plus sombre auquel l'image se ramène.
const float kDarkestSky = 0.02;
// LE VENT POUSSE LA NEIGE SOUS LE BORD D'UN ABRI, de tant d'unités.
const float kShelterEdge = 17.0;

// D'où vient la lumière sur le plan du sol, et l'eau d'une fonte.
const vec2 kLightSide = vec2(-0.6, 0.8);
const vec3 kMeltwater = vec3(0.13, 0.13, 0.14);

// La hauteur d'un glaçon plein, en unités du monde.
const float kIceHeight = 1.9;
const int kIceSteps = 14;

// LE GLAÇON A UNE ÉPAISSEUR : le rayon de l'œil descend à travers la couche où ils
// se dressent, et s'arrête au premier qu'il perce. Rend son opacité, et pose sa
// couleur, avant toute lumière.
float IceSeen(vec3 world, out vec3 color) {
    color = vec3(0.0);
    vec3 up = normalize(u_eye - world);
    vec2 lean = up.xz / max(up.y, 0.25) * kIceHeight;
    for (int index = kIceSteps; index >= 0; --index) {
        float height = float(index) / float(kIceSteps);
        vec2 place = world.xz + lean * height;
        // LE FEU LA FOND, elle aussi.
        vec4 around = GroundMarksAt(place);
        float ice = around.b * (1.0 - around.g);
        if (ice < 0.04 || ice < height) {
            continue;
        }
        const float kProbe = 0.3;
        vec2 rise = vec2(GroundMarksAt(place + vec2(kProbe, 0.0)).b - GroundMarksAt(place - vec2(kProbe, 0.0)).b,
                         GroundMarksAt(place + vec2(0.0, kProbe)).b - GroundMarksAt(place - vec2(0.0, kProbe)).b);
        vec3 normal = normalize(vec3(-rise.x * kIceHeight, 2.0 * kProbe, -rise.y * kIceHeight));
        float day = max(dot(normal, normalize(vec3(kLightSide.x, 1.1, kLightSide.y))), 0.0);
        float shine = pow(max(dot(reflect(-up, normal), normalize(vec3(kLightSide.x, 1.4, kLightSide.y))), 0.0), 22.0);
        float rim = pow(1.0 - max(dot(normal, up), 0.0), 3.0);
        color = mix(vec3(0.34, 0.55, 0.72), vec3(0.86, 0.95, 1.0), 0.15 + 0.75 * day) + 0.25 * rim + 0.7 * shine;
        return 0.84 * smoothstep(0.04, 0.22, ice);
    }
    return 0.0;
}

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    if (texelFetch(u_depth, texel, 0).r >= 1.0) {
        discard;
    }
    vec3 world = WorldAt(texel);
    vec3 normal = NormalAt(world, texel);
    float lying = mix(kSteepShare, 1.0, smoothstep(0.25, 0.75, normal.y));

    // CE QUI MARQUE LE SOL, sur le sol seulement : un toit au-dessus d'une trace ne
    // la porte pas.
    vec4 marks = u_marked && normal.y > 0.35 ? GroundMarksAt(world.xz) : vec4(0.0);

    // ELLE PREND PAR PLAQUES : trois grains de taches, du large au fin.
    float patches = 0.5 * Patches(world.xz / 21.0) + 0.32 * Patches(world.xz / 6.0) +
                    0.18 * Patches(world.xz / 1.7);
    float lain = u_cover > 0.0 ? u_cover * SkyExposure(world, normal, kShelterEdge) : 0.0;
    float reached = max(lain, marks.a) * lying * (1.0 - marks.g);
    float amount = smoothstep(patches * 0.75, patches * 0.75 + 0.22, reached) * kDeepest;

    // LE CREUX D'UN PAS : la neige y est plus mince et plus sombre. Son bord du côté
    // de la lumière est à l'ombre, l'autre la reçoit : c'est ce qui en fait un creux,
    // et non une bosse.
    float pressed = marks.r * smoothstep(0.1, 0.5, amount);
    const float kProbe = 0.45;
    vec2 slope = vec2(0.0);
    if (u_marked) {
        slope = vec2(GroundMarksAt(world.xz + vec2(kProbe, 0.0)).r - marks.r,
                     GroundMarksAt(world.xz + vec2(0.0, kProbe)).r - marks.r) * amount;
    }
    amount *= 1.0 - 0.34 * pressed;

    vec3 ice_color = vec3(0.0);
    float iced = u_marked ? IceSeen(world, ice_color) : 0.0;
    // L'EAU DE LA FONTE garde le sol sombre, là où il y avait de la neige.
    float soaked = 0.34 * marks.g * smoothstep(0.02, 0.3, lain) * (1.0 - amount);
    if (amount <= 0.0 && iced <= 0.0 && soaked <= 0.0) {
        discard;
    }
    // LES LAMPES ÉCLAIRENT LA NEIGE COMME LE SOL, sans que la nuit les assombrisse.
    // Elle est presque blanche : plusieurs feux y saturent en douceur, sans se délaver.
    vec3 lamps = 1.0 - exp(-PointLightingOf(world, normal, 0.0, 0.0));
    vec3 light = u_sky_light + lamps * (1.0 - u_sky_light);
    // L'OMBRE DE LA CARTE se lit dans l'image, rapportée à l'heure : la nuit n'est
    // pas une ombre.
    float brightness = dot(texelFetch(u_color, texel, 0).rgb, kLumaWeights) /
                       max(dot(u_sky_light, kLumaWeights), kDarkestSky);
    float lit = mix(kShadedSnow, 1.0, smoothstep(0.0, kLitGround, brightness));
    // Le modelé d'une couche épaisse, et le grain des cristaux.
    float relief = 0.97 + 0.05 * (Patches(world.xz / 4.0) - 0.5) +
                   0.05 * (Hash(floor(world.xz * 5.0)) - 0.5) - 0.16 * pressed -
                   0.42 * dot(slope, kLightSide);
    vec3 snow = kSnowColor * (u_sky_light * lit + lamps * (1.0 - u_sky_light)) * relief;

    float whole = 1.0 - (1.0 - soaked) * (1.0 - amount) * (1.0 - iced);
    vec3 covered = kMeltwater * light * soaked * (1.0 - amount) + snow * amount;
    frag_color = vec4((covered * (1.0 - iced) + ice_color * light * iced) / max(whole, 0.01), whole);
}
)GLSL";

constexpr int kDepthUnit = 0;
constexpr int kColorUnit = 1;
constexpr int kCoverUnit = 2;
constexpr int kMarkUnit = 3;

}  // namespace

SnowSurfacePass::SnowSurfacePass() = default;

SnowSurfacePass::SnowSurfacePass(SnowSurfacePass&& other) noexcept { *this = std::move(other); }

SnowSurfacePass& SnowSurfacePass::operator=(SnowSurfacePass&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    scene_ = std::move(other.scene_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
  }
  return *this;
}

SnowSurfacePass::~SnowSurfacePass() { Release(); }

void SnowSurfacePass::Release() noexcept {
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<SnowSurfacePass> SnowSurfacePass::Create() {
  auto program = GlProgram::Link(
      std::string(kFullScreenVertexGlsl),
      WithPointLights(std::string(kVersion) + std::string(kSkyCoverGlsl) +
                          std::string(kGroundMarkGlsl) + std::string(kSceneSurfaceGlsl) +
                          std::string(kFragmentShader),
                      kPointLightGlsl));
  if (!program) {
    return std::unexpected(program.error());
  }
  SnowSurfacePass pass;
  pass.program_ = std::move(*program);
  pass.scene_ = std::make_unique<WaterSceneCopy>();
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

void SnowSurfacePass::Apply(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                            const GroundMarkMap& marks, bool marked, float cover_share,
                            const glm::vec3& sky_light, const PointLightSet& points) {
  if ((cover_share <= 0.0F && !marked) || vertex_array_ == 0 || !scene_->Capture()) {
    return;
  }
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);

  program_.Use();
  const auto bind = [this](int unit, unsigned int texture, std::string_view name) {
    glBindSampler(static_cast<GLuint>(unit), 0);
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, texture);
    program_.SetInt(name, unit);
  };
  bind(kDepthUnit, scene_->depth_texture(), "u_depth");
  bind(kColorUnit, scene_->color_texture(), "u_color");
  cover.SetUniforms(program_, kCoverUnit);
  marks.SetUniforms(program_, kMarkUnit);
  program_.SetInt("u_marked", marked ? 1 : 0);
  program_.SetMatrix4("u_inverse_view_projection",
                      glm::inverse(camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix()));
  program_.SetVector3("u_eye", camera.Position());
  program_.SetFloat("u_cover", cover_share);
  program_.SetVector3("u_sky_light", sky_light);
  SetPointLightUniforms(program_, points);
  glBindVertexArray(vertex_array_);
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertexCount);

  glBindVertexArray(0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
