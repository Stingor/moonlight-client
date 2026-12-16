#pragma once

// LES NUANCEURS DES SPRITES, que `SpriteRenderer` compile.

#include <string_view>

namespace ro::render {

// Aucun éclairage de la carte : un sprite RO porte déjà ses ombres dans ses
// pixels, et lui appliquer la lumière de la carte le noircirait deux fois. Les
// lumières ponctuelles, elles, s'ajoutent : sommées aux pieds de l'acteur, ombres
// comprises, par le nuanceur de sommets.
inline constexpr std::string_view kSpriteVertexShader = R"GLSL(
#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texture_uv;
layout(location = 2) in vec4 a_tint;
layout(location = 3) in vec3 a_depth_position;
// Un pour un acteur que le brouillard prend, zéro sinon.
layout(location = 4) in float a_fogged;
// Ce qui s'ajoute à l'inverse de la distance à l'œil : voir `DrawnActor::depth_bias`.
layout(location = 5) in float a_depth_bias;
// LE POINT OÙ L'ACTEUR LIT L'OMBRE DU SOLEIL : ses pieds, posés au sol.
layout(location = 6) in vec3 a_sun_anchor;
// Le même sommet sur le panneau d'ombre de l'acteur : voir
// `kSunShadowSpriteFragmentGlsl`.
layout(location = 7) in vec3 a_sun_panel;
// Un pour un calque qui reçoit les lumières ponctuelles, zéro pour une ombre ronde.
layout(location = 8) in float a_point_lit;

uniform mat4 u_view_projection;
// Ce que la profondeur normalisée gagne par unité d'inverse de distance : le
// terme constant de la projection.
uniform float u_depth_per_inverse_distance;

out vec2 v_texture_uv;
out vec4 v_tint;
out float v_fog_kept;
// La part du soleil que l'acteur reçoit, la même pour tout son sprite.
out float v_sun_visibility;
out vec3 v_sun_panel;
// La hauteur sous laquelle le panneau d'ombre ne se lit pas : celle des pieds.
out float v_sun_floor;
out vec3 v_point_light;
out float v_height;

// Les pieds se lisent un peu au-dessus du sol : à sa hauteur exacte, le sol
// s'ombrerait lui-même.
const float kSunAnchorLift = 0.5;
// LES PIEDS LISENT LES OMBRES PONCTUELLES PLUS PRÈS DE LA LUMIÈRE, en unités du
// monde : moins d'une case, mais au-delà du panneau que l'acteur lui-même
// dresse dans la carte, et qui passe par ses pieds.
const float kPointFootPull = 3.0;

void main() {
    v_texture_uv = a_texture_uv;
    v_tint = a_tint;
    v_height = a_position.y;
    // La FORME vient du panneau face à l'écran ; la PROFONDEUR, d'un panneau
    // DEBOUT au même endroit — voir sprite_billboard.h. On garde donc x, y et w
    // du premier, et on remplace z par celui du second, remis à l'échelle de w
    // pour que la division perspective rende bien sa profondeur à lui.
    vec4 drawn = u_view_projection * vec4(a_position, 1.0);
    vec4 upright = u_view_projection * vec4(a_depth_position, 1.0);
    // Derrière l'œil, la remise à l'échelle n'a pas de sens : on garde alors la
    // profondeur du quad dessiné, qui est de toute façon hors du champ.
    float z = upright.w > 0.0001 ? upright.z * drawn.w / upright.w : drawn.z;
    // La profondeur normalisée est affine en l'inverse de la distance : le biais
    // s'y ajoute donc multiplié par ce terme, puis remis à l'échelle de w.
    z += a_depth_bias * u_depth_per_inverse_distance * drawn.w;
    gl_Position = vec4(drawn.xy, z, drawn.w);
    v_fog_kept = mix(1.0, FogKeptPart(drawn.w), a_fogged);
    v_sun_visibility = SunVisibilityAround(a_sun_anchor + vec3(0.0, kSunAnchorLift, 0.0));
    v_sun_panel = a_sun_panel;
    v_sun_floor = a_sun_anchor.y + kSunAnchorLift;
    // LA LUMIÈRE PONCTUELLE, la même pour tout le sprite : lue à ses pieds.
    v_point_light = a_point_lit *
                    PointLightingPulled(a_sun_anchor + vec3(0.0, kSunAnchorLift, 0.0), kPointFootPull);
}
)GLSL";

inline constexpr std::string_view kSpriteFragmentShader = R"GLSL(
#version 330 core
in vec2 v_texture_uv;
in vec4 v_tint;
in float v_fog_kept;
in float v_sun_visibility;
in vec3 v_sun_panel;
in float v_sun_floor;
in vec3 v_point_light;
in float v_height;

uniform sampler2D u_texture;
uniform float u_alpha_floor;
// Sous cette hauteur, rien ne se peint : le plan d'eau d'un reflet.
uniform float u_lowest_height;
// Ce que l'ombre du soleil laisse à l'acteur : voir `SunShadowView::sprite_shade`.
uniform vec3 u_sun_shade;
// Ce que l'heure du ciel laisse de la lumière de midi : voir `SceneLight::daylight`.
uniform vec3 u_daylight;

out vec4 frag_color;

void main() {
    // La teinture d'un sprite né d'un effet de chapeau : voir `dye_shader.h`.
    // Elle se pose sur l'image déjà lissée : voir `texel_smoothing.h`.
    vec4 texel = Dyed(SmoothedTexel(u_texture, v_texture_uv) * v_tint);
    // Les sprites palettisés n'ont qu'un alpha binaire : rejeter les texels
    // vides évite qu'ils n'écrivent quoi que ce soit, et le mélange traite les
    // bords adoucis des images BGRA.
    //
    // ⚠ LE SEUIL N'EST PAS LE MÊME SELON CE QU'ON ÉCRIT. Voir
    // `kSpriteDepthAlphaFloor`.
    if (texel.a < u_alpha_floor || v_height < u_lowest_height) {
        discard;
    }
    // Le décor ombre l'acteur par ses pieds ; les autres acteurs, point par point.
    // ⚠ JAMAIS SOUS LES PIEDS : le bas du panneau s'enfonce dans le sol, où le
    // terrain le masquerait, et l'acteur s'ombrerait lui-même.
    vec3 sun_panel = vec3(v_sun_panel.x, max(v_sun_panel.y, v_sun_floor), v_sun_panel.z);
    float sun_visibility = v_sun_visibility * ActorVisibilityAt(sun_panel);
    // LA LUMIÈRE PONCTUELLE S'AJOUTE AU FACTEUR DU JOUR : ni la nuit ni l'ombre
    // du soleil ne l'assombrissent.
    texel.rgb *= mix(u_sun_shade, vec3(1.0), sun_visibility) * u_daylight + v_point_light;
    frag_color = vec4(Fogged(texel.rgb, v_fog_kept), texel.a);
}
)GLSL";

}  // namespace ro::render
