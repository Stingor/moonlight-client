// L'ÉCUME DU RIVAGE, la part de `WaterRenderer` qui la téléverse et la dessine.
// Ce qu'elle est : voir ro/render/shore_foam.h.

#include <cstddef>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/fog_shader.h"
#include "ro/render/water_renderer.h"

namespace ro::render {
namespace {

// LA HOULE, INTERPOLÉE COMME LA NAPPE L'INTERPOLE : la nappe ne la calcule qu'à
// ses quatre coins, et la carte graphique la répartit sur ses deux triangles,
// coupés du coin proche à gauche au coin du fond à droite. L'écume refait ce
// partage en chacun de ses sommets ; calculer le cosinus au sommet même la
// ferait onduler au-dessus et au-dessous d'une eau qui, elle, reste plane
// entre ses coins.
//
// LA DISTANCE QUI ARRIVE AU FRAGMENT EST CELLE DE L'INSTANT : la vague qui
// baisse de `h` découvre le fond sur `h / pente`, et la ligne recule d'autant
// vers le large. La profondeur suit le même mouvement, et sert à ne jamais
// mousser sur la terre ferme.
constexpr std::string_view kFoamVertexShader = R"GLSL(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texture_uv;
layout(location = 2) in vec2 a_cube_uv;
layout(location = 3) in float a_wave_step;
layout(location = 4) in float a_ground_depth;
layout(location = 5) in float a_shore_distance;
layout(location = 6) in float a_shore_slope;

uniform mat4 u_view_projection;
uniform float u_wave_height;
uniform float u_wave_pitch;
uniform float u_phase_degrees;

out vec2 v_texture_uv;
out float v_depth;
out float v_distance;
out float v_fog_kept;

float WaveAt(float step) {
    return u_wave_height * cos(radians(step * u_wave_pitch + u_phase_degrees));
}

void main() {
    // Les diagonales des quatre coins du cube : celle du fond à gauche, plus
    // un à droite, moins un vers l'avant.
    float back_left = WaveAt(a_wave_step);
    float back_right = WaveAt(a_wave_step + 1.0);
    float near_left = WaveAt(a_wave_step - 1.0);
    float near_right = back_left;
    float across = a_cube_uv.x;
    float along = a_cube_uv.y;
    float wave = along >= across
        ? near_left + across * (back_right - back_left) + along * (back_left - near_left)
        : near_left + across * (near_right - near_left) + along * (back_right - near_right);

    v_texture_uv = a_texture_uv;
    // La vague RETRANCHÉE, comme sur la nappe : voir water_renderer.cpp.
    v_depth = a_ground_depth - wave;
    v_distance = a_shore_distance - wave / a_shore_slope;
    gl_Position = u_view_projection * vec4(a_position.x, a_position.y - wave, a_position.z, 1.0);
    v_fog_kept = FogKeptPart(gl_Position.w);
}
)GLSL";

// LA DISTANCE AU RIVAGE, en unités du monde. Deux écumes s'y superposent :
//
// - la LIGNE de contact, pleine au rivage et éteinte à `kContactWidth` ;
// - les ROULEAUX, des crêtes espacées de `kCrestSpacing` qui courent vers le
//   rivage au fil du cycle, et s'éteignent vers le large.
//
// La texture d'eau les DÉCHIRE : sa clarté module l'écume, qui se défait en
// lambeaux au lieu de tracer des bandes de règle. Elle suit l'animation de la
// nappe, et l'écume bouillonne avec elle.
constexpr std::string_view kFoamFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
in float v_depth;
in float v_distance;
in float v_fog_kept;

uniform sampler2D u_texture;
uniform vec3 u_sky_light;
uniform float u_surf_cycle;
uniform float u_reach;

out vec4 frag_color;

const float kTau = 6.28318531;
// En unités du monde : la largeur de la ligne et l'écart entre deux crêtes.
const float kContactWidth = 2.0;
const float kCrestSpacing = 2.8;
// La part d'une crête qui mousse : le haut de son cosinus.
const float kCrestThreshold = 0.55;
// Ce que les rouleaux valent au plus, face à la ligne.
const float kCrestStrength = 0.75;
// La ligne garde au moins cette part là où la texture est sombre.
const float kContactFloor = 0.7;
// La plage de clarté de la texture qui déchire l'écume.
const float kBreakupLow = 0.15;
const float kBreakupHigh = 0.65;
// L'opacité de l'écume pleine.
const float kFoamOpacity = 0.9;
const vec3 kLuma = vec3(0.299, 0.587, 0.114);

void main() {
    // Le sol émerge : le terrain cache déjà ce point, et rien ne doit mousser
    // par-dessus.
    if (v_depth <= 0.0) {
        discard;
    }
    // Au pied d'une paroi, le rivage de la grille passe un peu dans le mur :
    // l'eau qui le touche est au rivage.
    float distance_to_shore = max(v_distance, 0.0);
    if (distance_to_shore >= u_reach) {
        discard;
    }
    float breakup = smoothstep(kBreakupLow, kBreakupHigh,
                               dot(texture(u_texture, v_texture_uv).rgb, kLuma));
    float contact = (1.0 - smoothstep(0.0, kContactWidth, distance_to_shore)) *
                    mix(kContactFloor, 1.0, breakup);
    // La phase CROÎT vers le large et avec le temps : une crête de phase fixe
    // se rapproche donc du rivage.
    float crest = 0.5 + 0.5 * cos(kTau * (distance_to_shore / kCrestSpacing + u_surf_cycle));
    float envelope = 1.0 - smoothstep(0.0, u_reach, distance_to_shore);
    float rollers = smoothstep(kCrestThreshold, 1.0, crest) * envelope * breakup * kCrestStrength;
    float foam = max(contact, rollers);
    // Blanche, mais pas plus claire que la nuit ne le permet.
    frag_color = vec4(Fogged(u_sky_light, v_fog_kept), foam * kFoamOpacity);
}
)GLSL";

}  // namespace

core::Result<GlProgram> WaterRenderer::LinkShoreFoamProgram() {
  return GlProgram::Link(WithFog(kFoamVertexShader, kFogVertexGlsl),
                         WithFog(kFoamFragmentShader, kFogFragmentGlsl));
}

core::Result<void> WaterRenderer::UploadShoreFoam(const ShoreFoam& shore_foam) {
  foam_zones_ = shore_foam.zones;
  // La grille des profondeurs d'abord, même sans rivage : une nappe sans écume
  // a encore une profondeur. Vide, elle efface celle de la carte d'avant.
  depth_tint_ = DepthTint{};
  if (const WaterDepthMap& map = shore_foam.depth_map; !map.empty()) {
    auto texture = GlTexture::Upload(WaterDepthImage(map), GlTexture::Filtering::kAtlas);
    if (!texture) {
      return std::unexpected(texture.error());
    }
    depth_tint_.texture = std::move(*texture);
    depth_tint_.first = {static_cast<float>(map.first_column), static_cast<float>(map.first_row)};
    depth_tint_.size = {static_cast<float>(map.columns), static_cast<float>(map.rows)};
    depth_tint_.row_zero_z = map.row_zero_z;
  }
  // La lueur de la lave de même : vide, elle éteint celle de la carte d'avant.
  lava_tint_ = LavaTint{};
  if (const LavaGlowMap& map = shore_foam.lava_glow; !map.empty()) {
    auto texture = GlTexture::Upload(LavaGlowImage(map), GlTexture::Filtering::kAtlas);
    if (!texture) {
      return std::unexpected(texture.error());
    }
    lava_tint_.texture = std::move(*texture);
    lava_tint_.box = LavaGlowBoxOf(map);
    lava_tint_.levels = {map.level_low_world, map.level_span_world};
    lava_tint_.color = map.color;
  }
  if (shore_foam.vertices.empty()) {
    return {};
  }
  if (foam_vertex_array_ == 0) {
    glGenVertexArrays(1, &foam_vertex_array_);
    glGenBuffers(1, &foam_vertex_buffer_);
  }
  glBindVertexArray(foam_vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, foam_vertex_buffer_);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(shore_foam.vertices.size() * sizeof(ShoreFoamVertex)),
               shore_foam.vertices.data(), GL_STATIC_DRAW);

  const auto stride = static_cast<GLsizei>(sizeof(ShoreFoamVertex));
  const auto attribute = [stride](GLuint location, GLint components, std::size_t offset) {
    glEnableVertexAttribArray(location);
    glVertexAttribPointer(location, components, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(offset));
  };
  attribute(0, 3, offsetof(ShoreFoamVertex, position));
  attribute(1, 2, offsetof(ShoreFoamVertex, texture_uv));
  attribute(2, 2, offsetof(ShoreFoamVertex, cube_uv));
  attribute(3, 1, offsetof(ShoreFoamVertex, wave_step));
  attribute(4, 1, offsetof(ShoreFoamVertex, ground_depth));
  attribute(5, 1, offsetof(ShoreFoamVertex, shore_distance));
  attribute(6, 1, offsetof(ShoreFoamVertex, shore_slope));
  glBindVertexArray(0);
  return {};
}

void WaterRenderer::DrawShoreFoam(const glm::mat4& view_projection, std::uint32_t elapsed_ms,
                                  const SceneFog& fog, const glm::vec3& sky_light) const {
  if (foam_zones_.empty() || foam_vertex_array_ == 0) {
    return;
  }
  foam_program_.Use();
  foam_program_.SetMatrix4("u_view_projection", view_projection);
  foam_program_.SetInt("u_texture", 0);
  foam_program_.SetVector3("u_sky_light", sky_light);
  foam_program_.SetFloat("u_surf_cycle", ShoreFoamCycleAt(elapsed_ms));
  foam_program_.SetFloat("u_reach", kShoreFoamReach);
  SetFogUniforms(foam_program_, fog);

  glBindVertexArray(foam_vertex_array_);
  for (const ShoreFoamZone& zone : foam_zones_) {
    // La lave n'écume pas.
    if (GlowOf(zone.settings.type).lava()) {
      continue;
    }
    // L'image de la nappe à cet instant : l'écume se déchire sur l'eau même
    // qu'elle recouvre. Sans elle, la nappe ne s'est pas dessinée non plus.
    const GlTexture* frame = FrameOf(zone.settings.type, WaterFrameAt(zone.settings, elapsed_ms));
    if (frame == nullptr || !frame->valid()) {
      continue;
    }
    frame->Bind(0);
    foam_program_.SetFloat("u_wave_height", zone.settings.wave_height);
    foam_program_.SetFloat("u_wave_pitch", zone.settings.wave_pitch);
    foam_program_.SetFloat("u_phase_degrees", WaterPhaseAt(zone.settings, elapsed_ms));
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(zone.first_vertex),
                 static_cast<GLsizei>(zone.vertex_count));
  }
  glBindVertexArray(0);
}

}  // namespace ro::render
