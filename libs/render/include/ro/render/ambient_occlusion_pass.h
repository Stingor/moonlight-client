#pragma once

#include <glm/glm.hpp>

#include "ro/core/error.h"
#include "ro/render/gl_program.h"

namespace ro::render {

// L'OCCLUSION AMBIANTE PEINTE DANS L'IMAGE : voir `ambient_occlusion.h`.
//
// Elle se pose APRÈS le sol et les modèles, et AVANT ce qui ne doit pas s'en
// assombrir : les sprites, plaques plates qui se cerneraient d'un halo, l'eau,
// les effets et tout ce qui se peint sur le sol.
//
// ⚠ LE TAMPON LIÉ DOIT PORTER UNE PROFONDEUR DE 24 BITS ET UN STENCIL DE 8 :
// la cible de la scène, ou celle du banc. La fenêtre n'en promet pas le format,
// et rien ne s'y fait.
class AmbientOcclusionPass {
 public:
  AmbientOcclusionPass() = default;
  AmbientOcclusionPass(const AmbientOcclusionPass&) = delete;
  AmbientOcclusionPass& operator=(const AmbientOcclusionPass&) = delete;
  AmbientOcclusionPass(AmbientOcclusionPass&& other) noexcept;
  AmbientOcclusionPass& operator=(AmbientOcclusionPass&& other) noexcept;
  ~AmbientOcclusionPass();

  [[nodiscard]] static core::Result<AmbientOcclusionPass> Create();

  // Assombrit le tampon lié et sa zone d'affichage d'après leur profondeur, vue
  // par `projection`. Une intensité nulle ne coûte rien.
  //
  // Le tampon, la zone d'affichage, le test de profondeur, son écriture et le
  // mélange liés à l'entrée le restent à la sortie.
  void Apply(const glm::mat4& projection, float strength);

 private:
  void Release() noexcept;
  // Les images de la passe, sans ses programmes.
  void ReleaseTargets() noexcept;
  // Prépare la copie de la profondeur et l'image de l'occlusion à cette taille.
  bool Ensure(int width, int height);

  GlProgram occlusion_program_;
  GlProgram blur_program_;
  unsigned int vertex_array_ = 0;
  unsigned int depth_framebuffer_ = 0;
  unsigned int depth_texture_ = 0;
  unsigned int occlusion_framebuffer_ = 0;
  unsigned int occlusion_texture_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace ro::render
