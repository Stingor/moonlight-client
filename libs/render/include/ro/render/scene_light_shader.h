#pragma once

#include <string_view>

#include "ro/render/gl_program.h"
#include "ro/render/scene_light.h"

namespace ro::render {

// LA LUMIÈRE DE LA CARTE DANS LES NUANCEURS, écrite une fois pour le décor et
// pour la matière des effets.
//
// `SceneLighting` rend deux éclairements pour une incidence donnée — le produit
// scalaire de la normale par la direction vers la source, borné à [0, 1] :
// celui d'une face au soleil, et celui d'une face à l'ombre, qui ne lit que
// l'ambiante bornée — voir `kBrightestSkyAmbient`. La part de soleil que le
// fragment reçoit les mélange. La nuit de la carte et l'heure les teintent
// tous deux.
//
// `shaded_by_geometry` faux, la face prend le PLAFOND quelle que soit son
// incidence : c'est un modèle dont la texture porte déjà le relief.
// `strength` vaut un quand l'éclairage s'applique, zéro quand il est coupé
// pour mesurer : la nuit et l'heure s'appliquent encore.
inline constexpr std::string_view kSceneLightGlsl = R"GLSL(
uniform vec3 u_light_direction;
uniform vec3 u_light_ambient;
uniform vec3 u_shaded_ambient;
uniform vec3 u_light_diffuse;
uniform vec3 u_light_tint;
uniform vec3 u_daylight;

void SceneLighting(float incidence, bool shaded_by_geometry, float strength,
                   out vec3 sunlit, out vec3 shaded) {
    vec3 ambient_factor = (1.0 - u_light_ambient) * u_light_ambient;
    vec3 ambient = u_light_ambient - ambient_factor + ambient_factor * u_light_diffuse;
    vec3 diffuse_factor = (1.0 - u_light_diffuse) * u_light_diffuse;
    vec3 diffuse = u_light_diffuse - diffuse_factor + diffuse_factor * u_light_ambient;

    vec3 lit = min(incidence * diffuse + ambient, 1.0);
    vec3 ceiling = min(max(u_light_diffuse, u_light_ambient) +
                       (1.0 - max(u_light_diffuse, u_light_ambient)) *
                           min(u_light_diffuse, u_light_ambient),
                       1.0);
    vec3 applied = shaded_by_geometry ? min(lit, ceiling) : ceiling;
    vec3 untouched = vec3(1.0 - strength);
    sunlit = clamp(max(applied, untouched), 0.0, 1.0) * u_light_tint * u_daylight;
    vec3 shaded_factor = (1.0 - u_shaded_ambient) * u_shaded_ambient;
    vec3 shaded_ambient = u_shaded_ambient - shaded_factor + shaded_factor * u_light_diffuse;
    shaded = clamp(max(min(shaded_ambient, ceiling), untouched), 0.0, 1.0) * u_light_tint *
             u_daylight;
}
)GLSL";

// Pose les uniformes de `kSceneLightGlsl` sur le programme EN SERVICE.
void SetSceneLightUniforms(const GlProgram& program, const SceneLight& light);

}  // namespace ro::render
