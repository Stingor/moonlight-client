#pragma once

#include "ro/core/error.h"
#include "ro/formats/image.h"
#include "ro/render/map_preview.h"
#include "ro/render/model_renderer.h"
#include "ro/render/scene_light.h"
#include "ro/render/terrain_renderer.h"
#include "ro/render/water_renderer.h"

namespace ro::render {

// Les renderers d'une carte DÉJÀ TÉLÉVERSÉE ; un nul se saute. L'aperçu ne
// téléverse rien : il emprunte ceux de la partie.
struct MapPreviewPainters {
  const TerrainRenderer* terrain = nullptr;
  const ModelRenderer* models = nullptr;
  const WaterRenderer* water = nullptr;
};

// PEINT L'APERÇU cadré par `frame` dans une cible hors écran, sous la lumière
// `light`, et le rend réduit à sa taille livrée — voir `ReduceMapPreview`.
//
// ⚠ LA CIBLE ET LA FENÊTRE DE DESSIN DE L'APPELANT SONT RÉTABLIES au retour,
// échec compris : la passe peut s'intercaler au début d'une image.
[[nodiscard]] core::Result<formats::Image> PaintMapPreview(const MapPreviewPainters& painters,
                                                           const MapPreviewFrame& frame,
                                                           const SceneLight& light);

}  // namespace ro::render
