#include "ro/render/water_renderer.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/fog_shader.h"
#include "ro/render/lava_glow.h"
#include "ro/render/water_reflection.h"
#include "ro/render/water_ripples.h"

#include "scene_glow.h"
#include "water_effect_mirror.h"
#include "water_scene_copy.h"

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
out float v_world_y;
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
    v_world_y = a_position.y - wave;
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
//
// LA LAVE N'EST PAS UNE EAU : ni la profondeur, ni les rides, ni les reflets ne
// la touchent — voir `WaterRenderer::Draw`. Quand elle éclaire, ses texels
// chauds luisent d'eux-mêmes, la nuit comprise : ils s'ajoutent à l'image et
// entrent dans la lueur de la scène. Ses texels froids prennent sa propre
// lumière. Voir `ro/render/lava_glow.h`.
constexpr std::string_view kFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
in vec2 v_world_xz;
in float v_world_y;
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

// Un quand la nappe est une lave qui éclaire, zéro sinon.
uniform float u_lava_glow;
// La lumière que cette lave jette sur ses propres texels froids.
uniform vec3 u_lava_ember;

// LES EFFETS RETOURNÉS sous ce plan d'eau, et leur part dans l'image ; zéro
// quand aucun ne se reflète. Voir `ro/render/effect_mirror.h`.
uniform sampler2D u_effect_mirror;
uniform float u_effect_share;

layout(location = 0) out vec4 frag_color;
// LA LUEUR, que le halo des effets relit : voir `BloomPass`. Seule une lave
// qui éclaire l'a en écriture.
layout(location = 1) out vec4 glow_color;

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
// Sous cette opacité, la nappe ne montre rien : la couleur ne s'y divise plus.
const float kVisibleOpacityFloor = 0.01;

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

// L'image est peinte sous l'eau AU REPOS ; une vague qui monte de `v_wave`
// remonte deux fois autant ce qu'elle reflète.
vec4 EffectReflection() {
    if (u_effect_share <= 0.0) {
        return vec4(0.0);
    }
    vec3 at = vec3(v_world_xz.x, v_world_y + 2.0 * v_wave, v_world_xz.y);
    vec4 clip = u_reflect_view_projection * vec4(at, 1.0);
    vec4 seen = texture(u_effect_mirror, clip.xy / clip.w * 0.5 + 0.5);
    return min(seen, vec4(1.0)) * u_effect_share;
}

void main() {
    // L'alpha vient du réglage, pas de la texture : les images d'eau sont des
    // JPEG, donc opaques. Sans lui, la nappe cacherait le fond au lieu de le
    // voiler.
    vec3 surface = texture(u_texture, v_texture_uv).rgb;
    float heat = u_lava_glow * LavaHeat(surface);
    // Un texel froid reçoit le ciel, et de sa lave une lueur qui ne l'éclaire
    // pas au-delà du plein jour ; un texel chaud luit de lui-même.
    vec3 lit = max(u_sky_light, min(u_sky_light + u_lava_ember, vec3(1.0)));
    vec3 color = surface * mix(lit, vec3(1.0), heat);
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
    // LE REFLET se mêle À L'IMAGE, pas à la seule couleur de l'eau : sa part
    // `a` remplace d'autant ce que l'eau et le fond montraient ensemble. La
    // couleur relue est déjà embrumée, comme la scène d'où elle vient.
    vec3 fogged = Fogged(color, v_fog_kept);
    vec4 mirrored = WaterReflectionAt(vec3(v_world_xz.x, v_world_y, v_world_xz.y));
    float blended = mix(opacity, 1.0, mirrored.a);
    // La couleur, déjà pesée de l'opacité que le mélange lui donnera.
    vec3 painted = fogged * opacity * (1.0 - mirrored.a) + mirrored.rgb * mirrored.a;
    vec4 effects = EffectReflection();
    blended = mix(blended, 1.0, effects.a);
    painted = painted * (1.0 - effects.a) + effects.rgb;
    // Le brouillard éteint la lueur avec la lave qui la porte.
    vec3 glowing = surface * (heat * v_fog_kept);
    if (u_lava_glow > 0.0) {
        // 🔴 LE MÉLANGE NE REPÈSE PAS CETTE COULEUR — voir `Draw` — : la lueur
        // des texels chauds S'AJOUTE à l'image, et la lave ne cache rien de
        // plus que celle du client.
        frag_color = vec4(painted + glowing * kLavaEmission, blended);
    } else if (u_effect_share > 0.0) {
        // Déjà pesée, elle aussi : une lueur reflétée S'AJOUTE à l'image.
        frag_color = vec4(painted, blended);
    } else {
        frag_color = vec4(painted / max(blended, kVisibleOpacityFloor), blended);
    }
    // UNE BRAISE N'A PAS DE BLEU : ajouté à un rouge déjà plein, il ferait
    // virer le halo au rose.
    glow_color = vec4(vec3(glowing.rg, 0.0) * kLavaHaloShare, blended);
}
)GLSL";

// 🔴 LE TABLEAU DU SHADER A LA TAILLE DE `kMaxWaterRipples`, écrite en toutes
// lettres : un GLSL ne lit pas une constante C++.
constexpr std::size_t kShaderRippleSlots = 48;
static_assert(kShaderRippleSlots == kMaxWaterRipples);

// Les niveaux d'eau qui reflètent les effets dans une même image : les plus
// proches de ce que vise la caméra. Les autres gardent le reflet du décor.
constexpr std::size_t kMirroredLevels = 3;

// L'axe vertical du fichier descend, celui de la scène monte.
float RestHeightOf(const WaterZoneMesh& zone) { return -zone.settings.level; }

}  // namespace

struct WaterRenderer::LevelMirror {
  WaterEffectMirror image;
  float water_level = 0.0F;
  bool shown = false;
};

WaterRenderer::WaterRenderer() = default;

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
      depth_tint_shown_(other.depth_tint_shown_),
      lava_tint_(std::move(other.lava_tint_)),
      lava_glow_shown_(other.lava_glow_shown_),
      reflection_(other.reflection_),
      scene_copy_(std::move(other.scene_copy_)),
      effect_mirrors_(std::move(other.effect_mirrors_)) {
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
    lava_tint_ = std::move(other.lava_tint_);
    lava_glow_shown_ = other.lava_glow_shown_;
    reflection_ = other.reflection_;
    scene_copy_ = std::move(other.scene_copy_);
    effect_mirrors_ = std::move(other.effect_mirrors_);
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
  auto program = GlProgram::Link(
      WithFog(kVertexShader, kFogVertexGlsl),
      WithFog(WithFog(WithFog(kFragmentShader, kFogFragmentGlsl), WaterReflectionGlsl()),
              LavaGlowGlsl()));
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
    uploaded.glow = LavaGlowOf(animation);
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

LavaGlow WaterRenderer::GlowOf(std::int32_t type) const {
  const auto found = std::ranges::find(animations_, type, &UploadedAnimation::type);
  return found != animations_.end() ? found->glow : LavaGlow();
}

LavaLight WaterRenderer::LavaLightAt(std::uint32_t elapsed_ms) const {
  if (!lava_glow_shown_ || !lava_tint_.texture.valid()) {
    return LavaLight();
  }
  return LavaLight{.map = &lava_tint_.texture,
                   .box = lava_tint_.box,
                   .levels = lava_tint_.levels,
                   .color = LavaLightColorAt(lava_tint_.color, elapsed_ms)};
}

void WaterRenderer::Draw(const Camera& camera, float aspect_ratio, std::uint32_t elapsed_ms,
                         const SceneFog& fog, const glm::vec3& sky_light,
                         std::span<const glm::vec3> ripples,
                         const MirroredEffectsPaint& mirrored_effects) const {
  if (zones_.empty() || vertex_array_ == 0) {
    return;
  }

  // AVANT TOUT ÉTAT DE LA NAPPE : ce dessin-là pose le sien.
  PaintEffectMirrors(camera, mirrored_effects);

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
  if (!drawn_ripples.empty()) {
    program_.SetVector3Array("u_ripples", drawn_ripples);
    program_.SetFloat("u_ripple_max_radius", kRippleMaxRadius);
  }
  // La scène ne se copie que pour une eau : la lave ne mire rien.
  const bool any_water = std::ranges::any_of(
      zones_, [this](const WaterZoneMesh& zone) { return !GlowOf(zone.settings.type).lava(); });
  const bool mirrored = any_water && PrepareReflection(camera, aspect_ratio, view_projection);

  glBindVertexArray(vertex_array_);
  for (const WaterZoneMesh& zone : zones_) {
    const GlTexture* frame = FrameOf(zone.settings.type, WaterFrameAt(zone.settings, elapsed_ms));
    if (frame == nullptr || !frame->valid()) {
      continue;
    }
    frame->Bind(0);
    // 🔴 LA LAVE N'EST PAS UNE EAU : ce qui s'ajoute au rendu du client pour
    // l'eau — la profondeur, les rides, les reflets — ne la touche pas.
    const LavaGlow glow = GlowOf(zone.settings.type);
    const bool lava = glow.lava();
    const bool glowing = lava && lava_glow_shown_;
    program_.SetInt("u_depth_tint", depth_tinted && !lava ? 1 : 0);
    program_.SetInt("u_ripple_count", lava ? 0 : static_cast<int>(drawn_ripples.size()));
    program_.SetFloat("u_reflection", mirrored && !lava ? reflection_ : 0.0F);
    const bool effects_mirrored = mirrored && !lava && BindEffectMirror(zone);
    program_.SetFloat("u_effect_share",
                      effects_mirrored ? reflection_ * water_reflection::kReflectionShare : 0.0F);
    // Les texels froids d'une lave qui éclaire prennent sa lueur.
    program_.SetFloat("u_lava_glow", glowing ? 1.0F : 0.0F);
    program_.SetVector3("u_lava_ember",
                        glowing ? LavaSelfLightAt(glow, elapsed_ms) : glm::vec3(0.0F));
    program_.SetFloat("u_wave_height", zone.settings.wave_height);
    program_.SetFloat("u_wave_pitch", zone.settings.wave_pitch);
    program_.SetFloat("u_phase_degrees", WaterPhaseAt(zone.settings, elapsed_ms));
    // 🔴 SEULE UNE LAVE QUI ÉCLAIRE OUVRE LA LUEUR DE LA SCÈNE : une eau y
    // écrirait du noir, et voilerait le halo de ce qui luit derrière elle.
    const bool glow_open = glowing && scene_glow::Open();
    const bool weighed = glowing || effects_mirrored;
    if (weighed) {
      // Sa couleur sort déjà pesée de son opacité, sa lueur ajoutée : le
      // mélange la prend telle quelle. L'alpha de la cible se mêle comme
      // celui d'une eau.
      glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(zone.first_vertex),
                 static_cast<GLsizei>(zone.vertex_count));
    if (weighed) {
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    if (glow_open) {
      scene_glow::Close();
    }
  }
  glBindVertexArray(0);

  // 🔴 APRÈS TOUTE LA NAPPE : l'écume se pose sur l'eau, jamais dessous.
  if (shore_foam_shown_) {
    DrawShoreFoam(view_projection, elapsed_ms, fog, sky_light);
  }

  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void WaterRenderer::PaintEffectMirrors(const Camera& camera,
                                       const MirroredEffectsPaint& paint) const {
  for (LevelMirror& mirror : effect_mirrors_) {
    mirror.shown = false;
  }
  GLint scene = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
  // LES MÊMES CONDITIONS QUE LE REFLET DU DÉCOR : voir `PrepareReflection`.
  if (!paint || reflection_ <= 0.0F || camera.orthographic() || scene == 0) {
    return;
  }
  std::vector<float> levels;
  for (const WaterZoneMesh& zone : zones_) {
    if (!GlowOf(zone.settings.type).lava()) {
      levels.push_back(RestHeightOf(zone));
    }
  }
  std::ranges::sort(levels, {}, [&camera](float level) {
    return std::pair(std::abs(level - camera.look_at.y), level);
  });
  const auto repeated = std::ranges::unique(levels);
  levels.erase(repeated.begin(), repeated.end());
  levels.resize(std::min(levels.size(), kMirroredLevels));
  if (effect_mirrors_.size() < levels.size()) {
    effect_mirrors_.resize(levels.size());
  }
  for (std::size_t rank = 0; rank < levels.size(); ++rank) {
    LevelMirror& mirror = effect_mirrors_[rank];
    mirror.water_level = levels[rank];
    mirror.shown = mirror.image.Paint(levels[rank], paint);
  }
}

bool WaterRenderer::BindEffectMirror(const WaterZoneMesh& zone) const {
  const auto found = std::ranges::find_if(effect_mirrors_, [&zone](const LevelMirror& mirror) {
    return mirror.shown && mirror.water_level == RestHeightOf(zone);
  });
  if (found == effect_mirrors_.end()) {
    return false;
  }
  constexpr int kEffectMirrorUnit = 4;
  glActiveTexture(GL_TEXTURE0 + kEffectMirrorUnit);
  glBindTexture(GL_TEXTURE_2D, found->image.texture());
  glActiveTexture(GL_TEXTURE0);
  program_.SetInt("u_effect_mirror", kEffectMirrorUnit);
  return true;
}

bool WaterRenderer::PrepareReflection(const Camera& camera, float aspect_ratio,
                                      const glm::mat4& view_projection) const {
  // ⚠ EN PERSPECTIVE SEULEMENT : une vue orthogonale — l'aperçu de carte — n'a
  // pas d'œil d'où partir, et sa profondeur ne se convertit pas en distance de
  // la même façon.
  if (reflection_ <= 0.0F || camera.orthographic()) {
    return false;
  }
  if (scene_copy_ == nullptr) {
    scene_copy_ = std::make_unique<WaterSceneCopy>();
  }
  if (!scene_copy_->Capture()) {
    return false;
  }
  constexpr int kSceneColorUnit = 2;
  constexpr int kSceneDepthUnit = 3;
  glActiveTexture(GL_TEXTURE0 + kSceneColorUnit);
  glBindTexture(GL_TEXTURE_2D, scene_copy_->color_texture());
  glActiveTexture(GL_TEXTURE0 + kSceneDepthUnit);
  glBindTexture(GL_TEXTURE_2D, scene_copy_->depth_texture());
  glActiveTexture(GL_TEXTURE0);
  program_.SetInt("u_scene_color", kSceneColorUnit);
  program_.SetInt("u_scene_depth", kSceneDepthUnit);
  program_.SetMatrix4("u_reflect_view_projection", view_projection);
  const glm::mat4 projection = camera.ProjectionMatrix(aspect_ratio);
  program_.SetVector2("u_reflect_depth_terms", glm::vec2(projection[2][2], projection[3][2]));
  program_.SetVector3("u_reflect_eye", camera.Position());
  return true;
}

}  // namespace ro::render
