#pragma once

namespace ro::mapedit {

// LE DESSIN D'UNE FLAMME CALCULÉE — celle des torches, l'effet 47 —, tel que le
// staff le règle dans l'éditeur, en FACTEURS de la flamme ordinaire : un
// réglage par défaut la laisse telle quelle.
//
// ⚠ À PART DES QUATRE PARAMÈTRES DU RSW, qui gardent leur sens : le premier y
// est l'échelle de la torche. Ceci ne vient d'aucun fichier du jeu.
struct FlameLook {
  // L'élancement et la carrure, indépendants de l'échelle ; strictement
  // positifs.
  float height = 1.0F;
  float width = 1.0F;
  // Du calme d'une bougie (zéro) au brasier qui se tord.
  float agitation = 1.0F;
  // Le tour de teinte, en degrés : zéro garde l'orangé, cent vingt verdit,
  // deux cents bleuit.
  float hue_degrees = 0.0F;
  // La vivacité de la couleur : un garde la sienne, zéro la blanchit.
  float saturation = 1.0F;
  // Combien de braises s'échappent, et la force de la lueur : zéro n'en garde
  // aucune.
  float embers = 1.0F;
  float halo = 1.0F;

  friend bool operator==(const FlameLook&, const FlameLook&) = default;
};

// Les bornes que l'éditeur et la lecture du document tiennent : au-delà, la
// flamme sort de son panneau ou ne ressemble plus à rien.
inline constexpr float kFlameLookShapeLeast = 0.2F;
inline constexpr float kFlameLookShapeMost = 3.0F;
inline constexpr float kFlameLookAmountMost = 3.0F;
inline constexpr float kFlameLookSaturationMost = 1.5F;
inline constexpr float kFlameLookHueMost = 180.0F;

}  // namespace ro::mapedit
