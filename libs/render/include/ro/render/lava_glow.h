#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "ro/formats/gnd.h"
#include "ro/formats/image.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_plane.h"

namespace ro::render {

// LA LAVE ÉCLAIRE : une nappe dont l'image est incandescente rayonne. Elle
// garde son éclat la nuit et entre dans le halo des effets ; le sol, le décor
// et les corps qui l'entourent rougissent à sa lumière.
//
// Le client d'origine n'en fait rien : sa lave est une eau peinte en rouge.
//
// LA LAVE SE RECONNAÎT À SON IMAGE, non au numéro de son type : un texel est
// CHAUD quand son rouge est vif et domine son bleu. Une eau bleue, verte ou
// brune n'en compte presque aucun ; la lave vive les compte presque tous, et la
// lave croûtée par ses seules fissures. Une nappe ajoutée suit la même règle
// sans qu'aucune liste la nomme.
//
// SA LUMIÈRE SE LIT DANS UNE GRILLE posée sur la carte : en chaque point, la
// part de lave qui l'entoure, pesée par sa chaleur, et l'altitude de cette
// lave. Une grande coulée éclaire donc plus fort et plus loin qu'une flaque, et
// un passage entre deux coulées reçoit les deux. La lumière faiblit avec la
// hauteur au-dessus de la lave. Elle ne la traverse pas : le lit d'une coulée
// reste dans l'ombre, mais un creux à sec, plus bas qu'elle, la reçoit
// entière.
//
// 🔴 UNE SEULE SOURCE pour les nuanceurs et pour leurs témoins : les constantes
// ci-dessous s'écrivent dans le texte GLSL à sa compilation, ou lui arrivent en
// uniformes.
namespace lava_glow {

// UN TEXEL EST CHAUD PAR SON ROUGE, de zéro à un : rien sous le plancher, tout
// à partir du plein.
inline constexpr float kHotRedFloor = 0.5F;
inline constexpr float kHotRedFull = 0.8F;
// ET PAR L'ÉCART DE SON ROUGE À SON BLEU, borné de même : un blanc, un rose ou
// un violet vifs ne sont pas chauds.
inline constexpr float kHotSpreadFloor = 0.25F;
inline constexpr float kHotSpreadFull = 0.6F;

// LA CHALEUR MOYENNE d'une image à partir de laquelle sa nappe est de la lave.
// Les eaux brunes et vertes du jeu en ont dix fois moins, la lave croûtée près
// de dix fois plus.
inline constexpr float kLavaMinHeat = 0.02F;

// LA GRILLE : deux points par côté de cube. La lueur s'étale sur plusieurs
// cubes ; plus serrée, la grille ne montrerait rien de plus.
inline constexpr std::int32_t kSubdivisions = 2;
inline constexpr float kSpacingWorld = kWorldUnitsPerCube / static_cast<float>(kSubdivisions);

// LA PORTÉE À PLAT, en unités du monde — un cube en compte dix : au-delà, une
// lave n'éclaire plus. La lueur s'y répand en cloche, dont l'écart type vaut
// cette part de la portée.
inline constexpr float kReachWorld = 100.0F;
inline constexpr float kSpreadShare = 1.0F / 3.0F;

// LA HAUTEUR au-dessus de la lave où sa lumière s'éteint, en unités du monde.
// Elle y faiblit comme une lumière ponctuelle : au carré de ce qui en reste.
inline constexpr float kRiseWorld = 160.0F;

// LA LAVE EST OPAQUE À SA PROPRE LUMIÈRE : sous sa nappe, elle se perd en
// cette profondeur, en unités du monde.
inline constexpr float kSinkWorld = 10.0F;

// L'intensité de la lumière au cœur d'une coulée dont tous les texels sont
// chauds.
inline constexpr float kLightGain = 1.5F;

// LA LAVE RESPIRE : sa lumière baisse d'au plus cette part, puis remonte, sur
// cette période.
inline constexpr float kPulseDepth = 0.12F;
inline constexpr std::uint32_t kPulsePeriodMs = 6000;

// CE QU'UN TEXEL CHAUD AJOUTE À L'IMAGE, en part de sa couleur, par-dessus ce
// que l'opacité de la nappe en montre déjà. La lave luit sans cacher davantage
// ce qu'elle recouvre : son opacité reste celle du client.
inline constexpr float kEmission = 0.35F;

// La part de sa couleur qu'un texel chaud donne au halo des effets. Une coulée
// couvre l'écran là où un sort n'en couvre qu'un coin : entière, elle le
// noierait.
inline constexpr float kHaloShare = 0.3F;

}  // namespace lava_glow

// LA CHALEUR D'UNE COULEUR, de zéro à un : le témoin de `LavaHeat` du GLSL.
[[nodiscard]] float LavaHeatOf(const glm::vec3& color);

// Le texte GLSL à insérer dans un nuanceur de fragments : `LavaHeat(vec3)`, la
// chaleur d'un texel, `kLavaEmission` et `kLavaHaloShare`.
[[nodiscard]] std::string LavaGlowGlsl();

// LA LUEUR D'UNE IMAGE D'EAU.
struct LavaGlow {
  // La moyenne de ses texels, pesée par leur chaleur.
  glm::vec3 color{0.0F};
  // Sa chaleur moyenne, de zéro à un. Nulle sous `kLavaMinHeat` : ce n'est pas
  // de la lave.
  float heat = 0.0F;

  [[nodiscard]] bool lava() const noexcept { return heat > 0.0F; }
};

// Une image vide ne luit pas.
[[nodiscard]] LavaGlow LavaGlowOfImage(const formats::Image& image);
// La lueur d'une animation est celle de sa première image : les trente-deux
// montrent la même lave.
[[nodiscard]] LavaGlow LavaGlowOf(const WaterAnimation& animation);

// LA GRILLE DE LA LUEUR. Ses indices de point sont GLOBAUX, comme ceux de
// `WaterDepthMap` : le point (i, j) tombe dans le cube (i / N, j / N), et ses
// rangées descendent en Z. Elle déborde de la lave de toute la portée, hors de
// la carte s'il le faut : ses bords ne reçoivent rien.
struct LavaGlowMap {
  std::int32_t first_column = 0;
  std::int32_t first_row = 0;
  std::int32_t columns = 0;
  std::int32_t rows = 0;
  // La coordonnée Z du monde où tombe la rangée globale ZÉRO.
  float row_zero_z = 0.0F;
  // Par point, rangée par rangée : la part de lave qui l'entoure, pesée par sa
  // chaleur, de zéro à un…
  std::vector<float> share;
  // … et l'altitude de cette lave dans le monde, de zéro (`level_low_world`) à
  // un (`level_low_world + level_span_world`).
  std::vector<float> level;
  // … et un là où une lave le recouvre, zéro ailleurs.
  std::vector<float> covered;
  float level_low_world = 0.0F;
  float level_span_world = 0.0F;
  // LA COULEUR DE LA LAVE DE LA CARTE : celle de ses nappes, pesée par leur
  // étendue et leur chaleur.
  glm::vec3 color{0.0F};

  [[nodiscard]] bool empty() const noexcept { return share.empty(); }
  [[nodiscard]] std::size_t IndexOf(std::int32_t i, std::int32_t j) const noexcept {
    return static_cast<std::size_t>(j - first_row) * static_cast<std::size_t>(columns) +
           static_cast<std::size_t>(i - first_column);
  }
};

// Bâtit la grille des nappes de `cover` dont l'animation est de la lave. Vide
// quand la carte n'en a pas.
//
// LE SOL EST CELUI DU FICHIER, à plat : un point est sous la lave quand son sol
// passe sous le niveau de la nappe au repos. La lueur est trop large pour que
// l'arrondi du sol s'y voie.
[[nodiscard]] LavaGlowMap BuildLavaGlowMap(const formats::GndMap& gnd, const WaterCover& cover,
                                           std::span<const WaterAnimation> animations);

// L'IMAGE DE LA GRILLE pour la carte graphique, un texel par point : le rouge
// porte la part, le vert l'altitude, le bleu la nappe.
[[nodiscard]] formats::Image LavaGlowImage(const LavaGlowMap& map);

// OÙ LA GRILLE TOMBE DANS LE MONDE : `(xz − box.xy) × box.zw` rend la
// coordonnée de texture d'un point du monde, le centre de chaque texel sur son
// point.
[[nodiscard]] glm::vec4 LavaGlowBoxOf(const LavaGlowMap& map);

// La respiration de la lave à l'âge `elapsed_ms` de la scène : le facteur de
// sa lumière, de `1 − kPulseDepth` à un.
[[nodiscard]] float LavaPulseAt(std::uint32_t elapsed_ms);

// LA LUMIÈRE AU CŒUR D'UNE COULÉE de couleur `color`, à cet âge de la scène.
[[nodiscard]] glm::vec3 LavaLightColorAt(const glm::vec3& color, std::uint32_t elapsed_ms);

// CE QU'UNE LAVE JETTE SUR SES PROPRES TEXELS FROIDS : la lumière du cœur d'une
// coulée de sa chaleur. Sa croûte reste donc visible la nuit, d'autant mieux
// que ses fissures sont nombreuses.
[[nodiscard]] glm::vec3 LavaSelfLightAt(const LavaGlow& glow, std::uint32_t elapsed_ms);

// LE TÉMOIN DU NUANCEUR : ce que la lave dépose en `world_position`, sa
// lumière de cœur valant `light`. La grille s'y lit entre ses quatre points
// voisins, comme la carte graphique la filtre.
[[nodiscard]] glm::vec3 LavaLightingAt(const LavaGlowMap& map, const glm::vec3& light,
                                       const glm::vec3& world_position);

}  // namespace ro::render
