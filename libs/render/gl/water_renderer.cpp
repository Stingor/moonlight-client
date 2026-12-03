#include "ro/render/water_renderer.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/fog_shader.h"
#include "ro/render/water_ripples.h"

namespace ro::render {
namespace {

// LA HOULE EST CALCULÉE PAR SOMMET, comme dans le client : elle déplace la
// nappe, elle ne la peint pas. Le faire au fragment ne changerait rien à
// l'image et coûterait un cosinus par pixel.
//
// L'argument du cosinus est la DIAGONALE du sommet multipliée par le pas de la
// vague, plus la phase — le tout en degrés. C'est ce qui fait courir les
// vagues en biais sur la carte : à pas égal, deux sommets d'une même diagonale
// montent ensemble.
constexpr std::string_view kVertexShader = R"GLSL(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texture_uv;
layout(location = 2) in float a_wave_step;

uniform mat4 u_view_projection;
uniform float u_wave_height;
uniform float u_wave_pitch;
uniform float u_phase_degrees;

out vec2 v_texture_uv;
out vec2 v_world_xz;
out float v_wave;
out float v_fog_kept;

void main() {
    v_texture_uv = a_texture_uv;
    v_world_xz = a_position.xz;
    // RETRANCHÉE, ET NON AJOUTÉE : l'axe vertical du fichier descend, celui de
    // la scène monte. Le signe ne se voit pas à l'œil — il vaut une demi-période
    // de phase — mais l'inverser rendrait fausse la comparaison avec le client.
    float wave = u_wave_height * cos(radians(a_wave_step * u_wave_pitch + u_phase_degrees));
    v_wave = wave;
    gl_Position = u_view_projection * vec4(a_position.x, a_position.y - wave, a_position.z, 1.0);
    v_fog_kept = FogKeptPart(gl_Position.w);
}
)GLSL";

// L'eau ne reçoit PAS la lumière de la carte : le client peint ses quatre
// sommets d'un blanc fixe et ne module que l'alpha. Lui appliquer l'éclairage
// la teindrait d'une couleur que le jeu ne lui donne jamais.
//
// LA NUIT, ELLE, LA TOUCHE : l'heure et la nuit de la carte l'assombrissent du
// même facteur que la couleur du sol, un en plein jour.
//
// LA PROFONDEUR, quand le joueur la demande, remplace l'opacité unique du
// client : l'eau est claire et presque transparente sur un haut-fond, sombre et
// opaque au large. La part d'eau profonde suit la loi de Beer-Lambert, `1 −
// e^(−d / kDepthFalloff)`. La profondeur se lit dans la grille de
// `WaterDepthMap`, moins la vague de l'instant. Là où la grille ne mesure rien
// — un trou, ou hors de son emprise —, l'eau garde l'opacité du client.
constexpr std::string_view kFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
in vec2 v_world_xz;
in float v_wave;
in float v_fog_kept;

uniform sampler2D u_texture;
uniform float u_opacity;
// Ce que l'heure et la nuit laissent de la lumière : voir `WaterRenderer::Draw`.
uniform vec3 u_sky_light;

uniform bool u_depth_tint;
uniform sampler2D u_depth_map;
// L'emprise de la grille, en points : son premier point et son nombre.
uniform vec2 u_depth_first;
uniform vec2 u_depth_size;
uniform float u_depth_row_zero_z;
uniform float u_depth_spacing;
uniform float u_depth_range;

// LES RIDES : chaque anneau par sa position (x, z) dans le monde et son âge,
// de 0 à 1. Voir `WaterRipples`.
uniform int u_ripple_count;
uniform vec3 u_ripples[48];
uniform float u_ripple_max_radius;

out vec4 frag_color;

// En unités du fichier : la profondeur où l'eau a pris 63 % de sa teinte de
// large.
const float kDepthFalloff = 8.0;
const float kShallowOpacity = 0.25;
const float kDeepOpacity = 0.9;
// Ce que la profondeur fait de la couleur de la texture : éclaircie et verdie
// sur le sable, assombrie et bleuie au large.
const vec3 kShallowTint = vec3(1.08, 1.16, 1.1);
const vec3 kDeepTint = vec3(0.5, 0.64, 0.82);
// Sous ce poids, le texel ne mesure rien qui vaille.
const float kMeasuredFloor = 0.01;

// En unités du monde : l'épaisseur d'un anneau à sa naissance et en fin de vie.
const float kRingWidthYoung = 0.35;
const float kRingWidthOld = 1.1;
// Le second anneau, plus fin, suit le premier à cette part de son rayon.
const float kInnerRingShare = 0.6;
const float kInnerRingStrength = 0.5;
// Ce qu'un anneau plein éclaircit l'eau, et ce qu'il lui ajoute d'opacité.
const float kRippleWhiten = 0.45;
const float kRippleOpacity = 0.2;

// L'anneau grandit vite puis ralentit, comme une onde qui s'amortit, et
// s'efface au carré de ce qui lui reste à vivre.
float RippleAt(vec2 point) {
    float sum = 0.0;
    for (int index = 0; index < u_ripple_count; ++index) {
        vec3 ring = u_ripples[index];
        float age = ring.z;
        float radius = u_ripple_max_radius * sqrt(age);
        float from_center = distance(point, ring.xy);
        float width = mix(kRingWidthYoung, kRingWidthOld, age);
        float outer = 1.0 - smoothstep(0.0, width, abs(from_center - radius));
        float inner = 1.0 - smoothstep(0.0, width * kInnerRingShare,
                                       abs(from_center - radius * kInnerRingShare));
        float fade = (1.0 - age) * (1.0 - age);
        sum += (outer + inner * kInnerRingStrength) * fade;
    }
    return min(sum, 1.0);
}

void main() {
    // L'alpha vient du réglage, pas de la texture : les images d'eau sont des
    // JPEG, donc opaques. Sans lui, la nappe cacherait le fond au lieu de le
    // voiler.
    vec3 color = texture(u_texture, v_texture_uv).rgb * u_sky_light;
    float opacity = u_opacity;
    if (u_depth_tint) {
        // Le point de grille sous le fragment, puis le centre de son texel.
        vec2 point = vec2(v_world_xz.x, u_depth_row_zero_z - v_world_xz.y) / u_depth_spacing;
        vec2 uv = (point - u_depth_first + 0.5) / u_depth_size;
        vec2 texel = texture(u_depth_map, uv).rg;
        bool inside = all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0)));
        float measured = inside ? texel.g : 0.0;
        if (measured > kMeasuredFloor) {
            // La grille est prémultipliée : voir `WaterDepthImage`.
            float depth = max(texel.r / texel.g * u_depth_range - v_wave, 0.0);
            float deep = 1.0 - exp(-depth / kDepthFalloff);
            color = mix(color, color * mix(kShallowTint, kDeepTint, deep), measured);
            opacity = mix(opacity, mix(kShallowOpacity, kDeepOpacity, deep), measured);
        }
    }
    if (u_ripple_count > 0) {
        float ripple = RippleAt(v_world_xz);
        color = mix(color, u_sky_light, ripple * kRippleWhiten);
        opacity = min(1.0, opacity + ripple * kRippleOpacity);
    }
    frag_color = vec4(Fogged(color, v_fog_kept), opacity);
}
)GLSL";

// 🔴 LE TABLEAU DU SHADER A LA TAILLE DE `kMaxWaterRipples`, écrite en toutes
// lettres : un GLSL ne lit pas une constante C++.
constexpr std::size_t kShaderRippleSlots = 48;
static_assert(kShaderRippleSlots == kMaxWaterRipples);

}  // namespace

WaterRenderer::WaterRenderer(WaterRenderer&& other) noexcept
    : program_(std::move(other.program_)),
      animations_(std::move(other.animations_)),
      zones_(std::move(other.zones_)),
      vertex_array_(other.vertex_array_),
      vertex_buffer_(other.vertex_buffer_),
      foam_program_(std::move(other.foam_program_)),
      foam_zones_(std::move(other.foam_zones_)),
      foam_vertex_array_(other.foam_vertex_array_),
      foam_vertex_buffer_(other.foam_vertex_buffer_),
      shore_foam_shown_(other.shore_foam_shown_),
      depth_tint_(std::move(other.depth_tint_)),
      depth_tint_shown_(other.depth_tint_shown_) {
  other.vertex_array_ = 0;
  other.vertex_buffer_ = 0;
  other.foam_vertex_array_ = 0;
  other.foam_vertex_buffer_ = 0;
}

WaterRenderer& WaterRenderer::operator=(WaterRenderer&& other) noexcept {
  if (this != &other) {
    program_ = std::move(other.program_);
    animations_ = std::move(other.animations_);
    zones_ = std::move(other.zones_);
    std::swap(vertex_array_, other.vertex_array_);
    std::swap(vertex_buffer_, other.vertex_buffer_);
    foam_program_ = std::move(other.foam_program_);
    foam_zones_ = std::move(other.foam_zones_);
    std::swap(foam_vertex_array_, other.foam_vertex_array_);
    std::swap(foam_vertex_buffer_, other.foam_vertex_buffer_);
    shore_foam_shown_ = other.shore_foam_shown_;
    depth_tint_ = std::move(other.depth_tint_);
    depth_tint_shown_ = other.depth_tint_shown_;
  }
  return *this;
}

WaterRenderer::~WaterRenderer() {
  if (vertex_buffer_ != 0) {
    glDeleteBuffers(1, &vertex_buffer_);
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
  }
  if (foam_vertex_buffer_ != 0) {
    glDeleteBuffers(1, &foam_vertex_buffer_);
  }
  if (foam_vertex_array_ != 0) {
    glDeleteVertexArrays(1, &foam_vertex_array_);
  }
}

core::Result<WaterRenderer> WaterRenderer::Create() {
  auto program = GlProgram::Link(WithFog(kVertexShader, kFogVertexGlsl),
                                 WithFog(kFragmentShader, kFogFragmentGlsl));
  if (!program) {
    return std::unexpected(program.error());
  }
  auto foam_program = LinkShoreFoamProgram();
  if (!foam_program) {
    return std::unexpected(foam_program.error());
  }
  WaterRenderer renderer;
  renderer.program_ = std::move(*program);
  renderer.foam_program_ = std::move(*foam_program);
  return renderer;
}

core::Result<void> WaterRenderer::Upload(const WaterPlane& plane, const ShoreFoam& shore_foam,
                                         const std::vector<WaterAnimation>& animations) {
  zones_ = plane.zones;
  if (auto uploaded = UploadShoreFoam(shore_foam); !uploaded) {
    return uploaded;
  }

  animations_.clear();
  animations_.reserve(animations.size());
  for (const WaterAnimation& animation : animations) {
    UploadedAnimation uploaded;
    uploaded.type = animation.type;
    uploaded.frames.reserve(animation.frames.size());
    for (const formats::Image& frame : animation.frames) {
      // GL_REPEAT, et il n'est pas décoratif : la nappe pave par carrés de
      // quatre cubes, et le sommet du bord droit porte u = 1 quand celui du
      // carré suivant porte u = 0. En mode bordé, le filtrage y mélangerait le
      // dernier texel avec lui-même et poserait une couture tous les quatre
      // cubes.
      auto texture = GlTexture::Upload(frame, GlTexture::Filtering::kSharp);
      if (texture) {
        uploaded.frames.push_back(std::move(*texture));
      }
    }
    animations_.push_back(std::move(uploaded));
  }

  if (plane.vertices.empty()) {
    return {};
  }

  if (vertex_array_ == 0) {
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &vertex_buffer_);
  }

  glBindVertexArray(vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(plane.vertices.size() * sizeof(WaterVertex)),
               plane.vertices.data(), GL_STATIC_DRAW);

  const auto stride = static_cast<GLsizei>(sizeof(WaterVertex));
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(WaterVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(WaterVertex, texture_uv)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(WaterVertex, wave_step)));
  glBindVertexArray(0);

  return {};
}

const GlTexture* WaterRenderer::FrameOf(std::int32_t type, int frame) const {
  const auto found = std::ranges::find(animations_, type, &UploadedAnimation::type);
  if (found == animations_.end() || found->frames.empty()) {
    return nullptr;
  }
  const auto index = static_cast<std::size_t>(frame) % found->frames.size();
  return &found->frames[index];
}

void WaterRenderer::Draw(const Camera& camera, float aspect_ratio, std::uint32_t elapsed_ms,
                         const SceneFog& fog, const glm::vec3& sky_light,
                         std::span<const glm::vec3> ripples) const {
  if (zones_.empty() || vertex_array_ == 0) {
    return;
  }

  glEnable(GL_DEPTH_TEST);
  // 🔴 LA PROFONDEUR SE LIT MAIS NE S'ÉCRIT PAS. La nappe est transparente :
  // en écrivant sa profondeur, la moitié arrière d'une même nappe se ferait
  // rejeter par sa moitié avant, et l'eau se couvrirait de plaques manquantes
  // dont la forme dépendrait de l'ordre des sommets.
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  // Même raison que le terrain : les faces ne sont pas orientées de façon
  // cohérente, et en éliminer ferait disparaître des morceaux de nappe.
  glDisable(GL_CULL_FACE);

  const glm::mat4 view_projection = camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix();
  program_.Use();
  program_.SetMatrix4("u_view_projection", view_projection);
  program_.SetInt("u_texture", 0);
  program_.SetFloat("u_opacity", kWaterOpacity);
  program_.SetVector3("u_sky_light", sky_light);
  SetFogUniforms(program_, fog);
  const bool depth_tinted = depth_tint_shown_ && depth_tint_.texture.valid();
  program_.SetInt("u_depth_tint", depth_tinted ? 1 : 0);
  if (depth_tinted) {
    depth_tint_.texture.Bind(1);
    program_.SetInt("u_depth_map", 1);
    program_.SetVector2("u_depth_first", depth_tint_.first);
    program_.SetVector2("u_depth_size", depth_tint_.size);
    program_.SetFloat("u_depth_row_zero_z", depth_tint_.row_zero_z);
    program_.SetFloat("u_depth_spacing", kWaterDepthSpacing);
    program_.SetFloat("u_depth_range", kWaterDepthRange);
  }
  const std::span<const glm::vec3> drawn_ripples =
      ripples.first(std::min(ripples.size(), kShaderRippleSlots));
  program_.SetInt("u_ripple_count", static_cast<int>(drawn_ripples.size()));
  if (!drawn_ripples.empty()) {
    program_.SetVector3Array("u_ripples", drawn_ripples);
    program_.SetFloat("u_ripple_max_radius", kRippleMaxRadius);
  }

  glBindVertexArray(vertex_array_);
  for (const WaterZoneMesh& zone : zones_) {
    const GlTexture* frame = FrameOf(zone.settings.type, WaterFrameAt(zone.settings, elapsed_ms));
    if (frame == nullptr || !frame->valid()) {
      continue;
    }
    frame->Bind(0);
    program_.SetFloat("u_wave_height", zone.settings.wave_height);
    program_.SetFloat("u_wave_pitch", zone.settings.wave_pitch);
    program_.SetFloat("u_phase_degrees", WaterPhaseAt(zone.settings, elapsed_ms));
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(zone.first_vertex),
                 static_cast<GLsizei>(zone.vertex_count));
  }
  glBindVertexArray(0);

  // 🔴 APRÈS TOUTE LA NAPPE : l'écume se pose sur l'eau, jamais dessous.
  if (shore_foam_shown_) {
    DrawShoreFoam(view_projection, elapsed_ms, fog, sky_light);
  }

  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

}  // namespace ro::render
