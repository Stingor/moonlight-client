#pragma once

// LE MÉLANGE D'UN QUAD D'EFFET, traduit de Direct3D vers OpenGL.

#include <cstdint>

#include <glad/glad.h>

namespace ro::render {

// Les facteurs de mélange de Direct3D, dans l'ordre de D3DBLEND. Le fichier les
// porte tels quels ; la traduction est ici, et nulle part ailleurs.
inline constexpr std::int32_t kBlendZero = 1;
inline constexpr std::int32_t kBlendOne = 2;
inline constexpr std::int32_t kBlendSourceColor = 3;
inline constexpr std::int32_t kBlendInverseSourceColor = 4;
inline constexpr std::int32_t kBlendSourceAlpha = 5;
inline constexpr std::int32_t kBlendInverseSourceAlpha = 6;
inline constexpr std::int32_t kBlendDestinationAlpha = 7;
inline constexpr std::int32_t kBlendInverseDestinationAlpha = 8;
inline constexpr std::int32_t kBlendDestinationColor = 9;
inline constexpr std::int32_t kBlendInverseDestinationColor = 10;
inline constexpr std::int32_t kBlendSourceAlphaSaturate = 11;

// Le facteur OpenGL d'un facteur Direct3D.
//
// ⚠ L'ALPHA DE LA DESTINATION vaut UN, et son inverse ZÉRO. Ce n'est pas une
// approximation : la scène est peinte sur une cible OPAQUE, et c'est la même
// condition qui fait du couple dominant des fichiers — source par son alpha,
// destination par l'alpha du fond — une addition, c'est-à-dire le halo des
// effets du jeu. Poser les constantes plutôt que GL_DST_ALPHA rend le résultat
// indépendant de l'existence d'un canal alpha dans le tampon d'image, et de ce
// que les acteurs y ont écrit avant nous.
inline GLenum BlendFactorOf(std::int32_t blend, GLenum fallback) {
  switch (blend) {
    case kBlendZero:
      return GL_ZERO;
    case kBlendOne:
      return GL_ONE;
    case kBlendSourceColor:
      return GL_SRC_COLOR;
    case kBlendInverseSourceColor:
      return GL_ONE_MINUS_SRC_COLOR;
    case kBlendSourceAlpha:
      return GL_SRC_ALPHA;
    case kBlendInverseSourceAlpha:
      return GL_ONE_MINUS_SRC_ALPHA;
    case kBlendDestinationAlpha:
      return GL_ONE;
    case kBlendInverseDestinationAlpha:
      return GL_ZERO;
    case kBlendDestinationColor:
      return GL_DST_COLOR;
    case kBlendInverseDestinationColor:
      return GL_ONE_MINUS_DST_COLOR;
    case kBlendSourceAlphaSaturate:
      return GL_SRC_ALPHA_SATURATE;
    default:
      // Zéro n'est pas un facteur de Direct3D : c'est ce que laisse une clé
      // d'interpolation, et le fichier ne dit alors rien du mélange.
      return fallback;
  }
}

// LE MÉLANGE D'UN REFLET : la couleur comme à l'endroit, l'alpha compte ce que
// la matière cache. Une lueur n'en cache rien.
inline void BlendIntoMirror(GLenum source, GLenum destination) {
  const bool covers = destination == GL_ONE_MINUS_SRC_ALPHA || destination == GL_ZERO;
  glBlendFuncSeparate(source, destination, covers ? GL_ONE : GL_ZERO,
                      covers ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE);
}

}  // namespace ro::render
