#pragma once

// L'IMAGE DES EFFETS RETOURNÉS sous UN plan d'eau : voir
// `ro/render/effect_mirror.h`. Sa couleur est déjà pesée par l'alpha, qui dit ce
// que la matière cache de l'eau : une lueur additive y laisse zéro.

#include "ro/render/effect_mirror.h"

namespace ro::render {

class WaterEffectMirror {
 public:
  // L'image est réduite d'autant : une nappe brouille ce qu'elle reflète, et les effets
  // s'y repeignent à quatre fois moins de pixels.
  static constexpr int kWaterReduction = 2;
  // `deep` lui donne une profondeur : ce qui s'y peint s'y cache.
  explicit WaterEffectMirror(int reduction = kWaterReduction, bool deep = false) noexcept
      : reduction_(reduction), deep_(deep) {}
  WaterEffectMirror(const WaterEffectMirror&) = delete;
  WaterEffectMirror& operator=(const WaterEffectMirror&) = delete;
  WaterEffectMirror(WaterEffectMirror&& other) noexcept;
  WaterEffectMirror& operator=(WaterEffectMirror&& other) noexcept;
  ~WaterEffectMirror();

  // Y peint les effets retournés sous `water_level`, puis relie la cible et la
  // zone d'affichage d'avant. Faux quand il n'y a rien à refléter, ou quand la
  // carte graphique refuse l'image.
  //
  // `behind` a peint avant elle : sa profondeur est reprise, et ce qu'il montre devant
  // cache ce qui se peint ici.
  [[nodiscard]] bool Paint(float water_level, const MirroredEffectsPaint& paint,
                           const WaterEffectMirror* behind = nullptr);

  [[nodiscard]] unsigned int texture() const noexcept { return texture_; }

 private:
  void Release() noexcept;
  [[nodiscard]] bool EnsureTarget(int width, int height);

  int reduction_ = kWaterReduction;
  bool deep_ = false;
  unsigned int depth_buffer_ = 0;
  unsigned int texture_ = 0;
  unsigned int framebuffer_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace ro::render
