#pragma once

#include <cstdint>
#include <optional>

#include "ro/formats/gnd.h"
#include "ro/formats/image.h"
#include "ro/render/camera.h"
#include "ro/render/terrain_mesh.h"

namespace ro::render {

// ── L'APERÇU D'UNE CARTE, VUE DU ZÉNITH ─────────────────────────────────────
//
// Ce que la minimap montre à la place du bitmap de l'installation : la carte
// elle-même — sol, décor, eau — rendue droit d'en haut, sans perspective.
//
// 🔴 L'IMAGE COUVRE EXACTEMENT LA GRILLE DES CELLULES, bord à bord, le nord en
// haut et l'est à droite : la cellule (x, y) tombe à la fraction
// (x / largeur, (hauteur − y) / hauteur) de l'image, comme sur le bitmap. Les
// marqueurs de la minimap s'y posent donc sans rien changer à leur calcul.
//
// Cette part ne parle pas à la carte graphique : elle cadre et elle réduit.
// Voir `map_preview_paint.h` pour la passe elle-même.

// Le plus grand côté de l'aperçu livré, en pixels : la minimap au zoom le plus
// fort n'en montre qu'un quart, sur quelques centaines de pixels d'écran.
inline constexpr std::int32_t kMapPreviewLongestSidePx = 1024;

// LE SURÉCHANTILLONNAGE : la passe peint ce multiple de la taille livrée, puis
// la réduit par moyenne. Sans lui, les bords du décor crénellent.
inline constexpr std::int32_t kMapPreviewSupersampling = 2;

// La marge au-dessus et au-dessous du relief, en unités du monde : le décor
// dépasse le sol, et ce qui sortirait du volume de la vue serait coupé.
inline constexpr float kMapPreviewHeadroomUnits = 2000.0F;

// Ce que la passe peint : la taille de sa cible et la caméra qui la cadre.
struct MapPreviewFrame {
  std::int32_t width_px = 0;
  std::int32_t height_px = 0;
  Camera camera;
  // Celui du cadre dans le monde, et non celui des pixels arrondis.
  float aspect_ratio = 1.0F;
};

// LE CADRE DE LA PASSE pour une grille de `cells_width` × `cells_height`
// cellules sur le sol `gnd`, au suréchantillonnage compris ; rien pour une
// grille vide. `terrain` donne l'étendue du relief.
[[nodiscard]] std::optional<MapPreviewFrame> MapPreviewFrameOf(const formats::GndMap& gnd,
                                                               const TerrainMesh& terrain,
                                                               std::int32_t cells_width,
                                                               std::int32_t cells_height);

// L'IMAGE PEINTE, RÉDUITE de `factor` par moyenne de chaque bloc. Ce que la
// passe a peint est opaque ; seul le vide hors du sol reste transparent.
[[nodiscard]] formats::Image ReduceMapPreview(const formats::Image& painted, std::int32_t factor);

}  // namespace ro::render
