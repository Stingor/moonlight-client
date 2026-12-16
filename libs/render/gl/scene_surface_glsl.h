#pragma once

// CE QU'UNE PASSE SUR L'IMAGE retrouve de la scène : le point du monde d'un pixel,
// la normale de sa surface, et un bruit lisse pour les taches. La profondeur se
// lit dans `u_depth`.

#include <string_view>

namespace ro::render {

// Le triangle plein écran, déduit du rang du sommet.
inline constexpr std::string_view kFullScreenVertexGlsl = R"GLSL(#version 330 core
void main() {
    vec2 corner = vec2(float((gl_VertexID & 1) << 2), float((gl_VertexID & 2) << 1));
    gl_Position = vec4(corner - 1.0, 0.0, 1.0);
}
)GLSL";
inline constexpr int kFullScreenVertexCount = 3;

inline constexpr std::string_view kSceneSurfaceGlsl = R"GLSL(
uniform sampler2D u_depth;
uniform mat4 u_inverse_view_projection;
uniform vec3 u_eye;

vec3 WorldAt(ivec2 texel) {
    ivec2 size = textureSize(u_depth, 0);
    ivec2 held = clamp(texel, ivec2(0), size - 1);
    float depth = texelFetch(u_depth, held, 0).r;
    vec4 clip = vec4((vec2(held) + 0.5) / vec2(size) * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 world = u_inverse_view_projection * clip;
    return world.xyz / world.w;
}

// 🔴 LA PENTE SE MESURE SUR PLUSIEURS PIXELS : au plus loin, la profondeur copiée ne
// distingue pas deux pixels voisins à mieux qu'un dixième de leur écart, et une
// pente prise d'un pixel à l'autre se couvrirait d'un quadrillage.
const int kSlopeSpan = 3;

// Des deux voisins d'un axe, celui de la MÊME surface : le plus proche. Au bord de
// l'image, celui qui existe.
vec3 Along(vec3 here, ivec2 texel, ivec2 axis) {
    vec3 after = WorldAt(texel + axis * kSlopeSpan) - here;
    vec3 before = here - WorldAt(texel - axis * kSlopeSpan);
    ivec2 last = textureSize(u_depth, 0) - 1;
    if (any(greaterThan(texel + axis * kSlopeSpan, last))) {
        return before;
    }
    if (any(lessThan(texel - axis * kSlopeSpan, ivec2(0)))) {
        return after;
    }
    return dot(after, after) < dot(before, before) ? after : before;
}

// La normale de la surface vue, tournée vers l'œil.
vec3 NormalAt(vec3 world, ivec2 texel) {
    vec3 normal = normalize(cross(Along(world, texel, ivec2(1, 0)), Along(world, texel, ivec2(0, 1))));
    return dot(normal, u_eye - world) < 0.0 ? -normal : normal;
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
)GLSL";

}  // namespace ro::render
