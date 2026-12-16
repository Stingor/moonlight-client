#include "ro/render/effect_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include <glad/glad.h>

#include <glm/gtc/matrix_transform.hpp>

#include "ro/core/log.h"
#include "ro/render/dye_shader.h"
#include "ro/render/effect_laid.h"
#include "ro/render/effect_mirror.h"
#include "ro/render/effect_panel_depth.h"
#include "ro/render/effect_quad_depth.h"
#include "ro/render/effect_render_word.h"
#include "ro/render/effect_scene.h"
#include "ro/render/effect_texture_touchup.h"
#include "ro/render/fog_shader.h"
#include "ro/render/point_light_shader.h"
#include "ro/render/scene_light_shader.h"
#include "ro/render/sprite_billboard.h"
#include "ro/render/sun_shadow_map.h"

#include "effect_blend.h"
#include "effect_vertex.h"
#include "scene_glow.h"

namespace ro::render {
namespace {

// Les facteurs qu'un fichier tait : une addition, que l'alpha de la source pèse.
constexpr GLenum kSilentSourceBlend = GL_SRC_ALPHA;
constexpr GLenum kSilentDestinationBlend = GL_ONE;

// Le même panneau que pour un sprite : la FORME face à l'écran, la PROFONDEUR
// d'un panneau debout au même endroit. Voir sprite_billboard.h.
constexpr std::string_view kVertexShader = R"GLSL(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texture_uv;
layout(location = 2) in vec4 a_tint;
layout(location = 3) in vec3 a_depth_position;
// Un pour un quad dont le seau se vide sous le brouillard, zéro sinon.
layout(location = 4) in float a_fogged;
// Un pour un quad APLATI au premier plan : sa texture se pose sans correction
// de perspective, comme sur un sommet dont la profondeur est la même partout.
layout(location = 5) in float a_affine;
// Zéro pour une lueur, un pour un SOLIDE, deux pour une IMAGE : voir
// `EffectLighting` et `EffectQuadFacesCamera`.
layout(location = 6) in float a_lit;
// La hauteur d'eau où le quad se coupe : voir `EffectWaterSide`.
layout(location = 7) in float a_water_level;

uniform mat4 u_view_projection;

out vec2 v_texture_uv;
noperspective out vec2 v_texture_uv_affine;
flat out float v_affine;
out vec4 v_tint;
out float v_fog_kept;
flat out float v_lit;
flat out float v_water_level;

void main() {
    v_water_level = a_water_level;
    v_lit = a_lit;
    v_world_position = a_position;
    // Les sommets ne portent pas de normale : le décalage se fait vers le ciel.
    SunShadowProject(a_position, vec3(0.0, 1.0, 0.0));
    v_texture_uv = a_texture_uv;
    v_texture_uv_affine = a_texture_uv;
    v_affine = a_affine;
    v_tint = a_tint;
    vec4 drawn = u_view_projection * vec4(a_position, 1.0);
    vec4 upright = u_view_projection * vec4(a_depth_position, 1.0);
    float z = upright.w > 0.0001 ? upright.z * drawn.w / upright.w : drawn.z;
    gl_Position = vec4(drawn.xy, z, drawn.w);
    v_fog_kept = mix(1.0, FogKeptPart(drawn.w), a_fogged);
}
)GLSL";

// LES TEXELS VIDES SE REJETTENT, et c'est le client qui l'exige.
//
// On a cru pouvoir s'en passer : un effet ADDITIF n'écrit rien là où sa texture
// est noire, et le raisonnement tenait tant que toutes les couches étaient
// additives. Elles ne le sont pas. Une couche d'Angelus.str se mélange « un
// vers zéro » — elle REMPLACE ce qui est dessous, et le mélange ignore alors
// l'alpha : le fond à couleur clé de la texture se peint en plein, un
// rectangle opaque au-dessus du personnage.
//
// Le client passe ses primitives mélangées avec un TEST D'ALPHA : seuil un,
// comparaison « supérieur ou égal », posé autour de tout le lot. Le test porte
// sur l'alpha FINAL, texture et teinte multipliées : un
// effet qui s'éteint disparaît par là aussi.
constexpr std::string_view kFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
noperspective in vec2 v_texture_uv_affine;
flat in float v_affine;
in vec4 v_tint;
in float v_fog_kept;
flat in float v_lit;
flat in float v_water_level;

uniform sampler2D u_texture;
// La position de la caméra : la face éclairée est celle qu'elle voit.
uniform vec3 u_eye;
// Ce que l'ombre du soleil laisse à une image : voir `SunShadowView::sprite_shade`.
uniform vec3 u_sun_shade;
// Ce qui se garde autour de la hauteur d'eau : un au-dessus, moins un
// au-dessous, zéro pour tout.
uniform float u_water_side;

layout(location = 0) out vec4 frag_color;
// LA LUEUR, que le halo des effets relit : voir `BloomPass`. Elle reçoit la
// même couleur ; c'est le masque d'écriture qui n'y laisse passer que les
// mélanges additifs.
layout(location = 1) out vec4 glow_color;

// Le seuil du client : un sur deux cent cinquante-cinq.
const float kAlphaReference = 1.0 / 255.0;

void main() {
    vec3 surface_normal = PointSurfaceNormal();
    vec2 uv = v_affine > 0.5 ? v_texture_uv_affine : v_texture_uv;
    vec4 color = texture(u_texture, uv) * v_tint;
    // La teinture d'un effet de chapeau : voir `dye_shader.h`.
    color = Dyed(color);
    if (color.a < kAlphaReference || u_water_side * (v_world_position.y - v_water_level) < 0.0) {
        discard;
    }
    vec3 light = vec3(1.0);
    if (v_lit > 1.5) {
        // UNE IMAGE s'éclaire comme un corps : l'heure et l'ombre du soleil, pas
        // la lumière de la carte.
        light = mix(u_sun_shade, vec3(1.0), SunVisibility()) * u_daylight +
                PointSurfaceLighting(surface_normal);
    } else if (v_lit > 0.5) {
        // UN QUAD D'EFFET SE MONTRE DES DEUX CÔTÉS, et c'est la face vue qui
        // s'éclaire : celle d'une pointe tournée vers le soleil, ou son dos.
        vec3 seen = dot(surface_normal, u_eye - v_world_position) < 0.0 ? -surface_normal
                                                                         : surface_normal;
        vec3 sunlit;
        vec3 shaded;
        SceneLighting(clamp(dot(seen, u_light_direction), 0.0, 1.0), true, 1.0, sunlit, shaded);
        light = mix(shaded, sunlit, SunVisibility()) + PointSurfaceLighting(surface_normal);
    }
    frag_color = vec4(Fogged(color.rgb * light, v_fog_kept), color.a);
    glow_color = frag_color;
}
)GLSL";

constexpr std::size_t kVerticesPerQuad = 6;

// L'emplacement de `a_lit`, et ses trois valeurs.
constexpr GLuint kLitAttribute = 6;
constexpr GLuint kWaterLevelAttribute = 7;
constexpr float kLitGlow = 0.0F;
constexpr float kLitSolid = 1.0F;
constexpr float kLitPicture = 2.0F;

// LE COSINUS AU-DELÀ DUQUEL UN QUAD FAIT FACE À LA CAMÉRA : cinq degrés. Un
// bâtisseur tourné vers elle arrondit ses angles au degré ; une géométrie posée
// dans le monde ne s'aligne jamais sur une caméra qui plonge.
constexpr float kFacingCosine = 0.996F;

// L'alpha le plus haut qu'un sommet porte.
constexpr std::uint8_t kOpaqueAlpha = 255;

// Les six sommets d'un quad, pris dans ses quatre coins : deux triangles qui
// partagent la diagonale du premier au troisième.
constexpr std::array<std::size_t, kVerticesPerQuad> kQuadVertexOrder = {0, 1, 2, 0, 2, 3};

float SquaredDistance(const glm::vec3& left, const glm::vec3& right) {
  const glm::vec3 delta = left - right;
  return glm::dot(delta, delta);
}

}  // namespace

bool EffectQuadFacesCamera(const EffectWorldQuad& quad, const glm::vec3& view_forward) {
  const glm::vec3 across =
      glm::cross(quad.corners[1] - quad.corners[0], quad.corners[3] - quad.corners[0]);
  const float span = glm::length(across);
  return span > 0.0F && std::abs(glm::dot(across / span, view_forward)) > kFacingCosine;
}

bool EffectBlendReceivesLight(std::int32_t source_blend, std::int32_t destination_blend) {
  const GLenum source = BlendFactorOf(source_blend, kSilentSourceBlend);
  const GLenum destination = BlendFactorOf(destination_blend, kSilentDestinationBlend);
  return (source == GL_SRC_ALPHA || source == GL_ONE) &&
         (destination == GL_ONE_MINUS_SRC_ALPHA || destination == GL_ZERO);
}

// Un quad prêt à dessiner : sa géométrie, sa texture, et son mélange à lui.
struct EffectRenderer::PreparedQuad {
  const GlTexture* texture = nullptr;
  GLenum blend_source = GL_SRC_ALPHA;
  GLenum blend_destination = GL_ONE;
  // La teinture de l'effet qui a posé ce quad, ou nul : un état du lot, comme
  // la texture et le mélange.
  const EffectDye* dye = nullptr;
  // ASSOMBRI : ce quad ajoutait au fond, et « assombrir » le peint en alpha.
  // Les quads alpha du même effet gardent leurs texels, seulement teints.
  bool darkened = false;
};

// POSE LA TEINTURE D'UN EFFET DE CHAPEAU sur un quad, commune aux trois
// entrées. ASSOMBRIR PEINT EN ALPHA ce qui s'ajoutait au fond : voir
// `EffectDye::darken`. Les autres quads gardent leur mélange.
void EffectRenderer::Dye(PreparedQuad& prepared, const EffectDye& dye) {
  prepared.dye = &dye;
  if (dye.darken && prepared.blend_destination == GL_ONE && prepared.blend_source != GL_ZERO) {
    prepared.blend_source = BlendFactorOf(kDarkenedBlendSource, GL_SRC_ALPHA);
    prepared.blend_destination = BlendFactorOf(kDarkenedBlendDestination, GL_ONE);
    prepared.darkened = true;
  }
}

glm::mat4 EffectRenderer::ViewProjectionOf(const Camera& camera, float aspect_ratio) const {
  const glm::mat4 upright = camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix();
  return mirror_level_.has_value() ? upright * MirrorAcrossWater(*mirror_level_) : upright;
}

glm::vec3 EffectRenderer::EyeOf(const Camera& camera) const {
  glm::vec3 eye = camera.Position();
  if (mirror_level_.has_value()) eye.y = 2.0F * *mirror_level_ - eye.y;
  return eye;
}

// Commun aux trois entrées, et il faut qu'il le soit : ce qui suit — la
// profondeur qu'on n'éprouve pas, le mélange par quad, la remise en état — est
// une décision, et la dédoubler la ferait diverger au premier changement.
void EffectRenderer::PaintQuads(const glm::mat4& view_projection, const glm::vec3& eye,
                                DepthTest depth_test, const SceneFog& fog,
                                const EffectLighting& lighting) {
  if (prepared_.empty()) {
    return;
  }

  glBindVertexArray(vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(EffectVertex)),
               vertices_.data(), GL_STREAM_DRAW);

  // ⚠ UN PANNEAU D'EFFET ÉPROUVE LA PROFONDEUR, et le client non : il le peint
  // par-dessus le décor, qui ne le cache donc jamais. C'est un défaut du jeu
  // que l'on ne reproduit pas — une aura se voyait à travers l'arbre ou la
  // statue qui cachait son porteur.
  //
  // Le panneau ne se coupe pas pour autant dans le sol, alors que sa moitié
  // basse recouvre à l'écran du terrain plus proche que son ancre : il prend
  // la profondeur de ce terrain. Voir `EffectPanelDepthCorners`.
  //
  // Un QUAD DU MONDE éprouve la profondeur de ses vrais coins : sans l'épreuve,
  // les vingt-cinq pointes de terre recouvraient entièrement le personnage, là
  // où le client le montre ENTRE elles.
  //
  // L'écriture reste COUPÉE : ces quads sont mélangés, et deux d'entre eux qui
  // se croisent doivent se voir l'un l'autre. C'est le tri par profondeur qui
  // les ordonne entre eux — voir `EffectWorldQuadsBackToFront`.
  if (depth_test == DepthTest::kOn && !mirror_level_.has_value()) {
    glEnable(GL_DEPTH_TEST);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  const bool glowing = scene_glow::Open();

  program_.Use();
  program_.SetMatrix4("u_view_projection", view_projection);
  program_.SetInt("u_texture", 0);
  SetFogUniforms(program_, fog);
  program_.SetVector3("u_eye", eye);
  const bool over = mirror_level_.has_value() || water_side_ == EffectWaterSide::kOver;
  const bool under = !over && water_side_ == EffectWaterSide::kUnder;
  program_.SetFloat("u_water_side", over ? 1.0F : under ? -1.0F : 0.0F);
  SetSceneLightUniforms(program_, lighting.light);
  SetSunShadowUniforms(program_, lighting.sun, SunShadowLayer::kWorld);
  program_.SetVector3("u_sun_shade", lighting.sun.sprite_shade);
  SetPointLightUniforms(program_, lighting.points != nullptr ? *lighting.points : PointLightSet());

  // ⚠ LES QUADS VOISINS D'UNE MÊME TEXTURE ET D'UN MÊME MÉLANGE PARTENT
  // ENSEMBLE : l'ordre de dessin ne change pas, seul le nombre d'appels baisse.
  // Les particules d'un même émetteur en sont le cas type.
  const auto same_state = [this](std::size_t left, std::size_t right) {
    return prepared_[left].texture == prepared_[right].texture &&
           prepared_[left].blend_source == prepared_[right].blend_source &&
           prepared_[left].blend_destination == prepared_[right].blend_destination &&
           prepared_[left].dye == prepared_[right].dye &&
           prepared_[left].darkened == prepared_[right].darkened;
  };
  SetDyeUniforms(program_, nullptr, false);
  const EffectDye* dye_set = nullptr;
  bool darkened_set = false;
  for (std::size_t first = 0; first < prepared_.size();) {
    std::size_t end = first + 1;
    while (end < prepared_.size() && same_state(first, end)) {
      ++end;
    }
    if (prepared_[first].dye != dye_set || prepared_[first].darkened != darkened_set) {
      dye_set = prepared_[first].dye;
      darkened_set = prepared_[first].darkened;
      SetDyeUniforms(program_, dye_set, darkened_set);
    }
    prepared_[first].texture->Bind(0);
    if (mirror_level_.has_value()) {
      BlendIntoMirror(prepared_[first].blend_source, prepared_[first].blend_destination);
    } else {
      glBlendFunc(prepared_[first].blend_source, prepared_[first].blend_destination);
    }
    if (glowing) {
      const GLboolean adds = prepared_[first].blend_destination == GL_ONE ? GL_TRUE : GL_FALSE;
      glColorMaski(scene_glow::kDrawBuffer, adds, adds, adds, adds);
    }
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first * kVerticesPerQuad),
                 static_cast<GLsizei>((end - first) * kVerticesPerQuad));
    first = end;
  }

  if (glowing) {
    scene_glow::Close();
  }
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
  glBindVertexArray(0);
}

EffectRenderer::EffectRenderer() = default;

EffectRenderer::EffectRenderer(EffectRenderer&& other) noexcept
    : program_(std::move(other.program_)),
      depth_program_(std::move(other.depth_program_)),
      flames_(std::move(other.flames_)),
      textures_(std::move(other.textures_)),
      vertex_array_(other.vertex_array_),
      vertex_buffer_(other.vertex_buffer_),
      ordered_effects_(std::move(other.ordered_effects_)),
      ordered_lots_(std::move(other.ordered_lots_)),
      effect_quads_(std::move(other.effect_quads_)),
      painted_(std::move(other.painted_)),
      lot_textures_(std::move(other.lot_textures_)),
      prepared_(std::move(other.prepared_)),
      vertices_(std::move(other.vertices_)) {
  other.vertex_array_ = 0;
  other.vertex_buffer_ = 0;
}

EffectRenderer& EffectRenderer::operator=(EffectRenderer&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    depth_program_ = std::move(other.depth_program_);
    flames_ = std::move(other.flames_);
    textures_ = std::move(other.textures_);
    vertex_array_ = other.vertex_array_;
    vertex_buffer_ = other.vertex_buffer_;
    ordered_effects_ = std::move(other.ordered_effects_);
    ordered_lots_ = std::move(other.ordered_lots_);
    effect_quads_ = std::move(other.effect_quads_);
    painted_ = std::move(other.painted_);
    lot_textures_ = std::move(other.lot_textures_);
    prepared_ = std::move(other.prepared_);
    vertices_ = std::move(other.vertices_);
    other.vertex_array_ = 0;
    other.vertex_buffer_ = 0;
  }
  return *this;
}

EffectRenderer::~EffectRenderer() { Release(); }

void EffectRenderer::Release() noexcept {
  if (vertex_buffer_ != 0) {
    glDeleteBuffers(1, &vertex_buffer_);
    vertex_buffer_ = 0;
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<EffectRenderer> EffectRenderer::Create() {
  auto program = GlProgram::Link(
      WithPointLights(WithFog(WithSunShadow(kVertexShader, kSunShadowVertexGlsl), kFogVertexGlsl),
                      kPointLightVertexGlsl),
      WithPointLights(
          WithDye(WithFog(
              WithFog(WithSunShadow(kFragmentShader, kSunShadowFragmentGlsl), kFogFragmentGlsl),
              kSceneLightGlsl)),
          kPointLightFragmentGlsl, kPointLightGlsl));
  if (!program) {
    return std::unexpected(program.error());
  }

  EffectRenderer renderer;
  renderer.program_ = std::move(*program);
  // L'OMBRE DES EFFETS EST FACULTATIVE, comme les flammes.
  if (auto depth = LinkDepthProgram(); depth) {
    renderer.depth_program_ = std::move(*depth);
  } else {
    core::LogWarning("effets : la matière ne porte pas d'ombre — {}",
                     core::Describe(depth.error()));
  }
  // LES FLAMMES SONT FACULTATIVES : un pilote qui refuse leur nuanceur ne doit
  // pas emporter tous les autres effets avec lui.
  if (auto flames = FlameRenderer::Create(); flames) {
    renderer.flames_ = std::move(*flames);
  } else {
    core::LogWarning("effets : les flammes ne se peignent pas — {}",
                     core::Describe(flames.error()));
  }
  glGenVertexArrays(1, &renderer.vertex_array_);
  glGenBuffers(1, &renderer.vertex_buffer_);

  glBindVertexArray(renderer.vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, renderer.vertex_buffer_);
  const auto stride = static_cast<GLsizei>(sizeof(EffectVertex));
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, texture_uv)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, tint)));
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, depth_position)));
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, fogged)));
  glEnableVertexAttribArray(5);
  glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, affine)));
  glEnableVertexAttribArray(kLitAttribute);
  glVertexAttribPointer(kLitAttribute, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, lit)));
  glEnableVertexAttribArray(kWaterLevelAttribute);
  glVertexAttribPointer(kWaterLevelAttribute, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(EffectVertex, water_level)));
  glBindVertexArray(0);
  return renderer;
}

const GlTexture* EffectRenderer::TextureFor(const std::string& path, const formats::Image& image) {
  auto found = textures_.find(path);
  if (found == textures_.end()) {
    // kSprite : une image SEULE, adressée d'un bord à l'autre et sans
    // répétition — au bord, le filtrage irait chercher l'autre extrémité.
    //
    // 🔴 ET LA TEXTURE EST RETOUCHÉE, ce qui est le SEUL écart voulu du dépôt
    // avec le client de référence : son fond presque noir tombe à zéro, parce
    // qu'une vingtaine de couches additives l'empilent et lèvent tout leur
    // quad ; et son texel de bord prend celui d'à côté, parce que deux textures
    // de Storm Gust portent un cadre gris d'un texel laissé par l'outil de
    // dessin. Voir `effect_texture_touchup.h` et l'ADR 0049.
    auto uploaded = GlTexture::Upload(WithoutBlackPedestal(WithoutLeftoverFrame(image)),
                                      GlTexture::Filtering::kSprite);
    CachedTexture cached;
    if (uploaded) {
      cached.texture = std::move(*uploaded);
    }
    found = textures_.emplace(path, std::move(cached)).first;
  }
  found->second.used = true;
  return found->second.texture.valid() ? &found->second.texture : nullptr;
}

void EffectRenderer::ForgetUnusedTextures() {
  std::erase_if(textures_, [](const auto& entry) { return !entry.second.used; });
  for (auto& [path, cached] : textures_) {
    cached.used = false;
  }
}

void EffectRenderer::Draw(const Camera& camera, std::span<const DrawnEffect> effects,
                          float aspect_ratio) {
  if (effects.empty()) {
    return;
  }
  const BillboardBasis basis = MakeBillboardBasis(camera);
  const glm::vec3 eye = EyeOf(camera);
  // Le relèvement suit l'axe du PANNEAU, et non la verticale du monde : les
  // coins d'un effet sont posés dans ce repère-là, et le relever autrement le
  // décalerait dès que la caméra s'incline.
  //
  // ⚠ IL EST PROPRE À CHAQUE EFFET : voir `DrawnEffect::lift_pixels`.
  const auto lift_of = [&basis](float pixels) {
    return basis.up * (pixels / kSpritePixelsPerWorldUnit);
  };

  ordered_effects_.clear();
  for (const DrawnEffect& effect : effects) {
    if (effect.effect != nullptr) {
      ordered_effects_.push_back(&effect);
    }
  }
  // Du plus LOINTAIN au plus proche, et STABLEMENT : deux effets joués au même
  // endroit gardent l'ordre où l'appelant les a donnés.
  std::ranges::stable_sort(ordered_effects_,
                           [&eye](const DrawnEffect* left, const DrawnEffect* right) {
                             return SquaredDistance(left->ground_position, eye) >
                                    SquaredDistance(right->ground_position, eye);
                           });

  prepared_.clear();
  vertices_.clear();
  for (const DrawnEffect* drawn : ordered_effects_) {
    const LoadedEffect& loaded = *drawn->effect;
    ComposeEffect(loaded.prepared, drawn->frame, effect_quads_, drawn->frame_fraction);
    for (const EffectQuad& quad : effect_quads_) {
      if (quad.texture >= loaded.textures.size() || loaded.textures[quad.texture].empty()) {
        continue;
      }
      const GlTexture* texture =
          TextureFor(loaded.texture_paths[quad.texture], loaded.textures[quad.texture]);
      if (texture == nullptr) {
        continue;
      }
      PreparedQuad prepared{texture, BlendFactorOf(quad.blend_source, GL_SRC_ALPHA),
                            BlendFactorOf(quad.blend_destination, GL_ONE)};
      if (drawn->dye.has_value()) {
        Dye(prepared, *drawn->dye);
      }
      if (tally_ != nullptr && !mirror_level_.has_value() && tally_->Counts(drawn->dye)) {
        tally_->Add(loaded.textures[quad.texture], quad.tint);
      }
      prepared_.push_back(prepared);

      // Les coins d'un effet sont en pixels autour de son point d'appui,
      // exactement comme ceux d'un sprite : le jeu les grandit de la même
      // échelle tirée de la profondeur.
      const glm::vec3 anchor = drawn->ground_position + lift_of(drawn->lift_pixels);
      std::array<glm::vec2, 4> pixels = quad.corners;
      ShapeStandingEffectCorners(pixels, drawn->lift_pixels, drawn->spin_degrees, drawn->scale,
                                 drawn->flip_x, drawn->flip_y);
      std::array<glm::vec3, 4> corners = BillboardCorners(pixels, anchor, basis);
      if (mirror_level_.has_value()) {
        for (glm::vec3& corner : corners) {
          corner =
              StandOnSightLine(corner, camera.Position(), drawn->ground_position, basis.forward);
        }
      }
      // ⚠ La profondeur d'un effet est celle de son PANNEAU, et pas celle d'un
      // acteur : on ne lui applique pas BillboardDepthCorners.
      //
      // Cette règle-là couche sur le sol ce qui pend SOUS l'origine, parce que
      // l'origine d'un acteur est à ses pieds et que ce qui pend dessous est un
      // corps à terre. L'ancre d'un effet est en l'air, à quatre-vingts pixels
      // du sol : sa moitié basse n'est pas couchée, et la coucher tire ses coins
      // le long du rayon de visée d'une longueur qui DIVISE par le plongeon de
      // la caméra. La profondeur de l'effet se met alors à dépendre fortement de
      // l'angle de vue, et le terrain vient en manger des morceaux — des
      // coupures droites qui balaient l'effet quand la caméra tourne.
      //
      // Il prend la profondeur du terrain qu'il recouvre : voir
      // `EffectPanelDepthCorners`. Et il passe devant le corps qui se tient sur
      // son point : voir `EffectAheadOfBearerDepthCorners`.
      std::array<glm::vec2, 4> pixels_from_ground = pixels;
      for (glm::vec2& corner : pixels_from_ground) {
        corner.y -= drawn->lift_pixels;
      }
      const std::array<glm::vec3, 4> depth_corners =
          mirror_level_.has_value()
              ? corners
              : EffectAheadOfBearerDepthCorners(
                    EffectPanelDepthCorners(corners, drawn->ground_position, eye, basis.forward),
                    pixels_from_ground, drawn->ground_position, eye, basis);
      const std::array<glm::vec2, 4> texture_uv = {
          glm::vec2{quad.uv_min.x, quad.uv_min.y}, glm::vec2{quad.uv_max.x, quad.uv_min.y},
          glm::vec2{quad.uv_max.x, quad.uv_max.y}, glm::vec2{quad.uv_min.x, quad.uv_max.y}};
      std::array<std::uint8_t, 4> tint = quad.tint;
      if (drawn->alpha != 1.0F) {
        tint[3] = static_cast<std::uint8_t>(
            std::clamp(static_cast<std::int32_t>(drawn->alpha * static_cast<float>(tint[3])), 0,
                       static_cast<std::int32_t>(kOpaqueAlpha)));
      }
      // ⚠ JAMAIS DE BROUILLARD : le client range un effet en fichier dans un
      // seau à mélange propre, que la file vide après l'avoir coupé.
      for (const std::size_t corner : kQuadVertexOrder) {
        vertices_.push_back(EffectVertex{corners[corner], texture_uv[corner], tint,
                                         depth_corners[corner], 0.0F, 0.0F, kLitGlow,
                                         mirror_level_.value_or(kNoWaterLevel)});
      }
    }
  }
  PaintQuads(ViewProjectionOf(camera, aspect_ratio), eye, DepthTest::kOn, SceneFog());
}

void EffectRenderer::DrawWorldQuads(const Camera& camera, std::span<const DrawnWorldQuads> lots,
                                    float aspect_ratio, const SceneFog& fog,
                                    const EffectLighting& lighting) {
  if (lots.empty()) {
    return;
  }
  const glm::vec3 eye = EyeOf(camera);
  // L'AXE DE VISÉE, la troisième ligne de la matrice de vue retournée : la vue
  // regarde vers ses profondeurs négatives.
  const glm::mat4 view = camera.ViewMatrix();
  const glm::vec3 view_forward = -glm::vec3(view[0][2], view[1][2], view[2][2]);

  ordered_lots_.clear();
  for (const DrawnWorldQuads& lot : lots) {
    if (water_side_ == EffectWaterSide::kUnder && !lot.water_level.has_value()) {
      continue;
    }
    if (lot.texture != nullptr && lot.texture_path != nullptr && !lot.quads.empty()) {
      ordered_lots_.push_back(&lot);
    }
  }
  std::ranges::stable_sort(ordered_lots_,
                           [&eye](const DrawnWorldQuads* left, const DrawnWorldQuads* right) {
                             return SquaredDistance(left->ground_position, eye) >
                                    SquaredDistance(right->ground_position, eye);
                           });

  // 🔴 DEUX PASSES, ET LE MOT DE RENDU CHOISIT LA SIENNE. Le client vide les
  // seaux des primitives levées de 0x200 APRÈS tous les autres, l'épreuve de
  // profondeur coupée : ni le
  // décor ni un acteur ne les cachent. Le reste passe l'épreuve.
  //
  // ⚠ ET UN QUAD PEUT QUITTER LE SIEN : aplati au premier plan, il passe avec
  // les seconds quel que soit son lot. Voir `EffectQuadDepth`.
  const glm::mat4 camera_transform = ViewProjectionOf(camera, aspect_ratio);
  // L'œil retourné vise retourné.
  const glm::vec3 sort_forward =
      mirror_level_.has_value() ? view_forward * glm::vec3(1.0F, -1.0F, 1.0F) : view_forward;
  lot_textures_.clear();
  for (const DrawnWorldQuads* lot : ordered_lots_) {
    lot_textures_.push_back(TextureFor(*lot->texture_path, *lot->texture));
  }
  const auto paint = [&](bool depth_tested_pass) {
    prepared_.clear();
    vertices_.clear();
    // 🔴 LES PRIMITIVES DE TOUS LES LOTS SE TRIENT ENSEMBLE, seau par seau : la
    // file du client range chacune avec sa propre profondeur, quel que soit
    // l'effet qui l'a posée. Voir `OrderEffectPaintedQuads`. Une figure FERMÉE
    // — la croix de pointes — y trouve aussi l'ordre de ses propres faces.
    painted_.clear();
    for (std::size_t lot_rank = 0; lot_rank < ordered_lots_.size(); ++lot_rank) {
      const DrawnWorldQuads* lot = ordered_lots_[lot_rank];
      if (lot_textures_[lot_rank] == nullptr) {
        continue;
      }
      const bool lot_depth_tested = EffectLotIsDepthTested(lot->render_word);
      const EffectBucketRank bucket = EffectLotBucketRank(lot->render_word);
      for (const EffectWorldQuad& quad : lot->quads) {
        const bool in_front = EffectQuadDepthIsFrontmost(quad.depth);
        if ((lot_depth_tested && !in_front) == depth_tested_pass) {
          painted_.push_back(EffectPaintedQuad{.quad = &quad, .lot = lot_rank, .bucket = bucket});
        }
      }
    }
    OrderEffectPaintedQuads(painted_, eye, sort_forward);
    for (const EffectPaintedQuad& entry : painted_) {
      const DrawnWorldQuads* lot = ordered_lots_[entry.lot];
      EffectWorldQuad quad = *entry.quad;
      if (mirror_level_.has_value()) {
        // UN REFLET N'ÉPROUVE PAS LA PROFONDEUR, et aucune ruse n'y sert.
        quad.depth = EffectQuadDepth::kProjected;
        if (EffectQuadFacesCamera(quad, view_forward)) {
          quad = StandQuadUp(quad, camera.Position(), view_forward);
        }
      }
      const bool in_front = EffectQuadDepthIsFrontmost(quad.depth);
      const auto placed = PlaceEffectQuadVertices(quad, camera_transform, eye);
      if (!placed.has_value()) {
        continue;
      }
      // ⚠ LE SEAU PEUT IMPOSER SON MÉLANGE, et celui du quad ne compte plus.
      const EffectRenderBlend blend_mode =
          EffectWorldQuadBlend(quad.blend_source, quad.blend_destination, lot->render_word);
      PreparedQuad prepared{lot_textures_[entry.lot],
                            BlendFactorOf(blend_mode.source, GL_SRC_ALPHA),
                            BlendFactorOf(blend_mode.destination, GL_ONE)};
      if (lot->dye.has_value()) {
        Dye(prepared, *lot->dye);
      }
      if (tally_ != nullptr && !mirror_level_.has_value() && tally_->Counts(lot->dye)) {
        tally_->Add(*lot->texture, quad.tint);
      }
      prepared_.push_back(prepared);
      // LA PROFONDEUR EST CELLE DU POINT, sans détour : un quad du monde n'est
      // pas un panneau, il n'y a donc pas de panneau debout dont il faudrait
      // emprunter la profondeur. Le shader s'en aperçoit tout seul — les deux
      // positions étant égales, il garde celle qu'il a projetée.
      // LE SEAU DÉCIDE AUSSI DU BROUILLARD (`EffectLotIsFogged`), et un quad
      // aplati passe HORS DU BROUILLARD : sa profondeur n'en est plus une.
      const float fog_factor = !in_front && EffectLotIsFogged(lot->render_word) ? 1.0F : 0.0F;
      // LA MATIÈRE S'ÉCLAIRE, la lueur non ; et ce qu'« assombrir » peint en
      // alpha reste une lueur teinte. Une matière tournée vers la caméra est
      // une IMAGE — une carte, un papier —, et prend la lumière d'un corps.
      float lit = kLitGlow;
      if (!prepared.darkened &&
          EffectBlendReceivesLight(blend_mode.source, blend_mode.destination)) {
        lit = EffectQuadFacesCamera(quad, view_forward) ? kLitPicture : kLitSolid;
      }
      for (std::size_t vertex = 0; vertex < kEffectQuadVertexCount; ++vertex) {
        const std::size_t corner = kEffectQuadVertexCorners[vertex];
        vertices_.push_back(
            EffectVertex{(*placed)[vertex].position, quad.texture_uv[corner], quad.tint,
                         (*placed)[vertex].depth_position, fog_factor, in_front ? 1.0F : 0.0F, lit,
                         mirror_level_.value_or(lot->water_level.value_or(kNoWaterLevel))});
      }
    }
    PaintQuads(camera_transform, eye, depth_tested_pass ? DepthTest::kOn : DepthTest::kOff, fog,
               lighting);
  };
  paint(true);
  paint(false);
}

void EffectRenderer::DrawUnderWater(const Camera& camera, std::span<const DrawnWorldQuads> lots,
                                    float aspect_ratio, const SceneFog& fog,
                                    const EffectLighting& lighting) {
  water_side_ = EffectWaterSide::kUnder;
  DrawWorldQuads(camera, lots, aspect_ratio, fog, lighting);
  water_side_ = EffectWaterSide::kWhole;
}

void EffectRenderer::DrawScreenQuads(std::span<const DrawnScreenQuads> lots, float viewport_width,
                                     float viewport_height) {
  if (lots.empty() || viewport_width <= 0.0F || viewport_height <= 0.0F) {
    return;
  }

  prepared_.clear();
  vertices_.clear();
  for (const DrawnScreenQuads& lot : lots) {
    if (lot.texture == nullptr || lot.texture_path == nullptr || lot.quads.empty()) {
      continue;
    }
    const GlTexture* texture = TextureFor(*lot.texture_path, *lot.texture);
    if (texture == nullptr) {
      continue;
    }
    for (const EffectScreenQuad& quad : lot.quads) {
      // ⚠ LE MODE DE MELANGE DE CETTE VOIE N'EST PAS ENCORE TRADUIT : le client
      // passe UN nombre a sa file de rendu, qui le decompose ailleurs. Ces
      // quads prennent donc le melange ordinaire, et le nombre attend sa
      // mesure. Lui inventer une paire de facteurs peindrait faux avec
      // l'assurance du juste.
      PreparedQuad prepared{texture, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
      if (lot.dye.has_value()) {
        Dye(prepared, *lot.dye);
      }
      if (tally_ != nullptr && tally_->Counts(lot.dye)) {
        tally_->Add(*lot.texture, quad.tint);
      }
      prepared_.push_back(prepared);
      for (const std::size_t corner : kQuadVertexOrder) {
        // LA PROFONDEUR EST NULLE, et les deux positions sont egales : le
        // shader garde alors celle qu'il a transformee, comme pour un quad du
        // monde. Rien ici n'est eprouve en profondeur de toute facon.
        const glm::vec3 point{quad.corners[corner], 0.0F};
        vertices_.push_back(EffectVertex{point, quad.texture_uv[corner], quad.tint, point, 0.0F});
      }
    }
  }

  // ⚠ L'ORIGINE EST EN HAUT A GAUCHE ET L'ORDONNEE DESCEND. C'est le repere de
  // la souris et celui d'un sprite, donc celui dans lequel l'appelant a deja
  // tout calcule — et c'est pour cela que le HAUT de la fenetre est le
  // troisieme argument et le BAS le quatrieme, a l'envers de l'usage.
  const glm::mat4 screen = glm::ortho(0.0F, viewport_width, viewport_height, 0.0F, -1.0F, 1.0F);
  PaintQuads(screen, glm::vec3(0.0F), DepthTest::kOff, SceneFog());
}

}  // namespace ro::render
