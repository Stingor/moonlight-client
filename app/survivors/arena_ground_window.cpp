#include "survivors/arena_ground_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ro/core/log.h"
#include "ro/formats/gat.h"
#include "ro/formats/gnd.h"
#include "ro/mapedit/map_edit.h"
#include "ro/render/scene_light.h"
#include "ro/render/terrain_mesh.h"
#include "ro/vfs/encoding.h"

#include "survivors/arena_ground_lava.h"
#include "survivors/arena_piece_solids.h"
#include "survivors/arena_wall_lamps.h"

namespace moonclient {
namespace {

using ro::core::ErrorCode;
using ro::core::Fail;
using ro::core::Result;

// LE SOL SYNTHÉTIQUE s'écrit en GND 1.7, comme les champs de Prontera : des
// lightmaps et des tuiles, pas d'eau ; et le décor en RSW 2.1.
constexpr std::uint8_t kGndMajor = 1;
constexpr std::uint8_t kGndMinor = 7;
constexpr float kGndProportionRatio = 10.0F;
constexpr std::uint8_t kRswMajor = 2;
constexpr std::uint8_t kRswMinor = 1;
// Un texel de lightmap : son ombre, puis trois octets de couleur, nuls ici.
constexpr std::size_t kLightmapColorBytes = 3;
constexpr std::int32_t kGatWalkable = 0;
constexpr std::int32_t kGatBlocked = 1;
// Une case vaut la moitié d'un cube.
constexpr float kCellUnits = ro::render::kWorldUnitsPerCube / kGroundCellsPerCube;
constexpr float kTextureQuarter = 1.0F / kGroundTextureCubes;
constexpr std::uint8_t kQuarterTurns = 4;
// UN MODÈLE SE POSE SUR LE PLUS BAS du sol à une demi-case autour de son
// pied : sur une ondulation, il ne flotte d'aucun côté.
constexpr float kFootReachCells = 0.5F;
constexpr std::string_view kComposedPagePrefix = "composed_ground_";
constexpr std::string_view kRecomposedPatchPrefix = "composed_patch_";
constexpr std::uint8_t kPlaceholderGrey = 128;
constexpr std::uint8_t kPlaceholderOpaque = 255;

// Le nom `utf8` tel que l'installation l'écrit.
Result<std::string> RawName(std::string_view utf8) {
  auto raw = ro::vfs::Utf8ToCp949(utf8);
  if (!raw) {
    return Fail(ErrorCode::kInvalidArgument,
                "sol généré : nom intraduisible en CP949 — " + std::string(utf8));
  }
  return std::move(*raw);
}

ro::formats::RswSceneHeader SyntheticHeader() {
  ro::formats::RswSceneHeader header;
  header.major_version = kRswMajor;
  header.minor_version = kRswMinor;
  return header;
}

// Le point (x, y) d'un motif de 4 × 4 cubes, compté en cubes depuis son coin
// sud-ouest, après `turn` quarts de tour : ses coordonnées de texture.
std::pair<float, float> MotifPoint(std::int32_t x, std::int32_t y, std::uint8_t turn) {
  const std::int32_t side = kGroundTextureCubes;
  std::int32_t u = x;
  std::int32_t v = y;
  switch (turn % kQuarterTurns) {
    case 1:
      u = y;
      v = side - x;
      break;
    case 2:
      u = side - x;
      v = side - y;
      break;
    case 3:
      u = side - y;
      v = x;
      break;
    default:
      break;
  }
  return {static_cast<float>(u) * kTextureQuarter, static_cast<float>(v) * kTextureQuarter};
}

// Rapproche chaque coin de la tuile du centre de son quart de texture de
// kGroundTileInset.
void InsetTile(ro::formats::GndTile& tile) {
  const auto inward = [](std::array<float, 4>& coordinates) {
    const float low = *std::ranges::min_element(coordinates);
    const float high = *std::ranges::max_element(coordinates);
    for (float& coordinate : coordinates) {
      coordinate = coordinate == low ? low + kGroundTileInset : high - kGroundTileInset;
    }
  };
  inward(tile.u);
  inward(tile.v);
}

// LES FACES DES MURS : entre un cube de mur et son voisin qui n'en est pas un,
// au nord et à l'est, une face de la texture des murs (`GroundTextureRole::
// kWall`). Chaque cube lit le quart de la largeur que donne sa colonne (ou sa
// rangée) du monde, et le haut de la texture est en haut du mur, de quelque
// côté qu'il regarde.
constexpr std::int32_t kWallQuarters = 4;
constexpr std::array<std::uint8_t, 4> kWallFaceColor{255, 255, 255, 255};
void AddWallFaces(ro::formats::GndParts& parts, const GroundPlan& plan, std::size_t wall_texture) {
  const auto add_face = [&](std::int32_t world_column, bool top_first) {
    const float low =
        static_cast<float>(((world_column % kWallQuarters) + kWallQuarters) % kWallQuarters) /
        static_cast<float>(kWallQuarters);
    const float high = low + 1.0F / static_cast<float>(kWallQuarters);
    const float near = top_first ? 0.0F : 1.0F;
    const float far = top_first ? 1.0F : 0.0F;
    parts.tiles.push_back(
        ro::formats::GndTile{.u = {low, high, low, high},
                             .v = {near, near, far, far},
                             .texture_index = static_cast<std::int16_t>(wall_texture),
                             .lightmap_index = 0,
                             .color = kWallFaceColor});
    return static_cast<std::int32_t>(parts.tiles.size() - 1);
  };
  const std::int32_t first_column = plan.origin.x_cells / kGroundCellsPerCube;
  const std::int32_t first_row = plan.origin.y_cells / kGroundCellsPerCube;
  for (std::int32_t j = 0; j < kGroundWindowCubes; ++j) {
    for (std::int32_t i = 0; i < kGroundWindowCubes; ++i) {
      const auto rank = static_cast<std::size_t>(j * kGroundWindowCubes + i);
      const bool here = plan.cubes[rank].wall;
      if (j + 1 < kGroundWindowCubes && plan.cubes[rank + kGroundWindowCubes].wall != here) {
        parts.cubes[rank].tile_front = add_face(first_column + i, here);
      }
      if (i + 1 < kGroundWindowCubes && plan.cubes[rank + 1].wall != here) {
        parts.cubes[rank].tile_side = add_face(first_row + j, here);
      }
    }
  }
}

// LE SOL DU PLAN, en pièces de GND : une tuile par cube, sa lightmap, le quart
// de sa texture — ou sa tuile composée, quand il en a une.
ro::formats::GndParts GroundOf(const GroundSources& sources, const GroundPlan& plan,
                               const ComposedGround& composed) {
  ro::formats::GndParts parts{.major_version = kGndMajor,
                              .minor_version = kGndMinor,
                              .width = kGroundWindowCubes,
                              .height = kGroundWindowCubes,
                              .proportion_ratio = kGndProportionRatio,
                              .texture_paths = sources.texture_paths,
                              .lightmap_width = kGroundLightmapSide,
                              .lightmap_height = kGroundLightmapSide};
  parts.lightmap_data.reserve(plan.lightmaps.size() *
                              static_cast<std::size_t>(kGroundLightmapTexels) *
                              (1 + kLightmapColorBytes));
  for (const PlannedShade& shade : plan.lightmaps) {
    parts.lightmap_data.insert(parts.lightmap_data.end(), shade.begin(), shade.end());
    parts.lightmap_data.insert(
        parts.lightmap_data.end(),
        static_cast<std::size_t>(kGroundLightmapTexels) * kLightmapColorBytes, 0);
  }
  parts.tiles.reserve(plan.cubes.size());
  parts.cubes.reserve(plan.cubes.size());
  for (std::size_t rank = 0; rank < plan.cubes.size(); ++rank) {
    const PlannedCube& cube = plan.cubes[rank];
    ro::formats::GndTile tile;
    auto texture = static_cast<std::int16_t>(cube.texture);
    const std::optional<ComposedTileRef>& own =
        rank < composed.tiles.size() ? composed.tiles[rank] : std::nullopt;
    if (own.has_value()) {
      texture = static_cast<std::int16_t>(sources.first_composed_page + own->page);
      // Les coins dans l'ordre du fichier, la tuile debout : l'est vers les u
      // croissants, le nord vers les v croissants.
      tile.u = {own->south_west[0], own->north_east[0], own->south_west[0], own->north_east[0]};
      tile.v = {own->south_west[1], own->south_west[1], own->north_east[1], own->north_east[1]};
    } else {
      // Une tache recomposée lit la version de son quart de tour, au même
      // point de texture.
      if (cube.texture < sources.recomposed_patches.size() &&
          sources.recomposed_patches[cube.texture].has_value()) {
        texture = static_cast<std::int16_t>(*sources.recomposed_patches[cube.texture] +
                                            cube.turn % kQuarterTurns);
      }
      // Les coins dans l'ordre du fichier : sud-ouest, sud-est, nord-ouest,
      // nord-est, chacun à sa place dans le motif tourné — dans son bord, s'il
      // est bordé.
      const auto rank_of_texture = static_cast<std::size_t>(texture);
      const float border = rank_of_texture < sources.motif_borders.size()
                               ? sources.motif_borders[rank_of_texture]
                               : 0.0F;
      for (std::size_t corner = 0; corner < tile.u.size(); ++corner) {
        const auto [u, v] =
            MotifPoint(cube.quarter_east + static_cast<std::int32_t>(corner % 2),
                       cube.quarter_north + static_cast<std::int32_t>(corner / 2), cube.turn);
        tile.u[corner] = border + u * (1.0F - 2.0F * border);
        tile.v[corner] = border + v * (1.0F - 2.0F * border);
      }
      if (cube.inset) InsetTile(tile);
    }
    parts.tiles.push_back(
        ro::formats::GndTile{.u = tile.u,
                             .v = tile.v,
                             .texture_index = texture,
                             .lightmap_index = static_cast<std::uint16_t>(cube.lightmap),
                             .color = cube.color});
    parts.cubes.push_back(
        ro::formats::GndCube{.corner_height = cube.corner_height,
                             .tile_up = static_cast<std::int32_t>(parts.tiles.size() - 1)});
  }
  if (sources.wall_texture.has_value()) AddWallFaces(parts, plan, *sources.wall_texture);
  return parts;
}

std::vector<ro::formats::GatCell> CellsOf(const GroundPlan& plan) {
  std::vector<ro::formats::GatCell> cells;
  cells.reserve(plan.passable.size());
  for (std::size_t rank = 0; rank < plan.passable.size(); ++rank) {
    cells.push_back(
        ro::formats::GatCell{.corner_height = plan.cell_heights[rank],
                             .type = plan.passable[rank] != 0 ? kGatWalkable : kGatBlocked});
  }
  return cells;
}

// L'altitude du monde au point (`east`, `north`) en cases de la fenêtre.
float WorldHeightAt(const ro::formats::GndMap& gnd, float east, float north) {
  const float depth = static_cast<float>(gnd.height()) * ro::render::kWorldUnitsPerCube;
  return ro::render::GroundHeightAt(gnd, east * kCellUnits,
                                    depth + ro::render::kWorldUnitsPerCube - north * kCellUnits);
}

// UNE POSE ENTRE DANS LE RSW quand son modèle a un fichier : son rang y est
// celui des poses qui y entrent avant elle.
[[nodiscard]] bool PoseEntersRsw(const std::map<std::string_view, std::string>& model_files,
                                 const PlannedPose& pose) {
  return model_files.contains(pose.model);
}

// LES POSES DU PLAN, dans le repère du RSW : relatives au centre de la carte,
// la hauteur comptée vers le bas comme dans le fichier.
std::vector<ro::formats::RswModel> ModelsOf(const GroundSources& sources, const GroundPlan& plan,
                                            const ro::formats::GndMap& gnd) {
  std::vector<ro::formats::RswModel> models;
  models.reserve(plan.poses.size());
  for (const PlannedPose& pose : plan.poses) {
    if (!PoseEntersRsw(sources.model_files, pose)) continue;
    const auto file = sources.model_files.find(pose.model);
    float lowest = WorldHeightAt(gnd, pose.east, pose.north);
    for (const float dx : {-kFootReachCells, kFootReachCells}) {
      for (const float dy : {-kFootReachCells, kFootReachCells}) {
        lowest = std::min(lowest, WorldHeightAt(gnd, pose.east + dx, pose.north + dy));
      }
    }
    ro::formats::RswModel model = PosePlacement(pose, lowest, gnd.width(), gnd.height());
    model.model_name = file->second;
    models.push_back(std::move(model));
  }
  return models;
}

// LA LUMIÈRE DES ACTEURS SUIT LA PENTE : un acteur prend la part de lumière
// que la pente garde sous ses pieds, comme le sol la prend dans sa couleur.
void ShadeGroundLight(ro::render::GroundLight& light, const GroundPlan& plan) {
  if (light.factors.size() != plan.cell_shades.size()) return;
  for (std::size_t cell = 0; cell < light.factors.size(); ++cell) {
    for (float& factor : light.factors[cell]) factor *= plan.cell_shades[cell];
  }
}

// LE NOM D'UNE PAGE DE LA TERRE COMPOSÉE : aucun fichier ne le porte.
std::string ComposedPageName(std::size_t page) {
  return std::string(kComposedPagePrefix) + std::to_string(page);
}

// LE NOM DE LA TACHE de rang `rank` recomposée pour le quart de tour `turn`.
std::string RecomposedPatchName(std::size_t rank, std::uint8_t turn) {
  return std::string(kRecomposedPatchPrefix) + std::to_string(rank) + "_" + std::to_string(turn);
}

// LA PLACE D'UNE PAGE OU D'UNE TACHE, tant que rien n'y est posé : un texel
// opaque, qu'aucun carreau ne lit.
ro::formats::Image PagePlaceholder() {
  return ro::formats::Image{
      .width = 1,
      .height = 1,
      .pixels = {kPlaceholderGrey, kPlaceholderGrey, kPlaceholderGrey, kPlaceholderOpaque},
      .file = ro::formats::ImageFile::kBmp};
}

// Vrai si aucun autre rang de `look` ne cite le fichier du rang `rank`.
bool OnlyRoleOfFile(const BiomeLook& look, std::size_t rank) {
  return std::ranges::count_if(look.textures, [&look, rank](const GroundTextureLook& other) {
           return other.texture == look.textures[rank].texture;
         }) == 1;
}

// Le rang de la première texture du rôle `role`, ou rien.
std::optional<std::size_t> RankOfRole(const BiomeLook& look, GroundTextureRole role) {
  for (std::size_t rank = 0; rank < look.textures.size(); ++rank) {
    if (look.textures[rank].role == role) return rank;
  }
  return std::nullopt;
}

// LA NAPPE DES MARES d'un terrain qui en a : le type, la houle et le cycle des
// images de la carte de référence, son niveau sous le sol de l'arène. Une houle
// plus haute que l'écart mouillerait le sol plat.
ro::formats::RswWater LavaWaterOf(const ro::sim::TerrainRule& rule,
                                  const ro::formats::RswScene& reference) {
  ro::formats::RswWater water = reference.water();
  water.present =
      water.present && (rule.lava_flow_per_mille != 0 ||
                        std::ranges::any_of(rule.pieces, &ro::sim::TerrainPieceRule::lava));
  water.level = kGroundLavaLevelUnits;
  water.wave_height = std::clamp(water.wave_height, 0.0F, kGroundLavaMostWaveUnits);
  return water;
}

// Chaque fichier de modèle que le biome cite, une fois.
std::vector<std::string_view> ModelsCited(const BiomeLook& look) {
  std::vector<std::string_view> cited;
  for (const PieceLook& piece : look.pieces) {
    for (const PieceModelSlot& slot : piece.slots) {
      for (const GroundModelChoice& choice : slot.models) cited.push_back(choice.model);
    }
  }
  for (const SeedLook& seed : look.seeds) cited.push_back(seed.model);
  for (const SeedLook& seed : look.verge_seeds) cited.push_back(seed.model);
  for (const WallLampLook& lamp : WallLampLooksOf(look)) cited.push_back(lamp.model);
  std::ranges::sort(cited);
  const auto [first, last] = std::ranges::unique(cited);
  cited.erase(first, last);
  return cited;
}

}  // namespace

Result<GroundSources> OpenGroundSources(ro::vfs::Vfs& vfs, const ro::sim::TerrainRule& rule,
                                        std::uint64_t run_seed, const BiomeLook& look,
                                        ro::core::LoadProgress* progress) {
  const std::string reference(look.reference_map);
  auto rsw_bytes = vfs.Read(vfs.res_names().MapFilePath(reference + ".rsw"));
  if (!rsw_bytes) return std::unexpected(rsw_bytes.error());
  auto reference_rsw = ro::formats::RswScene::Parse(*rsw_bytes);
  if (!reference_rsw) return std::unexpected(reference_rsw.error());

  const ro::formats::RswLight light = reference_rsw->light();
  const ro::formats::RswWater lava_water = LavaWaterOf(rule, *reference_rsw);
  const ro::render::SceneLight scene_light = ro::render::MakeSceneLight(light);
  std::vector<std::string> texture_paths;
  for (const GroundTextureLook& texture : look.textures) {
    auto raw = RawName(texture.texture);
    if (!raw) return std::unexpected(raw.error());
    texture_paths.push_back(std::move(*raw));
  }
  for (std::size_t page = 0; page < kComposedAtlasPages; ++page) {
    texture_paths.push_back(ComposedPageName(page));
  }
  std::vector<std::optional<std::size_t>> recomposed_patches(look.textures.size());
  for (std::size_t rank = 0; rank < look.textures.size(); ++rank) {
    const GroundTextureRole role = look.textures[rank].role;
    if (role != GroundTextureRole::kPatch && role != GroundTextureRole::kScatter) continue;
    recomposed_patches[rank] = texture_paths.size();
    for (std::uint8_t turn = 0; turn < kQuarterTurns; ++turn) {
      texture_paths.push_back(RecomposedPatchName(rank, turn));
    }
  }
  std::map<std::string_view, std::string> model_files;
  std::vector<ro::formats::RswModel> every_model;
  for (const std::string_view model : ModelsCited(look)) {
    auto raw = RawName(model);
    if (!raw) return std::unexpected(raw.error());
    ro::formats::RswModel cited;
    cited.model_name = *raw;
    every_model.push_back(std::move(cited));
    model_files.emplace(model, std::move(*raw));
  }

  // LA BIBLIOTHÈQUE : un sol d'un cube qui cite toutes les textures, un décor
  // qui cite tous les modèles, et sous la nappe des mares, s'il y en a, pour en
  // lire les images. Ce qu'elle lit, les fenêtres le reprennent.
  ro::formats::GndCube library_cube;
  if (lava_water.present) library_cube.corner_height.fill(kGroundLavaDepthUnits);
  auto ground =
      ro::formats::GndMap::Assemble(ro::formats::GndParts{.major_version = kGndMajor,
                                                          .minor_version = kGndMinor,
                                                          .width = 1,
                                                          .height = 1,
                                                          .proportion_ratio = kGndProportionRatio,
                                                          .texture_paths = texture_paths,
                                                          .cubes = {library_cube}});
  if (!ground) return std::unexpected(ground.error());
  ro::render::MapScene library = ro::render::AssembleMapScene(
      vfs, look.reference_map, std::move(*ground),
      ro::formats::RswScene::Assemble(SyntheticHeader(), light, std::move(every_model), lava_water),
      ro::render::MapSceneOptions{.edit = ro::mapedit::MapEdit(), .progress = progress});
  // LES PAGES DE LA TERRE COMPOSÉE ET LES TACHES RECOMPOSÉES n'ont pas de
  // fichier : leur place d'un texel ne compte pas pour une texture absente.
  const std::size_t first_composed_page = look.textures.size();
  for (std::size_t rank = first_composed_page; rank < library.terrain_textures.size(); ++rank) {
    ro::formats::Image& kept = library.terrain_textures[rank];
    if (kept.empty() && library.missing_terrain_textures > 0) --library.missing_terrain_textures;
    kept = PagePlaceholder();
  }
  std::optional<GroundComposeSources> compose;
  const std::optional<std::size_t> grass = RankOfRole(look, GroundTextureRole::kGrass);
  const std::optional<std::size_t> dirt = RankOfRole(look, GroundTextureRole::kPathFull);
  const std::optional<std::size_t> wall = RankOfRole(look, GroundTextureRole::kWall);
  if (grass.has_value() && dirt.has_value() && !look.square_paths) {
    compose =
        MakeGroundComposeSources(library.terrain_textures[*grass], library.terrain_textures[*dirt]);
  }
  std::optional<GroundComposeSources> compose_ember;
  const std::optional<std::size_t> ember = RankOfRole(look, GroundTextureRole::kEmberFull);
  if (compose.has_value() && ember.has_value()) {
    compose_ember = MakeGroundComposeSources(library.terrain_textures[*grass],
                                             library.terrain_textures[*ember]);
  }
  // Les taches se recomposent une fois pour toutes : les fenêtres les
  // reprennent de la bibliothèque.
  for (std::size_t rank = 0; rank < recomposed_patches.size(); ++rank) {
    if (!recomposed_patches[rank].has_value()) continue;
    for (std::uint8_t turn = 0; turn < kQuarterTurns; ++turn) {
      std::optional<ro::formats::Image> recomposed =
          compose.has_value() ? ComposePatchTexture(*compose, library.terrain_textures[rank], turn)
                              : std::nullopt;
      if (!recomposed.has_value()) {
        recomposed_patches[rank].reset();
        break;
      }
      library.terrain_textures[*recomposed_patches[rank] + turn] = std::move(*recomposed);
    }
  }
  // LES MOTIFS QUI SE RÉPÈTENT D'UN EMPLACEMENT À L'AUTRE se lisent bordés de
  // la période suivante : l'herbe de fond, la terre pleine, chaque tache
  // recomposée. Une texture que deux rôles partagent garde sa lecture.
  std::vector<float> motif_borders(texture_paths.size(), 0.0F);
  const auto border = [&](std::size_t rank, const ro::formats::Image& beyond, std::uint8_t turn) {
    ro::formats::Image& image = library.terrain_textures[rank];
    ro::formats::Image bordered = BorderMotif(image, beyond, turn);
    if (bordered.width == image.width) return;
    motif_borders[rank] =
        static_cast<float>(kMotifBorderTexels) / static_cast<float>(bordered.width);
    image = std::move(bordered);
  };
  if (compose.has_value()) {
    if (OnlyRoleOfFile(look, *grass)) border(*grass, compose->grass, 0);
    if (OnlyRoleOfFile(look, *dirt)) border(*dirt, compose->dirt, 0);
    if (compose_ember.has_value() && OnlyRoleOfFile(look, *ember)) {
      border(*ember, compose_ember->dirt, 0);
    }
    for (const std::optional<std::size_t>& first : recomposed_patches) {
      if (!first.has_value()) continue;
      for (std::uint8_t turn = 0; turn < kQuarterTurns; ++turn) {
        border(*first + turn, compose->grass, turn);
      }
    }
  }
  // UN MODÈLE ABSENT DE L'INSTALLATION ne se pose pas : une fenêtre ne cite que
  // ce que la bibliothèque tient, et ne lit donc aucun fichier.
  std::erase_if(model_files, [&library](const auto& cited) {
    return std::ranges::none_of(library.models, [&cited](const ro::render::ModelInstances& kept) {
      return kept.rsm_file == cited.second;
    });
  });
  return GroundSources{.rule = &rule,
                       .run_seed = run_seed,
                       .look = &look,
                       .light = light,
                       .lava_water = lava_water,
                       .plan_light = GroundPlanLight{.toward_sun = scene_light.direction,
                                                     .ambient = scene_light.ambient,
                                                     .diffuse = scene_light.diffuse},
                       .texture_paths = std::move(texture_paths),
                       .model_files = std::move(model_files),
                       .library = std::move(library),
                       .compose = std::move(compose),
                       .compose_ember = std::move(compose_ember),
                       .first_composed_page = first_composed_page,
                       .recomposed_patches = std::move(recomposed_patches),
                       .motif_borders = std::move(motif_borders),
                       .wall_texture = wall};
}

Result<MapStage> AssembleGroundWindow(ro::vfs::Vfs& vfs, const GroundSources& sources,
                                      const GroundPlan& plan, std::string name,
                                      std::int32_t ground_subdivisions) {
  ComposedGround composed;
  if (sources.compose.has_value()) {
    composed = ComposeGround(*sources.compose, sources.run_seed, plan,
                             sources.compose_ember ? &*sources.compose_ember : nullptr);
    if (composed.overflow > 0) {
      ro::core::LogWarning(
          "sol généré : {} cubes de lisière gardent leurs carreaux, faute de place",
          composed.overflow);
    }
  }
  auto gnd = ro::formats::GndMap::Assemble(GroundOf(sources, plan, composed));
  if (!gnd) return std::unexpected(gnd.error());
  auto gat = ro::formats::GatMap::Assemble(kGroundWindowCells, kGroundWindowCells, CellsOf(plan));
  if (!gat) return std::unexpected(gat.error());
  std::vector<ro::formats::RswModel> models = ModelsOf(sources, plan, *gnd);
  ro::render::MapScene scene = ro::render::AssembleMapScene(
      vfs, sources.look->reference_map, std::move(*gnd),
      ro::formats::RswScene::Assemble(SyntheticHeader(), sources.light, std::move(models),
                                      sources.lava_water),
      ro::render::MapSceneOptions{.ground_subdivisions = ground_subdivisions,
                                  .edit = ro::mapedit::MapEdit(),
                                  .resources = &sources.library});
  for (std::size_t page = 0; page < composed.pages.size(); ++page) {
    const std::size_t rank = sources.first_composed_page + page;
    if (composed.pages[page].empty() || rank >= scene.terrain_textures.size()) continue;
    scene.terrain_textures[rank] = std::move(composed.pages[page]);
  }
  // LA PART PURE DU TÉLÉVERSEMENT avec le reste : le fil qui monte la fenêtre
  // n'a plus qu'à copier.
  ro::render::PrepareSceneUpload(scene);
  auto stage = AssembleMapStage(std::move(name), std::move(scene), std::move(*gat));
  if (!stage) return stage;
  ShadeGroundLight(stage->ground_light, plan);
  ShadeGroundLight(stage->ground_laid_light, plan);
  return stage;
}

std::vector<GroundBreakablePose> GroundBreakablePoses(
    const std::map<std::string_view, std::string>& model_files, const GroundPlan& plan) {
  std::vector<GroundBreakablePose> breakables;
  std::size_t rsw_rank = 0;
  for (const PlannedPose& pose : plan.poses) {
    if (!PoseEntersRsw(model_files, pose)) continue;
    if (pose.hides_when_burst && pose.piece < plan.pieces.size()) {
      const ro::sim::PlacedPiece& placed = plan.pieces[pose.piece].placed;
      breakables.push_back(GroundBreakablePose{
          .rsw_rank = rsw_rank, .piece_x_cells = placed.x, .piece_y_cells = placed.y});
    }
    ++rsw_rank;
  }
  return breakables;
}

void BrokenPoseRanks(std::span<const GroundBreakablePose> breakables,
                     std::span<const ro::sim::CellPosition> burst, std::vector<std::size_t>& into) {
  into.clear();
  if (burst.empty()) return;
  for (const GroundBreakablePose& pose : breakables) {
    const bool broken = std::ranges::any_of(burst, [&pose](const ro::sim::CellPosition& corner) {
      return std::int32_t{corner.x} == pose.piece_x_cells &&
             std::int32_t{corner.y} == pose.piece_y_cells;
    });
    if (broken) into.push_back(pose.rsw_rank);
  }
}

Result<GroundWindow> BuildGroundWindow(ro::vfs::Vfs& vfs, const GroundSources& sources,
                                       GroundWindowOrigin origin, std::string name,
                                       std::int32_t ground_subdivisions) {
  const GroundPlan plan =
      PlanGroundWindow(*sources.rule, sources.run_seed, *sources.look, origin, sources.plan_light);
  auto stage = AssembleGroundWindow(vfs, sources, plan, std::move(name), ground_subdivisions);
  if (!stage) return std::unexpected(stage.error());
  return GroundWindow{.stage = std::move(*stage),
                      .breakables = GroundBreakablePoses(sources.model_files, plan)};
}

}  // namespace moonclient
