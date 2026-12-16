#pragma once

// CE QUE PARTAGE TOUT CE QUI TOMBE DU CIEL : le carré où il tombe, le tirage d'un
// rang, et la hauteur où la chute s'arrête.

#include <string_view>

namespace ro::render {

inline constexpr std::string_view kFallingWeatherGlsl = R"GLSL(
uniform mat4 u_view_projection;
uniform vec3 u_eye;
uniform vec3 u_look_at;
uniform float u_seconds;
uniform float u_water_height;

// Le côté du carré où il tombe, en unités du monde.
const float kFallSide = 420.0;

const vec2 kCorners[6] = vec2[6](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
                                 vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

// Trois tirages de zéro à un, d'un rang et d'un tour.
vec3 Draw3(uint rank, uint turn) {
    uint state = rank * 747796405u + turn * 2891336453u + 277803737u;
    vec3 drawn;
    for (int index = 0; index < 3; ++index) {
        state = state * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        drawn[index] = float((word >> 22u) ^ word) / 4294967295.0;
    }
    return drawn;
}

// LE POINT DU CARRÉ le plus proche de la caméra parmi tous ceux que ce tirage
// répète d'un carré à l'autre : la caméra avance, la goutte reste.
vec2 PlaceInSquare(vec2 drawn) {
    vec2 start = u_look_at.xz - kFallSide * 0.5;
    return start + mod(drawn * kFallSide - start, kFallSide);
}

// Elle s'efface vers le bord du carré, qui ne se voit donc pas.
float FadeToEdge(vec2 place) {
    vec2 from_center = abs(place - u_look_at.xz) / (kFallSide * 0.5);
    return 1.0 - smoothstep(0.7, 1.0, max(from_center.x, from_center.y));
}

// Où tombe ce qui tombe là : ce que le ciel voit, ou la nappe au-dessus.
float LandingHeight(vec2 place) {
    return max(SkyCoverHeight(place), u_water_height);
}
)GLSL";

}  // namespace ro::render
