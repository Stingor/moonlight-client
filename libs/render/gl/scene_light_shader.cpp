#include "ro/render/scene_light_shader.h"

namespace ro::render {

void SetSceneLightUniforms(const GlProgram& program, const SceneLight& light) {
  program.SetVector3("u_light_direction", light.direction);
  program.SetVector3("u_light_ambient", light.ambient);
  program.SetVector3("u_shaded_ambient", SkyBoundLight(light).ambient);
  program.SetVector3("u_light_diffuse", light.diffuse);
  program.SetVector3("u_light_tint", light.tint);
  program.SetVector3("u_daylight", light.daylight);
}

}  // namespace ro::render
