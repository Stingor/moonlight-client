#include "ro/render/puddle_pass.h"

#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glad/glad.h>

#include "ro/render/water_reflection.h"

#include "water_effect_mirror.h"
#include "water_scene_copy.h"

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";
constexpr std::string_view kVertexShader = R"GLSL(
void main() {
    vec2 corner = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1));
    gl_Position = vec4(corner - 1.0, 0.0, 1.0);
}
)GLSL";
constexpr int kFullScreenVertices = 3;

// LE MÉLANGE : l'image se multiplie par l'alpha du fragment, et sa couleur s'y
// ajoute, comme pour une surface mouillée.
constexpr std::string_view kFragmentShader = R"GLSL(
uniform mat4 u_inverse_view_projection;
uniform sampler2D u_puddles;
// Le nombre de points de la grille, puis leur écart.
uniform vec3 u_puddle_grid;
uniform float u_row_zero_z;
// Ce que la sécheresse retire à toutes les profondeurs.
uniform float u_missing_depth;
uniform float u_rain;
uniform float u_seconds;
uniform vec3 u_sky_light;
// LES CORPS RETOURNÉS, déjà pesés par leur alpha ; leur part est nulle sans eux.
uniform sampler2D u_bodies;
uniform float u_bodies_share;
// LE SOL ET LE DÉCOR RETOURNÉS sous un plan d'eau, dont la hauteur suit.
uniform sampler2D u_decor;
uniform float u_decor_level;

out vec4 frag_color;

// Le sol de l'image est à cette distance de celui de la carte, au plus.
const float kGroundTolerance = 1.0;
// Sur quelle largeur le bord d'un abri s'estompe, en unités du monde.
const float kShelterEdge = 4.0;
// La profondeur où le bord d'une flaque commence, et où elle est franche.
const float kEdgeStart = 0.01;
const float kEdgeEnd = 0.09;
const vec3 kSkyColor = vec3(0.56, 0.60, 0.65);
// Ce qu'une flaque renvoie, vue d'aplomb ; tout, vue rasante.
const float kMirrorShare = 0.45;
// Ce que l'eau laisse voir du fond.
const float kBottomShade = 0.62;

// LES RONDS : une goutte par case et par tour, sur deux grilles décalées.
const float kRippleCell = 7.0;
const float kRippleSeconds = 0.9;
const float kRippleReach = 3.2;
// De combien la pente d'un rond déplace ce qui se reflète, en unités du monde.
const float kRippleBend = 2.6;

vec3 DropOf(vec2 cell, float turn) {
    vec3 mixed = fract(vec3(cell.xyx + turn * 17.0) * vec3(0.1031, 0.1030, 0.0973));
    mixed += dot(mixed, mixed.yxz + 33.33);
    return fract((mixed.xxy + mixed.yzz) * mixed.zyx);
}

// La pente de la surface, et sa crête.
vec3 RipplesAt(vec2 point) {
    vec3 sum = vec3(0.0);
    for (int layer = 0; layer < 2; ++layer) {
        vec2 scaled = (point + float(layer) * vec2(3.7, 1.9)) / kRippleCell;
        vec2 home = floor(scaled);
        for (int row = -1; row <= 1; ++row) {
            for (int column = -1; column <= 1; ++column) {
                vec2 cell = home + vec2(float(column), float(row));
                float beat = u_seconds / kRippleSeconds + DropOf(cell, float(layer)).x;
                vec3 drop = DropOf(cell, floor(beat) + 5.0 + float(layer));
                if (drop.z > u_rain) {
                    continue;
                }
                float age = fract(beat);
                vec2 from_drop = (scaled - cell - drop.xy) * kRippleCell;
                float distance_to_drop = length(from_drop);
                float from_crest = distance_to_drop - age * kRippleReach;
                float wave = exp(-from_crest * from_crest * 9.0) * (1.0 - age);
                vec2 way = from_drop / max(distance_to_drop, 0.01);
                sum += vec3(way * wave * -sign(from_crest) * min(abs(from_crest) * 5.0, 1.0), wave);
            }
        }
    }
    return sum;
}

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(u_scene_depth, texel, 0).r;
    if (depth >= 1.0) {
        discard;
    }
    vec2 ndc = (vec2(texel) + 0.5) / vec2(textureSize(u_scene_depth, 0)) * 2.0 - 1.0;
    vec4 unprojected = u_inverse_view_projection * vec4(ndc, depth * 2.0 - 1.0, 1.0);
    vec3 world = unprojected.xyz / unprojected.w;

    vec2 uv = vec2(world.x, u_row_zero_z - world.z) / (u_puddle_grid.xy * u_puddle_grid.z);
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) {
        discard;
    }
    vec2 ground = texture(u_puddles, uv).rg;
    if (abs(world.y - ground.r) > kGroundTolerance) {
        discard;
    }
    float shown = smoothstep(kEdgeStart, kEdgeEnd, ground.g - u_missing_depth);
    if (shown <= 0.0) {
        discard;
    }
    shown *= SkyExposure(world, vec3(0.0, 1.0, 0.0), kShelterEdge);

    vec3 ripples = u_rain > 0.0 ? RipplesAt(world.xz) : vec3(0.0);
    vec3 mirrored_at = world + vec3(ripples.x, 0.0, ripples.y) * kRippleBend;
    vec4 mirrored_clip = u_reflect_view_projection * vec4(mirrored_at, 1.0);
    vec2 mirrored_uv = mirrored_clip.xy / mirrored_clip.w * 0.5 + 0.5;
    vec3 sky = kSkyColor * u_sky_light;
    vec3 reflected;
    if (abs(ground.r - u_decor_level) < kGroundTolerance * 0.5) {
        vec4 decor = texture(u_decor, mirrored_uv);
        reflected = mix(sky, decor.rgb, clamp(decor.a, 0.0, 1.0));
    } else {
        vec4 found = WaterReflectionAt(mirrored_at);
        reflected = mix(sky, found.rgb, clamp(found.a / kReflectionShare, 0.0, 1.0));
    }
    vec4 bodies = min(texture(u_bodies, mirrored_uv), vec4(1.0)) * u_bodies_share;
    reflected = reflected * (1.0 - bodies.a) + bodies.rgb;
    reflected += sky * ripples.z * 0.35;

    float grazing = 1.0 - abs(normalize(u_reflect_eye - world).y);
    float share = shown * mix(kMirrorShare, 1.0, pow(grazing, 4.0));
    frag_color = vec4(reflected * share, (1.0 - share) * mix(1.0, kBottomShade, shown));
}
)GLSL";

constexpr int kSceneColorUnit = 0;
constexpr int kSceneDepthUnit = 1;
constexpr int kPuddleUnit = 2;
constexpr int kCoverUnit = 3;
constexpr int kBodiesUnit = 4;
constexpr int kDecorUnit = 5;
// Aucune flaque n'est à cette hauteur.
constexpr float kNoDecorLevel = 1.0e6F;

constexpr std::uint32_t kClockWrapMs = 3600000;
// La hauteur d'un point où rien ne se tient : aucun sol de l'image n'y est.
constexpr float kNoGround = -1.0e6F;

}  // namespace

PuddlePass::PuddlePass() = default;

PuddlePass::PuddlePass(PuddlePass&& other) noexcept { *this = std::move(other); }

PuddlePass& PuddlePass::operator=(PuddlePass&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    scene_ = std::move(other.scene_);
    bodies_ = std::move(other.bodies_);
    decor_ = std::move(other.decor_);
    map_ = std::move(other.map_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
    map_texture_ = std::exchange(other.map_texture_, 0);
    map_size_ = other.map_size_;
    row_zero_z_ = other.row_zero_z_;
  }
  return *this;
}

PuddlePass::~PuddlePass() { Release(); }

void PuddlePass::Release() noexcept {
  if (map_texture_ != 0) {
    glDeleteTextures(1, &map_texture_);
    map_texture_ = 0;
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<PuddlePass> PuddlePass::Create() {
  auto program = GlProgram::Link(std::string(kVersion) + std::string(kVertexShader),
                                 std::string(kVersion) + std::string(kSkyCoverGlsl) +
                                     WaterReflectionGlsl() + std::string(kFragmentShader));
  if (!program) {
    return std::unexpected(program.error());
  }
  PuddlePass pass;
  pass.program_ = std::move(*program);
  pass.scene_ = std::make_unique<WaterSceneCopy>();
  pass.bodies_ = std::make_unique<WaterEffectMirror>(/*reduction=*/1, /*deep=*/true);
  pass.decor_ = std::make_unique<WaterEffectMirror>(/*reduction=*/1, /*deep=*/true);
  glGenVertexArrays(1, &pass.vertex_array_);
  return pass;
}

void PuddlePass::Upload(PuddleMap map) {
  if (map_texture_ != 0) {
    glDeleteTextures(1, &map_texture_);
    map_texture_ = 0;
  }
  map_ = std::move(map);
  if (map_.depth.empty()) {
    return;
  }
  std::vector<glm::vec2> texels;
  texels.reserve(map_.depth.size());
  for (std::size_t index = 0; index < map_.depth.size(); ++index) {
    const float height = map_.ground.height[index];
    texels.emplace_back(std::isnan(height) ? kNoGround : height, map_.depth[index]);
  }
  glActiveTexture(GL_TEXTURE0);
  glGenTextures(1, &map_texture_);
  glBindTexture(GL_TEXTURE_2D, map_texture_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, map_.ground.columns, map_.ground.rows, 0, GL_RG,
               GL_FLOAT, texels.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  map_size_ =
      glm::vec2(static_cast<float>(map_.ground.columns), static_cast<float>(map_.ground.rows));
  row_zero_z_ = map_.ground.row_zero_z;
}

void PuddlePass::Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                      float fullness, float rain, const glm::vec3& sky_light, std::uint32_t now_ms,
                      const PuddleMirrorPaint& mirror) {
  if (fullness <= 0.0F || map_texture_ == 0 || camera.orthographic() || !scene_->Capture()) {
    return;
  }
  // ⚠ LE PLUS PROCHE DE CE QUE VISE LA CAMÉRA : deux flaques de hauteurs différentes ne
  // partagent pas un miroir.
  const std::optional<float> level =
      mirror.decor != nullptr ? NearestPuddleLevel(map_, camera.look_at) : std::nullopt;
  const bool decor_mirrored = level.has_value() && decor_->Paint(*level, [&mirror](float water) {
    mirror.decor(water);
    return true;
  });
  // LES CORPS APRÈS LE DÉCOR, dont ils prennent la profondeur : qui est devant cache
  // l'autre, comme à l'endroit.
  const bool mirrored =
      mirror.bodies != nullptr &&
      bodies_->Paint(
          0.0F, [this, &mirror](float /*water_level*/) { return mirror.bodies(map_); },
          decor_mirrored ? &*decor_ : nullptr);
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);

  program_.Use();
  const auto bind = [this](int unit, unsigned int texture, std::string_view name) {
    glBindSampler(static_cast<GLuint>(unit), 0);
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, texture);
    program_.SetInt(name, unit);
  };
  bind(kSceneColorUnit, scene_->color_texture(), "u_scene_color");
  bind(kSceneDepthUnit, scene_->depth_texture(), "u_scene_depth");
  bind(kPuddleUnit, map_texture_, "u_puddles");
  bind(kBodiesUnit, mirrored ? bodies_->texture() : 0, "u_bodies");
  bind(kDecorUnit, decor_mirrored ? decor_->texture() : 0, "u_decor");
  program_.SetFloat("u_decor_level", decor_mirrored ? *level : kNoDecorLevel);
  cover.SetUniforms(program_, kCoverUnit);
  program_.SetFloat("u_bodies_share", mirrored ? 1.0F : 0.0F);

  const glm::mat4 projection = camera.ProjectionMatrix(aspect_ratio);
  const glm::mat4 view_projection = projection * camera.ViewMatrix();
  program_.SetFloat("u_reflection", 1.0F);
  program_.SetMatrix4("u_reflect_view_projection", view_projection);
  program_.SetVector2("u_reflect_depth_terms", glm::vec2(projection[2][2], projection[3][2]));
  program_.SetVector3("u_reflect_eye", camera.Position());
  program_.SetMatrix4("u_inverse_view_projection", glm::inverse(view_projection));
  program_.SetVector3("u_puddle_grid", glm::vec3(map_size_, kPuddleSpacing));
  program_.SetFloat("u_row_zero_z", row_zero_z_);
  program_.SetFloat("u_missing_depth", (1.0F - fullness) * kDeepestPuddle);
  program_.SetFloat("u_rain", rain);
  program_.SetFloat("u_seconds", static_cast<float>(now_ms % kClockWrapMs) / 1000.0F);
  program_.SetVector3("u_sky_light", sky_light);
  glBindVertexArray(vertex_array_);
  glDrawArrays(GL_TRIANGLES, 0, kFullScreenVertices);

  glBindVertexArray(0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace ro::render
