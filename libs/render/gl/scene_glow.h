#pragma once

// LA LUEUR DE LA SCÈNE : la seconde couleur que la cible de la scène porte
// quand le halo des effets est demandé (voir `BloomPass`). Un peintre de
// lumière l'ouvre le temps de son dessin, et son nuanceur y écrit, en
// `location = 1`, la couleur qu'il AJOUTE à l'image.

#include <array>

#include <glad/glad.h>

namespace ro::render::scene_glow {

// Le rang de la lueur parmi les tampons en écriture.
inline constexpr GLuint kDrawBuffer = 1;

// Vrai quand le tampon lié porte une lueur. La fenêtre n'en a jamais.
inline bool Attached() {
  GLint framebuffer = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
  if (framebuffer == 0) {
    return false;
  }
  GLint kind = GL_NONE;
  glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1,
                                        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &kind);
  return kind != GL_NONE;
}

// Met la scène ET sa lueur en écriture, quand le tampon lié en porte une.
// Rend vrai dans ce cas, et `Close` doit alors suivre le dessin.
inline bool Open() {
  if (!Attached()) {
    return false;
  }
  constexpr std::array<GLenum, 2> kSceneAndGlow = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  glDrawBuffers(static_cast<GLsizei>(kSceneAndGlow.size()), kSceneAndGlow.data());
  return true;
}

// Rend la scène seule en écriture, la lueur démasquée pour le prochain.
inline void Close() {
  glColorMaski(kDrawBuffer, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDrawBuffer(GL_COLOR_ATTACHMENT0);
}

}  // namespace ro::render::scene_glow
