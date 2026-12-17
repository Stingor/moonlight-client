#include "effects/effect_paint.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "ro/render/effect_render_word.h"
#include "ro/render/ground_quad.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_depth_map.h"

namespace moonclient {

namespace {

// LA SEULE CARTE OÙ LE CLIENT DOUBLE LA BOÎTE DE DISPERSION, nommée en clair
// dans son code. Le nôtre est sans extension, le sien avec.
constexpr std::string_view kWideScatterMapName = "ecl_fild01";

// LES CASES D'UN LOT, POSEES SUR LE RELIEF : chaque cellule y prend ses quatre
// coins du fichier de carte, et garde la portion d'image que la figure lui a
// donnee.
//
// ⚠ C'EST ICI QUE LES DEUX MOITIES SE REJOIGNENT. La figure sait quelle portion
// d'image va sur quelle case et ne sait pas ou sont les cases ; la carte sait ou
// sont les cases et ignore tout de l'effet. Une case hors grille ne rend rien,
// et c'est la meme regle que pour le curseur au sol.
void PlaceGroundCells(const DrawnGroundCells& lot, const ro::formats::GndMap& gnd,
                      const ro::formats::GatMap& gat, std::vector<ro::render::GroundQuad>& quads) {
  const std::array<std::int32_t, 2> centre =
      ro::render::CellAtPosition(gnd, lot.ground_position.x, lot.ground_position.z);
  for (const ro::render::EffectGroundCellPaint& peinture : lot.cells) {
    std::optional<ro::render::GroundQuad> quad =
        ro::render::ComposeGroundCellQuad(gnd, gat, centre[0] + peinture.cell_offset_x,
                                          centre[1] + peinture.cell_offset_y, peinture.color);
    if (!quad.has_value()) {
      continue;
    }
    quad->texture_uv = peinture.texture_uv;
    quads.push_back(*quad);
  }
}

// UN LOT DE SPRITES D'EFFET. LA MATIÈRE S'ÉCLAIRE comme un corps, sans l'ombre
// du soleil ; une lueur additive garde sa pleine force. Voir
// `ro::render::EffectLighting`.
void PaintEffectSpriteLot(ro::render::SpriteRenderer& sprites, const ro::render::Camera& camera,
                          std::span<const ro::render::DrawnActor> actors, float aspect_ratio,
                          bool additive, bool depth_tested, const ro::render::SceneFog& fog,
                          const ro::render::EffectLighting& lighting) {
  using Sprites = ro::render::SpriteRenderer;
  const Sprites::DepthTest depth_test =
      depth_tested ? Sprites::DepthTest::kOn : Sprites::DepthTest::kOff;
  if (additive) {
    sprites.Draw(camera, actors, aspect_ratio, Sprites::Blending::kAdditive,
                 Sprites::DepthWrite::kOff, depth_test, fog);
    return;
  }
  sprites.Draw(camera, actors, aspect_ratio, Sprites::Blending::kOver, Sprites::DepthWrite::kOff,
               depth_test, fog, Sprites::DrawOrder::kFarthestFirst,
               Sprites::BodySilhouette::kIgnored, lighting.sun, lighting.light.daylight,
               lighting.points != nullptr ? *lighting.points : ro::render::PointLightSet());
}

// Les SPRITES des nœuds du lot demandé : ceux qui passent sous les `.str`, ou
// les autres.
void PaintNodeSprites(const EffectNodesInPlay& nodes, const EffectPainters& to, bool before_str) {
  for (const EffectNodesInPlay::SpriteNodeBatch& lot : nodes.SpriteBatches()) {
    if (lot.paints_before_str != before_str) {
      continue;
    }
    PaintEffectSpriteLot(*to.sprites, *to.camera, lot.actors, to.aspect_ratio, lot.additive,
                         lot.depth_tested, to.fog, to.lighting);
  }
}

// LES SPRITES DES CLASSES du lot demandé : ceux qui passent sous les `.str`, ou
// les autres. Ceux qui passent sous les corps se peignent ailleurs, avant eux.
void PaintClassSprites(const EffectsInPlay& effects, ro::render::SpriteRenderer& sprites,
                       const ro::render::Camera& camera, float aspect_ratio,
                       const ro::render::SceneFog& fog, const ro::render::EffectLighting& lighting,
                       bool behind_actors, bool before_str) {
  for (const EffectClassesInPlay::SpriteBatch& lot : effects.Classes().SpriteBatches()) {
    if (lot.behind_actors != behind_actors || (!behind_actors && lot.before_str != before_str)) {
      continue;
    }
    PaintEffectSpriteLot(sprites, camera, lot.actors, aspect_ratio, lot.additive, lot.depth_tested,
                         fog, lighting);
  }
}

// Quels lots sous les `.str` une passe prend : les solides plantés, que les
// sprites des nœuds recouvrent, ou tout le reste. Voir
// `ro::render::EffectLotPaintsUnderNodeSprites`.
enum class UnderStrLots : std::uint8_t { kPlantedSolids, kOthers };

// Les QUADS DU MONDE du lot demandé.
void PaintWorldQuads(std::span<const ro::render::DrawnWorldQuads> lots, const EffectPainters& to,
                     bool before_str, UnderStrLots wanted = UnderStrLots::kOthers) {
  std::vector<ro::render::DrawnWorldQuads> kept;
  kept.reserve(lots.size());
  for (const ro::render::DrawnWorldQuads& lot : lots) {
    const bool under_sprites =
        ro::render::EffectLotPaintsUnderNodeSprites(lot.planted_solid, lot.render_word);
    if (ro::render::EffectLotPaintsBeforeStr(lot.render_word) == before_str &&
        under_sprites == (wanted == UnderStrLots::kPlantedSolids)) {
      kept.push_back(lot);
    }
  }
  if (!kept.empty()) {
    to.effects->set_water_side(to.submerged_apart ? ro::render::EffectWaterSide::kOver
                                                  : ro::render::EffectWaterSide::kWhole);
    to.effects->DrawWorldQuads(*to.camera, kept, to.aspect_ratio, to.fog, to.lighting);
    to.effects->set_water_side(ro::render::EffectWaterSide::kWhole);
  }
}

}  // namespace

ro::render::EffectScatterWorld EffectScatterWorldOf(const MapStage& stage) {
  // ⚠ LA TROUPE PARLE EN COORDONNÉES DU MONDE, la carte en CELLULES, et la
  // conversion est ici : c'est le seul endroit qui tienne les deux.
  // `GroundPositionAt` rend le sol de la grille de MARCHABILITÉ — celui où un
  // acteur se tient, donc celui où une pièce rebondit, et non le décor visible.
  ro::render::EffectScatterWorld node_world;
  node_world.ground_height = [&stage](float world_x, float world_z) {
    const std::array<float, 2> cellule =
        ro::render::FractionalCellAt(stage.scene.gnd, world_x, world_z);
    return GroundPositionAt(stage, cellule[0], cellule[1])[1];
  };
  node_world.water_height = [&stage](float world_x, float world_z) {
    return ro::render::WaterHeightAbove(
        stage.scene.shore_foam.depth_map, stage.scene.water.zones,
        ro::render::GroundHeightAt(stage.scene.gnd, world_x, world_z), world_x, world_z);
  };
  // ET LA CARTE QUI ÉLARGIT LES DISPERSIONS, que le client nomme en clair : il
  // compare le nom courant à « ecl_fild01.rsw » et double alors la boîte où ses
  // particules tombent. Le nôtre est sans extension, le sien avec.
  node_world.wide_scatter = stage.name == kWideScatterMapName;
  // LA MÊME CARTE, ET LE MÊME TEST, plafonnent l'alpha du carré teinté.
  node_world.caps_tinted_quad_alpha = stage.name == kWideScatterMapName;
  return node_world;
}

// 🔴 CE QUI SE PEINT SOUS LES FICHIERS `.str` D'ABORD. Le client vide le seau
// des fichiers après tous ses seaux triés, addition comprise : un nœud au mot
// du constructeur passe DESSOUS l'image d'un `.str`, quel que soit l'ordre des
// naissances. Peindre tous les fichiers avant tous les nœuds couvrait l'éclat
// de feu de Fire Bolt de la flèche et de l'anneau qui l'ont apporté. Voir
// `ro::render::EffectRenderWordPaintsBeforeStr`.
void PaintEffectsUnderStr(const EffectsInPlay& effects, const EffectNodesInPlay& nodes,
                          const EffectPainters& to) {
  PaintWorldQuads(effects.LaidOnGround(), to, true);
  // LES SOLIDES PLANTÉS AVANT LES SPRITES DES NŒUDS, qui passent dessus.
  PaintWorldQuads(nodes.WorldQuads(), to, true, UnderStrLots::kPlantedSolids);
  PaintNodeSprites(nodes, to, true);
  // LES FLAMMES CALCULÉES des torches, avec les sprites des nœuds : leur mot de
  // rendu les range sous les `.str`. Voir `ro/render/flame.h`.
  to.effects->DrawFlames(*to.camera, nodes.flames().drawn(), to.aspect_ratio, to.fog);
  PaintClassSprites(effects, *to.sprites, *to.camera, to.aspect_ratio, to.fog, to.lighting, false,
                    true);
  PaintWorldQuads(nodes.WorldQuads(), to, true);
}

void PaintClassSpritesBehindActors(EffectsInPlay& effects, ro::render::SpriteRenderer& sprites,
                                   const ro::render::Camera& camera, float aspect_ratio,
                                   const ro::render::SceneFog& fog,
                                   const ro::render::EffectLighting& lighting) {
  PaintClassSprites(effects, sprites, camera, aspect_ratio, fog, lighting, true, true);
}

void PaintStrEffects(const EffectsInPlay& effects, const EffectNodesInPlay& nodes,
                     std::span<const ro::render::DrawnEffect> played, const EffectPainters& to) {
  if (!played.empty()) {
    to.effects->Draw(*to.camera, played, to.aspect_ratio);
  }
  // ET CE QU'UNE MÉTHODE NOMMÉE A COUCHÉ AU SOL, en quads du monde.
  PaintWorldQuads(effects.LaidOnGround(), to, false);
  PaintNodeSprites(nodes, to, false);
  // ET LES SPRITES DES CLASSES D'EFFET que leur mot range après les `.str`,
  // composés au même battement qu'eux.
  PaintClassSprites(effects, *to.sprites, *to.camera, to.aspect_ratio, to.fog, to.lighting, false,
                    false);
}

void PaintEffectsLast(EffectsInPlay& effects, EffectNodesInPlay& nodes, const EffectPainters& to) {
  PaintWorldQuads(nodes.WorldQuads(), to, false);
  // LES CASES DE TERRAIN, juste apres les quads du monde : ce sont des marques
  // de SOL, et elles se peignent comme le curseur au sol — en epousant le
  // relief, et en passant devant lui d'un biais de profondeur.
  //
  // ⚠ SANS LA GRILLE DE FRANCHISSEMENT, RIEN NE SE PEINT. Les quatre hauteurs
  // d'une cellule viennent du .gat et de nulle part ailleurs ; une carte lue
  // sans lui garde ses effets de sol muets, comme elle garde son curseur.
  if (const std::span<const DrawnGroundCells> cases = nodes.GroundCells();
      !cases.empty() && to.ground_quads != nullptr && to.stage != nullptr &&
      to.stage->gat.has_value()) {
    std::vector<ro::render::GroundQuad> quads;
    std::vector<ro::render::DrawnGroundQuads> lots;
    std::vector<std::size_t> premiers;
    lots.reserve(cases.size());
    premiers.reserve(cases.size());
    for (const DrawnGroundCells& lot : cases) {
      premiers.push_back(quads.size());
      PlaceGroundCells(lot, to.stage->scene.gnd, *to.stage->gat, quads);
      lots.push_back(ro::render::DrawnGroundQuads{{}, lot.texture_path, lot.texture});
    }
    // Les vues se prennent APRES que le tableau a fini de grandir : les prendre
    // au fil des ajouts les laisserait pendre a la premiere reallocation.
    for (std::size_t rang = 0; rang < lots.size(); ++rang) {
      const std::size_t fin = rang + 1 < lots.size() ? premiers[rang + 1] : quads.size();
      lots[rang].quads = std::span(quads).subspan(premiers[rang], fin - premiers[rang]);
    }
    to.ground_quads->Draw(*to.camera, lots, to.aspect_ratio, to.fog);
  }
  // LES FICHIERS QUI SE PEIGNENT PAR-DESSUS TOUT, après tout ce qui est du
  // monde : le client vide leurs seaux les derniers. Voir
  // `ro::render::StrPaintsOverEverything`.
  if (const std::span<const ro::render::DrawnEffect> dessus = effects.DrawnOverEverything();
      !dessus.empty()) {
    to.effects->Draw(*to.camera, dessus, to.aspect_ratio);
  }
  // ⚠ ET LA QUATRIEME VOIE EN DERNIER, parce qu'elle ne se projette pas : ses
  // coins sont deja des PIXELS, et rien de ce qu'elle peint n'appartient au
  // monde. Voir l'ADR 0022.
  if (const std::span<const ro::render::DrawnScreenQuads> screen =
          nodes.ScreenQuads(*to.camera, to.viewport_width, to.viewport_height);
      !screen.empty()) {
    to.effects->DrawScreenQuads(screen, to.viewport_width, to.viewport_height);
  }
  // Et ce que les CLASSES peignent en plein écran — le givre d'une gelure —,
  // par la même voie, après tout le reste.
  if (const std::span<const ro::render::DrawnScreenQuads> screen = effects.Classes().ScreenQuads();
      !screen.empty()) {
    to.effects->DrawScreenQuads(screen, to.viewport_width, to.viewport_height);
  }
}

ro::render::MirroredEffectsPaint MirrorEffects(
    const EffectsInPlay& effects, const EffectNodesInPlay& nodes,
    ro::render::EffectRenderer& renderer, ro::render::SpriteRenderer& sprites,
    const MirroredActors& actors, const ro::render::Camera& camera, float aspect_ratio,
    const ro::render::SceneFog& fog, const ro::render::EffectLighting& lighting) {
  return [&effects, &nodes, &renderer, &sprites, actors, &camera, aspect_ratio, &fog,
          lighting](float water_level) {
    using Sprites = ro::render::SpriteRenderer;
    const std::span<const ro::render::DrawnEffect> behind = effects.DrawnBehindActors();
    const std::span<const ro::render::DrawnEffect> among = effects.DrawnAmongActors();
    const std::span<const ro::render::DrawnEffect> over = effects.DrawnOverEverything();
    const std::span<const ro::render::DrawnWorldQuads> laid = effects.LaidOnGround();
    const std::span<const ro::render::DrawnWorldQuads> quads = nodes.WorldQuads();
    const auto class_sprites = effects.Classes().SpriteBatches();
    if (behind.empty() && among.empty() && over.empty() && laid.empty() && quads.empty() &&
        class_sprites.empty() && nodes.SpriteBatches().empty() && nodes.flames().drawn().empty() &&
        actors.halos.empty() && actors.veils.empty() && actors.birds.empty()) {
      return false;
    }
    EffectPainters to;
    to.sprites = &sprites;
    to.effects = &renderer;
    to.camera = &camera;
    to.aspect_ratio = aspect_ratio;
    to.fog = fog;
    to.lighting = lighting;
    const auto paint_actors = [&](std::span<const ro::render::DrawnActor> lot) {
      PaintEffectSpriteLot(sprites, camera, lot, aspect_ratio, /*additive=*/false,
                           /*depth_tested=*/true, fog, lighting);
    };
    renderer.set_mirror(water_level);
    sprites.set_mirror(water_level);
    // DERRIÈRE LES CORPS, qui y ouvrent ensuite leur trou.
    renderer.Draw(camera, behind, aspect_ratio);
    PaintClassSprites(effects, sprites, camera, aspect_ratio, fog, lighting, true, true);
    paint_actors(actors.halos);
    const bool sprites_behind =
        std::ranges::any_of(class_sprites, &EffectClassesInPlay::SpriteBatch::behind_actors);
    if (!behind.empty() || !actors.halos.empty() || sprites_behind) {
      sprites.set_mirror(water_level, Sprites::MirrorPass::kErase);
      paint_actors(actors.bodies);
      sprites.set_mirror(water_level);
    }
    paint_actors(actors.veils);
    paint_actors(actors.birds);
    // LES EFFETS, dans l'ordre de `PaintEffectsUnderStr`, `PaintStrEffects` et
    // `PaintEffectsLast`.
    PaintEffectsUnderStr(effects, nodes, to);
    PaintStrEffects(effects, nodes, among, to);
    PaintWorldQuads(quads, to, false);
    renderer.Draw(camera, over, aspect_ratio);
    sprites.set_mirror(std::nullopt);
    renderer.set_mirror(std::nullopt);
    return true;
  };
}

std::function<bool(const ro::render::PuddleMap&)> MirrorInPuddles(
    ro::render::SpriteRenderer& sprites, const ro::render::Camera& camera,
    const MirroredActors& actors, std::span<const ro::render::DrawnActor> carts,
    std::span<const ro::render::DrawnActor> map_sprites, PaintActorLot paint_lot,
    ro::render::MirroredEffectsPaint effects) {
  return [&sprites, &camera, actors, carts, map_sprites, paint_lot = std::move(paint_lot),
          effects = std::move(effects)](const ro::render::PuddleMap& puddles) {
    ro::render::PuddleFeet feet(puddles, camera, [&sprites](const ro::render::ComposedActor& body) {
      return sprites.ContactsOfBody(body).bottom;
    });
    feet.Learn(actors.bodies);
    const ro::render::MirrorFeet foot_of = [&feet](const ro::render::DrawnActor& actor) {
      return feet.Of(actor);
    };
    sprites.set_mirror_feet(&foot_of);
    paint_lot(actors.halos, false);
    paint_lot(actors.bodies, true);
    paint_lot(carts, true);
    paint_lot(map_sprites, true);
    paint_lot(actors.veils, false);
    paint_lot(actors.birds, true);
    sprites.set_mirror_feet(nullptr);
    if (effects != nullptr) {
      if (const std::optional<float> level =
              ro::render::NearestPuddleLevel(puddles, camera.look_at)) {
        static_cast<void>(effects(*level));
      }
    }
    return true;
  };
}

void GatherEffectLights(EffectsInPlay& effects, const EffectNodesInPlay& nodes,
                        const ro::render::Camera& camera, ro::render::TextureGlowCache& glows,
                        ro::render::SpriteGlowCache& sprite_glows,
                        std::vector<ro::render::PointLight>& out) {
  out.clear();
  const ro::render::BillboardBasis basis = ro::render::MakeBillboardBasis(camera);
  for (const std::span<const ro::render::DrawnEffect> files :
       {effects.DrawnBehindActors(), effects.DrawnAmongActors(), effects.DrawnOverEverything()}) {
    ro::render::EffectLightsOf(files, {}, basis, glows, out);
  }
  ro::render::EffectLightsOf({}, effects.LaidOnGround(), basis, glows, out);
  ro::render::EffectLightsOf({}, nodes.WorldQuads(), basis, glows, out);
  // Les sprites d'une image se réunissent tous avant d'éclairer : la traînée
  // d'une boule de feu peut tomber dans un autre lot que sa tête.
  std::vector<ro::render::DrawnActor> sprites;
  for (const EffectNodesInPlay::SpriteNodeBatch& lot : nodes.SpriteBatches()) {
    sprites.insert(sprites.end(), lot.actors.begin(), lot.actors.end());
  }
  for (const EffectClassesInPlay::SpriteBatch& lot : effects.Classes().SpriteBatches()) {
    sprites.insert(sprites.end(), lot.actors.begin(), lot.actors.end());
  }
  ro::render::EffectSpriteLightsOf(sprites, basis, sprite_glows, out);
}

}  // namespace moonclient
