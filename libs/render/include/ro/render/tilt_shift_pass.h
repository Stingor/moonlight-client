#pragma once

#include "ro/core/error.h"
#include "ro/render/gl_program.h"
#include "ro/render/tilt_shift.h"

namespace ro::render {

// L'EFFET MAQUETTE PEINT DANS LA SCÈNE : voir `tilt_shift.h`.
//
// La passe horizontale lit la scène et écrit dans une image à elle ; la
// verticale relit celle-ci et réécrit la scène. Ce qui suit — post-traitement
// ou copie vers la fenêtre — relit donc la scène floutée, sans rien savoir.
class TiltShiftPass {
 public:
  TiltShiftPass() = default;
  TiltShiftPass(const TiltShiftPass&) = delete;
  TiltShiftPass& operator=(const TiltShiftPass&) = delete;
  TiltShiftPass(TiltShiftPass&& other) noexcept;
  TiltShiftPass& operator=(TiltShiftPass&& other) noexcept;
  ~TiltShiftPass();

  [[nodiscard]] static core::Result<TiltShiftPass> Create();

  // Floute `scene_texture`, la couleur de `scene_framebuffer`, à sa taille.
  // Rien à intensité nulle.
  void Apply(unsigned int scene_texture, unsigned int scene_framebuffer, int width, int height,
             float strength);

 private:
  void Release() noexcept;
  void ReleaseImage() noexcept;
  bool EnsureImage(int width, int height);

  GlProgram program_;
  unsigned int vertex_array_ = 0;
  // ⚠ UN ÉCHANTILLONNEUR À ELLE, linéaire et borné : la scène ne promet pas
  // son filtrage.
  unsigned int sampler_ = 0;
  // L'image où le flou passe d'un axe à l'autre.
  unsigned int across_texture_ = 0;
  unsigned int across_framebuffer_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace ro::render
