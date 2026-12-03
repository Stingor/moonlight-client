#pragma once

#include <array>

#include "ro/core/error.h"
#include "ro/render/bloom.h"
#include "ro/render/gl_program.h"

namespace ro::render {

// LE HALO DES EFFETS PEINT DANS LA SCÈNE : voir `bloom.h`.
//
// La lueur est une SECONDE COULEUR du tampon de la scène, que seuls les effets
// remplissent : `EffectRenderer` y écrit ce qu'il mélange en addition dès
// qu'il la trouve liée. Les autres renderers n'écrivent que la première, et
// n'y touchent pas.
class BloomPass {
 public:
  BloomPass() = default;
  BloomPass(const BloomPass&) = delete;
  BloomPass& operator=(const BloomPass&) = delete;
  BloomPass(BloomPass&& other) noexcept;
  BloomPass& operator=(BloomPass&& other) noexcept;
  ~BloomPass();

  [[nodiscard]] static core::Result<BloomPass> Create();

  // Pose la lueur, noire, sur le tampon de la scène, à sa taille et à son
  // nombre d'échantillons ; l'en retire quand elle n'est pas `wanted`. Le
  // tampon reste lié, sa seule première couleur en écriture.
  void Prepare(unsigned int scene_framebuffer, int width, int height, int samples, bool wanted);

  // Ajoute le halo de la lueur de la scène à `target_framebuffer`, une image de
  // même taille : la scène elle-même, ou sa résolution. Rien quand `Prepare`
  // n'a pas posé de lueur, ou à intensité nulle.
  void Apply(unsigned int scene_framebuffer, unsigned int target_framebuffer, float strength);

 private:
  void Release() noexcept;
  void ReleaseImages() noexcept;
  bool EnsureImages(int width, int height, int samples);

  GlProgram reduce_program_;
  GlProgram blur_program_;
  GlProgram halo_program_;
  unsigned int vertex_array_ = 0;

  // La lueur : une texture, ou un tampon multi-échantillonné et sa résolution.
  unsigned int glow_texture_ = 0;
  unsigned int glow_buffer_ = 0;
  unsigned int resolve_framebuffer_ = 0;
  unsigned int resolved_glow_ = 0;
  // Chaque niveau réduit, et l'image où son flou passe d'un axe à l'autre.
  std::array<unsigned int, bloom::kLevelCount> level_textures_{};
  std::array<unsigned int, bloom::kLevelCount> level_framebuffers_{};
  std::array<unsigned int, bloom::kLevelCount> across_textures_{};
  std::array<unsigned int, bloom::kLevelCount> across_framebuffers_{};
  int width_ = 0;
  int height_ = 0;
  int samples_ = 0;
  // Vrai quand la lueur est posée sur la scène de cette image.
  bool prepared_ = false;
};

}  // namespace ro::render
