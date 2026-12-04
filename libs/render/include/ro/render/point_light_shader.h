#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "ro/render/gl_program.h"
#include "ro/render/point_lights.h"

namespace ro::render {

// LES LUMIÈRES PONCTUELLES DANS LES NUANCEURS, écrites une fois pour le terrain,
// le décor, les acteurs-modèles et les sprites.
//
// `kPointLightGlsl` déclare les uniformes et `PointLightingOf(position, normale,
// recul, angle)`, qui somme la lumière que chaque source dépose en un point du monde :
// sa couleur, atténuée par le carré de ce qui reste de sa portée, puis masquée
// par sa carte d'ombre quand elle en a une — voir `PointVisibility`. Il vaut
// pour l'une ou l'autre étape : un sprite l'évalue par sommet, à ses pieds, par
// `PointLightingPulled`.
//
// Le terrain et le décor l'évaluent par fragment, par `PointSurfaceLighting` :
// leur nuanceur de sommets passe la position MONDE de chaque sommet par
// `v_world_position`, qu'il doit écrire, et celui des fragments la reçoit
// interpolée.
//
// Cette lumière S'AJOUTE à celle de la carte et multiplie la texture comme
// elle. ⚠ ELLE N'EST PAS ASSOMBRIE PAR LA NUIT : une torche éclaire la nuit.
//
// LA LUEUR DE LA LAVE s'y joint, lue dans sa grille : `LavaLightingAt`.
inline constexpr std::string_view kPointLightVertexGlsl = R"GLSL(
out vec3 v_world_position;
)GLSL";

// Le fragment y gagne `PointSurfaceNormal()`, la normale GÉOMÉTRIQUE de la face
// qu'il peint, tirée des dérivées de sa position : son signe ne compte pas.
// ⚠ À LIRE AVANT TOUT `discard`, où les dérivées ne sont plus définies.
// `PointSurfaceLighting(normal)` rend alors la lumière ponctuelle en ce
// fragment, l'ombre lue au-dessus de sa face — voir `PointShadowTaps`. Le carré
// d'une pénombre y tourne d'un pixel à l'autre.
inline constexpr std::string_view kPointLightFragmentGlsl = R"GLSL(
in vec3 v_world_position;

// Le bruit à gradients entrelacés : un angle par pixel, sans motif visible.
const vec3 kPointNoiseWeights = vec3(0.06711056, 0.00583715, 52.9829189);
const float kPointFullTurn = 6.2831853;

vec3 PointSurfaceNormal() {
    vec3 across = cross(dFdx(v_world_position), dFdy(v_world_position));
    float span = length(across);
    return span > 0.0 ? across / span : vec3(0.0);
}

vec3 PointSurfaceLighting(vec3 surface_normal) {
    float spin = kPointFullTurn *
                 fract(kPointNoiseWeights.z * fract(dot(gl_FragCoord.xy, kPointNoiseWeights.xy)));
    return PointLightingOf(v_world_position, surface_normal, 0.0, spin);
}
)GLSL";

// L'OMBRE d'une lumière se lit dans sa carte cubique, sur un carré de texels
// pris dans le plan perpendiculaire au rayon, pour adoucir le bord.
//
// UNE FACE NE S'OMBRE PAS ELLE-MÊME : le point lu quitte la surface avant la
// lecture, de deux façons dont les tailles se comptent en texels de la carte
// à sa distance de la lumière, donc grandissent avec elle.
// - Il se soulève le long de la normale de sa face, tournée vers la lumière,
//   d'autant plus que la lumière la frappe de biais : un sol que la lumière
//   rase voit chaque texel de la carte couvrir une longue bande, et c'est la
//   seule correction qui ne demande pas un recul infini le long du rayon.
// - Il avance vers la lumière d'un texel et demi, et de `pull` en plus.
// Ce qui se tient à moins de `u_point_shadow_clearance` de la lumière, le long
// de l'axe de sa face, n'est pas ombré : voir `kPointShadowClearanceWorld`.
inline constexpr std::string_view kPointLightGlsl = R"GLSL(
// LES LUMIÈRES, sans borne de nombre : `kPointLightTexels` texels chacune dans
// `u_point_lights`, voir `PointLightTexelsOf`.
//   0 : position, portée ;
//   1 : couleur, ce que l'ombre retire (`PointLight::shadow_depth`) ;
//   2 : plan lointain de sa carte, pénombre (`PointLight::shadow_spread`),
//       palier (négatif sans carte), couche dans le tableau du palier.
const int kPointLightTexels = 3;
// La même borne que `kPointShadowTierCount` côté C++ : un tableau de cubes par palier.
const int kPointShadowTierCount = 3;
uniform int u_point_count;
uniform samplerBuffer u_point_lights;
uniform samplerCubeArrayShadow u_point_shadow_fine;
uniform samplerCubeArrayShadow u_point_shadow_middle;
uniform samplerCubeArrayShadow u_point_shadow_coarse;
// Le plan proche de chaque face : voir `kPointShadowClearanceWorld`.
uniform float u_point_shadow_clearance;
// Le côté d'un texel à une unité de la lumière, par palier.
uniform float u_point_shadow_texel[kPointShadowTierCount];

const float kPointShadowPullTexels = 1.5;
// LE SOULÈVEMENT, en texels, d'une face que la lumière rase : il couvre la
// lecture voisine du carré, le filtrage qui mêle deux texels, et le demi-texel
// qui sépare le point du centre de celui qui le couvre.
const float kPointShadowLiftTexels = 3.0;
const int kPointTapRadius = 1;
// Une ombre à pénombre se lit sur un carré plus large, aux lectures écartées :
// sans quoi l'écart ferait des marches.
const int kPointSoftTapRadius = 2;
const float kPointSoftPullShare = 1.5;
// Sous ce cosinus, le rayon est trop près de la verticale pour en tirer un côté.
const float kPointUprightCosine = 0.9;

// L'écart à la lumière le long de l'axe de la face qui voit `from_light`.
float PointShadowAxis(vec3 from_light) {
    vec3 spread = abs(from_light);
    return max(spread.x, max(spread.y, spread.z));
}

// La profondeur qu'a écrite la face qui voit `from_light` : voir `PointShadowDepth`.
float PointShadowReference(vec3 from_light, float far_world) {
    float axis = PointShadowAxis(from_light);
    float near_world = u_point_shadow_clearance;
    float normalized = (far_world + near_world) / (far_world - near_world) -
                       2.0 * far_world * near_world / ((far_world - near_world) * axis);
    return normalized * 0.5 + 0.5;
}

// Une lecture comparée de la couche `layer` du tableau du palier `tier`.
float PointShadowLookup(int tier, float layer, vec3 tap, float reference) {
    vec4 at = vec4(tap, layer);
    if (tier == 0) {
        return texture(u_point_shadow_fine, at, reference);
    }
    if (tier == 1) {
        return texture(u_point_shadow_middle, at, reference);
    }
    return texture(u_point_shadow_coarse, at, reference);
}

// `surface_normal` : la normale de la face qui reçoit, de signe quelconque, ou
// zéro pour un point sans face. `spin` : l'angle, en radians, dont le carré
// d'une pénombre tourne dans son plan.
float PointShadowTaps(int tier, float layer, vec3 from_light, float far_world, float pull,
                      vec3 surface_normal, float spread, float spin) {
    if (PointShadowAxis(from_light) <= u_point_shadow_clearance) {
        return 1.0;
    }
    float distance_world = length(from_light);
    vec3 way = from_light / distance_world;
    float texel_world = distance_world * u_point_shadow_texel[tier];
    // Le sinus de l'angle entre la normale et la lumière : nul pour une face
    // vue de front, un pour une face rasée.
    vec3 facing = dot(surface_normal, way) > 0.0 ? -surface_normal : surface_normal;
    float frontal = clamp(-dot(facing, way), 0.0, 1.0);
    float slant = sqrt(1.0 - frontal * frontal) * length(facing);
    vec3 lifted = from_light + facing * (slant * kPointShadowLiftTexels * texel_world);
    float lifted_world = length(lifted);
    way = lifted / lifted_world;
    // L'écart entre deux lectures : un texel, ou la pénombre partagée entre
    // elles quand elle est plus large.
    int radius = spread > 0.0 ? kPointSoftTapRadius : kPointTapRadius;
    float step_world = max(texel_world, distance_world * spread / float(radius));
    // UNE PÉNOMBRE AVANCE ENCORE de sa demi-largeur fois `kPointSoftPullShare` :
    // ses lectures débordent de la face qui reçoit, et la face voisine — le
    // mur au pied duquel est le sol, l'autre triangle d'un pli — ne doit pas
    // l'ombrer. Un obstacle plus loin ombre toujours.
    float soft_pull = spread > 0.0 ? kPointSoftPullShare * float(radius) * step_world : 0.0;
    vec3 nearer = way * max(lifted_world - pull - texel_world * kPointShadowPullTexels - soft_pull,
                            u_point_shadow_clearance);
    // LE CARRÉ SE POSE perpendiculairement au rayon ; celui d'une pénombre, à
    // plat sur la face qui reçoit. Écartées en travers du rayon, ses lectures
    // passeraient derrière une face inclinée, qui s'ombrerait elle-même.
    vec3 across = spread > 0.0 && length(facing) > 0.0 ? facing : way;
    vec3 other = abs(across.y) < kPointUprightCosine ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 side = normalize(cross(across, other));
    vec3 lift = cross(across, side);
    // 🔴 LE CARRÉ D'UNE PÉNOMBRE TOURNE de `spin`. Ses lectures sont écartées
    // d'un cinquième de la pénombre : aligné sur les axes du monde, un bord
    // droit qui leur est parallèle — le pied d'un sprite, face à la caméra —
    // franchit une rangée entière de lectures d'un coup, et la pénombre se
    // découpe en cinq bandes nettes. Tourné selon un bruit propre à chaque
    // pixel, le carré fond ces bandes en un grain fin.
    if (spread > 0.0) {
        vec3 turned = cos(spin) * side + sin(spin) * lift;
        lift = cos(spin) * lift - sin(spin) * side;
        side = turned;
    }
    float lit = 0.0;
    float taps = 0.0;
    for (int row = -radius; row <= radius; ++row) {
        for (int column = -radius; column <= radius; ++column) {
            vec3 tap = nearer + (side * float(column) + lift * float(row)) * step_world;
            lit += PointShadowLookup(tier, layer, tap, PointShadowReference(tap, far_world));
            taps += 1.0;
        }
    }
    return lit / taps;
}

// La part de la lumière dont `first` est le premier texel qui atteint
// `world_position` depuis `light_position` : un sans carte. L'ombre n'en
// retire que sa profondeur.
float PointVisibility(int first, vec3 light_position, float shadow_depth, vec3 world_position,
                      float pull, vec3 surface_normal, float spin) {
    vec4 shadow = texelFetch(u_point_lights, first + 2);
    int tier = int(shadow.z);
    if (tier < 0 || tier >= kPointShadowTierCount) {
        return 1.0;
    }
    float lit = PointShadowTaps(tier, shadow.w, world_position - light_position, shadow.x, pull,
                                surface_normal, shadow.y, spin);
    return mix(1.0, lit, shadow_depth);
}

// LA LUEUR DE LA LAVE, qui s'ajoute aux lumières : voir `ro/render/lava_glow.h`.
// Sa grille porte, en chaque point de la carte, la part de lave qui l'entoure
// (rouge), l'altitude de cette lave (vert), de `u_lava_levels.x` à
// `u_lava_levels.x + u_lava_levels.y`, et si une lave le recouvre (bleu).
uniform sampler2D u_lava_map;
// Où la grille tombe dans le monde : `(xz − u_lava_box.xy) × u_lava_box.zw`.
uniform vec4 u_lava_box;
uniform vec2 u_lava_levels;
// La lumière au cœur d'une coulée à l'instant, et la hauteur au-dessus de la
// lave où elle s'éteint. Zéro : la carte n'a pas de lave qui éclaire.
uniform vec3 u_lava_light;
uniform float u_lava_rise;
// La profondeur sous sa nappe où la lumière de la lave s'est perdue.
uniform float u_lava_sink;

// LA LAVE EST OPAQUE À SA PROPRE LUMIÈRE : sous sa nappe, son lit ne la reçoit
// pas. Un creux à sec plus bas qu'elle la reçoit entière.
vec3 LavaLightingAt(vec3 world_position) {
    if (u_lava_rise <= 0.0) {
        return vec3(0.0);
    }
    vec3 lava =
        textureLod(u_lava_map, (world_position.xz - u_lava_box.xy) * u_lava_box.zw, 0.0).rgb;
    float above = world_position.y - (u_lava_levels.x + u_lava_levels.y * lava.g);
    float kept = clamp(1.0 - above / u_lava_rise, 0.0, 1.0);
    float drowned = lava.b * clamp(-above / u_lava_sink, 0.0, 1.0);
    return u_lava_light * (lava.r * kept * kept * (1.0 - drowned));
}

// `spin` : voir `PointShadowTaps`.
vec3 PointLightingOf(vec3 world_position, vec3 surface_normal, float pull, float spin) {
    vec3 sum = LavaLightingAt(world_position);
    for (int index = 0; index < u_point_count; ++index) {
        int first = index * kPointLightTexels;
        vec4 place = texelFetch(u_point_lights, first);
        float remaining = clamp(1.0 - distance(world_position, place.xyz) / place.w, 0.0, 1.0);
        if (remaining > 0.0) {
            vec4 color = texelFetch(u_point_lights, first + 1);
            sum += color.rgb * remaining * remaining *
                   PointVisibility(first, place.xyz, color.a, world_position, pull,
                                   surface_normal, spin);
        }
    }
    return sum;
}

// Un point sans face : un sommet de sprite. Il est lu une fois pour tout le
// sprite, et son carré ne tourne pas.
vec3 PointLightingPulled(vec3 world_position, float pull) {
    return PointLightingOf(world_position, vec3(0.0), pull, 0.0);
}
)GLSL";

// `shader` avec `points` inséré juste après sa ligne `#version`, qui doit
// rester la première. ⚠ ELLE PASSE À `kPointLightGlslVersion` : les tableaux de
// cubes et les textures-tampons que lit `kPointLightGlsl` n'existent pas
// avant.
[[nodiscard]] std::string WithPointLights(std::string_view shader, std::string_view points);
// Le même, avec `lighting` — `kPointLightGlsl` — inséré aussi.
[[nodiscard]] std::string WithPointLights(std::string_view shader, std::string_view points,
                                          std::string_view lighting);

// La ligne que `WithPointLights` met en tête du nuanceur.
inline constexpr std::string_view kPointLightGlslVersion = "#version 430 core";

// Les texels qu'une lumière occupe dans la texture-tampon des nuanceurs.
inline constexpr std::size_t kPointLightTexels = 3;

// LES LUMIÈRES DE `set` TELLES QUE LES NUANCEURS LES LISENT : `kPointLightTexels`
// texels par lumière, dans l'ordre que décrit `kPointLightGlsl`.
[[nodiscard]] std::vector<glm::vec4> PointLightTexelsOf(const PointLightSet& set);

// Pose les uniformes des lumières ponctuelles sur le programme EN SERVICE, et
// lie leurs lumières et leurs cartes d'ombre. Un ensemble vide, ou que son
// `stage` n'a pas téléversé, n'ajoute aucune lumière. La lueur de la lave de
// `set` se pose avec elles, qu'il porte des lumières ou non.
//
// ⚠ À APPELER POUR TOUT PROGRAMME QUI PORTE `kPointLightGlsl`, même sans
// lumière : ses lecteurs prennent alors leurs propres unités, et non l'unité
// zéro, que la texture occupe sous un autre type.
void SetPointLightUniforms(const GlProgram& program, const PointLightSet& set);

}  // namespace ro::render
