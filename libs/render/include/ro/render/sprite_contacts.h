#pragma once

#include <glm/glm.hpp>

#include "ro/formats/image.h"
#include "ro/render/sprite_frame.h"

namespace ro::render {

// OÙ UN SPRITE TOUCHE LE SOL. Ses deux pieds, dessinés en perspective, ne sont pas à la
// même hauteur dans l'image : un reflet retourné sous le seul plus bas laisserait un
// vide sous l'autre. La ligne de contact passe par les deux, et le bas du reflet la suit.

// Lu dans l'image, en parts de sa largeur et de sa hauteur, du haut à gauche. Les marges
// vides n'y comptent pas.
struct ImageContacts {
  float top = 0.0F;
  float bottom = 1.0F;
  // Les deux appuis ; égaux quand l'image n'en a qu'un.
  glm::vec2 left{0.5F, 1.0F};
  glm::vec2 right{0.5F, 1.0F};
};
[[nodiscard]] ImageContacts ContactsOf(const formats::Image& image);

// La même chose sur le corps composé, en pixels de sprite autour de son origine ;
// l'ordonnée descend.
struct BodyContacts {
  float top = 0.0F;
  float bottom = 0.0F;
  glm::vec2 left{0.0F};
  glm::vec2 right{0.0F};

  // DE COMBIEN DESCENDRE ce point du corps pour que, retourné sous `bottom`, son reflet
  // parte de la ligne de contact : deux fois l'écart à cette ligne au niveau des pieds,
  // plus rien à mi-jambes, où le corps se reflète droit.
  [[nodiscard]] float DropAt(glm::vec2 point) const;
  // Vrai quand ses appuis sont à des hauteurs différentes.
  [[nodiscard]] bool slanted() const;
  // Le même corps, étiré.
  [[nodiscard]] BodyContacts Stretched(glm::vec2 stretch) const;
};
// Les appuis d'un calque posé par `quad`.
[[nodiscard]] BodyContacts ContactsOnQuad(const ImageContacts& image, const SpriteQuad& quad);

}  // namespace ro::render
