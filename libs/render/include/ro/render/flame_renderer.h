#pragma once

#include <optional>
#include <span>
#include <vector>

#include "ro/core/error.h"
#include "ro/render/camera.h"
#include "ro/render/flame.h"
#include "ro/render/gl_program.h"
#include "ro/render/scene_fog.h"

namespace ro::render {

// Peint les flammes calculées : un panneau face à la caméra par flamme, et tout
// le reste — la forme, la couleur, le mouvement, la lueur, les braises — dans
// le nuanceur de fragments. Aucune texture.
//
// LA FLAMME EST UN BRUIT QUI MONTE dans une enveloppe en goutte : le bord de
// l'enveloppe se ronge d'autant plus qu'on s'élève, si bien que le pied tient
// sa vasque et que la pointe se déchire en langues. La chaleur — la distance au
// bord — choisit la couleur, de la braise au jaune pâle du cœur.
//
// ⚠ ELLE SE MÉLANGE À DEMI : son cœur recouvre ce qui est derrière, ses bords
// et sa lueur s'y ajoutent. Une addition pure la noierait dans un mur clair, un
// recouvrement pur lui ôterait son éclat dans un donjon.
//
// ⚠ À PEINDRE APRÈS LE DÉCOR ET LES CORPS : elle éprouve la profondeur sans
// l'écrire, comme tout effet.
class FlameRenderer {
 public:
  // Défini dans le fichier source, où le type du sommet est complet.
  FlameRenderer();
  FlameRenderer(const FlameRenderer&) = delete;
  FlameRenderer& operator=(const FlameRenderer&) = delete;
  FlameRenderer(FlameRenderer&& other) noexcept;
  FlameRenderer& operator=(FlameRenderer&& other) noexcept;
  ~FlameRenderer();

  [[nodiscard]] static core::Result<FlameRenderer> Create();

  // Peint les flammes données, de la plus LOINTAINE à la plus proche. Une
  // flamme éteinte — force nulle — ne se peint pas. `mirror_level` la peint
  // retournée sous ce plan d'eau : voir `EffectRenderer::set_mirror`.
  void Draw(const Camera& camera, std::span<const DrawnFlame> flames, float aspect_ratio,
            const SceneFog& fog = SceneFog(), std::optional<float> mirror_level = std::nullopt);

 private:
  struct FlameVertex;

  void Release() noexcept;

  GlProgram program_;
  unsigned int vertex_array_ = 0;
  unsigned int vertex_buffer_ = 0;
  // Les tampons d'un dessin, gardés d'un appel à l'autre pour leur mémoire.
  std::vector<const DrawnFlame*> ordered_;
  std::vector<FlameVertex> vertices_;
};

}  // namespace ro::render
