#pragma once

// LA SCÈNE COPIÉE AVANT L'EAU, que les reflets relisent : voir
// `ro/render/water_reflection.h`. L'eau ne peut pas lire l'image où elle se
// peint ; elle en lit cette copie, couleur et profondeur, à la même taille.

namespace ro::render {

class WaterSceneCopy {
 public:
  WaterSceneCopy() = default;
  WaterSceneCopy(const WaterSceneCopy&) = delete;
  WaterSceneCopy& operator=(const WaterSceneCopy&) = delete;
  WaterSceneCopy(WaterSceneCopy&& other) noexcept;
  WaterSceneCopy& operator=(WaterSceneCopy&& other) noexcept;
  ~WaterSceneCopy();

  // Copie la couleur et la profondeur du tampon lié, sur sa zone d'affichage,
  // puis le relie tel quel. Rend faux sans copie : la fenêtre ne promet pas le
  // format de sa profondeur, et seule la cible de la scène se copie, sur une
  // zone d'affichage partant de l'origine.
  bool Capture();

  [[nodiscard]] unsigned int color_texture() const noexcept { return color_texture_; }
  [[nodiscard]] unsigned int depth_texture() const noexcept { return depth_texture_; }

 private:
  void Release() noexcept;
  bool EnsureTargets(int width, int height);

  unsigned int color_texture_ = 0;
  unsigned int depth_texture_ = 0;
  unsigned int framebuffer_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace ro::render
