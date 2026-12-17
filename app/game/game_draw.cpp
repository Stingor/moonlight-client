// LE DESSIN DU MONDE : le terrain, le décor, les acteurs, les effets, puis ce
// qui se peint en coordonnées d'écran.
//
// ⚠ C'EST L'ORDRE QUI FAIT L'IMAGE, et c'est pourquoi cette étape est seule dans
// son fichier : chaque couche masque, éclaircit ou découpe la précédente, et
// presque chaque ligne porte la raison d'être à sa place plutôt qu'ailleurs.

#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "ro/net/actor_name.h"
#include "ro/net/movement.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/edited_map_effects.h"
#include "ro/render/foliage_wind.h"
#include "ro/render/ground_cursor.h"
#include "ro/render/ground_pick.h"
#include "ro/render/map_point_lights.h"
#include "ro/render/skill_area.h"
#include "ro/render/sprite_catalog.h"
#include "ro/sim/actor.h"
#include "ro/sim/damage_meter.h"
#include "ro/sim/ground_skill_log.h"
#include "ro/sim/skill_book.h"

#include "chat/emotion_view.h"
#include "effects/effect_layers.h"
#include "effects/hat_effect_dyes.h"
#include "game/game.h"
#include "game/over_world_layer.h"
#include "game/quest_stage.h"
#include "game/setting_destination_open.h"
#include "game/survivors_presence_mode.h"
#include "game/ui_answers.h"
#include "game/ui_stage.h"
#include "game/ui_stage_views.h"
#include "options/grey_world_options.h"
#include "options/pick_precision_options.h"
#include "options/shop_options.h"
#include "options/signboard_options.h"
#include "options/sprite_sound_options.h"
#include "world/actor_carts.h"
#include "world/actor_falcons.h"
#include "world/actor_models.h"
#include "world/armed_cursor.h"
#include "world/click_action.h"
#include "world/companion_zones_view.h"
#include "world/decor_veil_view.h"
#include "world/grey_world_view.h"
#include "world/ground_unit_view.h"
#include "world/hit_popups.h"
#include "world/map_sprites.h"
#include "world/music_player_stage.h"
#include "world/overlay_view.h"
#include "world/pick_box_view.h"
#include "world/scene_graphics.h"
#include "world/screen_overlays.h"
#include "world/weather_stage.h"

namespace moonclient {

std::optional<ro::sim::CellPosition> Game::HoveredCell() const {
  return GroundCellAt((*stage_), camera_, aspect_ratio_, mouse_.x, mouse_.y,
                      static_cast<float>(shell_.width()), static_cast<float>(shell_.height()));
}

ro::core::Result<void> Game::DrawWorld(std::uint32_t now_ms) {
  // ⚠ LA TAILLE DE LA FENÊTRE SE LIT, ELLE NE SE MESURE PAS ICI : la coquille
  // la relève une fois par image, en tête de boucle. Voir `ClientShell::width`
  // — la mesurer dans le dessin du MONDE la laisserait périmée pour tout écran
  // qui n'en dessine aucun.

  // LA CASE QUE LA SOURIS DÉSIGNE, cherchée UNE FOIS pour toute l'image. Trois
  // choses en dépendent — le cadre posé au sol, la marche tenue, la forme du
  // curseur —, et la chercher coûte une marche du rayon le long du terrain.
  const std::optional<ro::sim::CellPosition> hovered_cell = HoveredCell();
  const ro::ui::PickTuning pick_tuning = ro::ui::PickTuningOf(
      windows_.staff_tools->look.picking, Rights().staff_tools, static_cast<float>(shell_.width()),
      settings_->options().pages().pick_precision->floor_shift());

  // L'APERÇU DE LA MINIMAP, peint avant que l'image ne lie sa cible : la passe
  // emprunte les renderers de la carte, et ne se refait qu'au changement. La
  // minimap en cases de GreyWorld passe devant, et l'aperçu ne se peint alors
  // pas.
  const ro::render::GreyWorldLook& minimap_grey_world =
      settings_->options().pages().grey_world->look();
  if (const ro::ui::MinimapLayout& minimap = shell_.layouts().minimap();
      minimap.shown && ro::render::GreyWorldPaintsMinimap(minimap_grey_world) &&
      stage_->gat.has_value()) {
    grey_world_minimap_.Refresh(stage_->name, stage_->scene.gnd, *stage_->gat,
                                stage_->blocked_cells, minimap_grey_world);
  } else if (minimap.shown && minimap.settings.rendered_map) {
    const ro::sim::WalkMap* walk = PlannedMapOf(*stage_);
    // L'APERÇU SE PEINT SANS VENT : peint une fois, il figerait les feuilles en
    // plein balancement. Le vent de l'image se repose plus bas.
    models_.SetWind(0.0F, 0.0F);
    minimap_preview_.Refresh(stage_->name,
                             {.terrain_uploads = terrain_.uploads(),
                              .model_uploads = models_.uploads(),
                              .cells_width = walk != nullptr ? walk->width() : 0,
                              .cells_height = walk != nullptr ? walk->height() : 0},
                             stage_->scene,
                             {.terrain = &terrain_, .models = &models_, .water = &water_});
  }

  // LE MONDE, DANS SA CIBLE À LUI quand la page « Graphics » en demande une —
  // MSAA, échelle de rendu, post-traitement, flou de rotation, occlusion ambiante ; droit dans
  // la fenêtre sinon.
  const GraphicsOptions& graphics = settings_->options().graphics();
  const ro::render::PostFxSettings post_fx = graphics.post_fx();
  const ro::render::DrawableSize surface = gl_->drawable_size();
  models_.SetWind(graphics.foliage_wind(), ro::render::FoliageWindSeconds(now_ms));
  if (!scene_post_.Begin(surface.width, surface.height, graphics.scene_target(),
                         graphics.scene_passes_wanted() || pieces_.weather->active() ||
                             spin_blur_frame_.active())) {
    gl_->BindForDisplay();
  }
  // 🔴 ET REPEINT DANS LA FENÊTRE À CHAQUE SORTIE, erreur comprise : ce qui se
  // peint ensuite — nombres, noms, jauges, interface — va droit à l'écran, et
  // tomberait sinon dans une cible que personne ne montre.
  const auto present_scene = [this, &post_fx, &graphics, now_ms]() {
    gl_->BindForDisplay();
    scene_post_.Present(post_fx, now_ms, spin_blur_frame_, graphics.scene_finish());
  };
  // LA COUCHE AU-DESSUS DU MONDE s'ouvre ici, avant toute sortie anticipée :
  // son HUD de l'image précédente ne doit pas survivre à une image sans lui.
  pieces_.over_world->Prepare({.effects = &effect_renderer_,
                               .overlay = &*pieces_.overlay,
                               .nodes = effect_nodes_.has_value() ? &*effect_nodes_ : nullptr,
                               .camera = &camera_,
                               .scene_width = static_cast<float>(size_.width),
                               .scene_height = static_cast<float>(size_.height),
                               .hud_width = static_cast<float>(shell_.width()),
                               .hud_height = static_cast<float>(shell_.height())});
  // La musique suit la carte. Le contrôle est fait à chaque image et ne coûte
  // qu'une comparaison de chaînes : c'est le seul endroit où l'on sait à coup
  // sûr sur quelle carte on se trouve.
  //
  // Muette, la musique ne se cherche même pas : le fichier vit hors de
  // l'archive, et le lire pour ne rien en faire coûterait un accès disque à
  // chaque changement de carte.
  if (audio_.music_audible()) {
    music_.Follow(audio_, stage_->name);
  }
  // LE LECTEUR DE MUSIQUE, même muet : un choix fait son coupé se retient.
  pieces_.music_player->Advance(windows_.music_player, music_, audio_, stage_->name);

  // LE SOL UNI, quand l'établi ou GreyWorld le demandent : voir `FlatGroundOf`.
  const ro::render::GreyWorldLook& grey_world = settings_->options().pages().grey_world->look();
  ro::render::TerrainStages stages =
      TerrainStagesOf(graphics, ro::render::GreyWorldHidesLightmap(grey_world));
  stages.flat_color =
      FlatGroundOf(windows_.staff_tools->look.flat_ground, Rights().staff_tools, grey_world);
  // LE BROUILLARD, pour tout ce que le client peint dessous — voir `SceneFog`.
  const bool fog_shown = graphics.fog();
  const ro::render::SceneFog fog = FogOf(*stage_, fog_shown);
  // LES MODÈLES ANIMÉS partent de l'image zéro à la première image de la carte,
  // comme chez le natif qui les pose à leur chargement. Posés AVANT l'ombre du
  // soleil, qui les peint dans la même pose que l'image.
  if (!model_clock_.started()) {
    model_clock_.Start(stage_->scene.models, now_ms);
  }
  model_clock_.Advance(stage_->scene.models, now_ms, ModelClockBlendOf(graphics));
  const bool models_shown = !ro::render::GreyWorldHidesModels(grey_world);
  const bool water_shown = !ro::render::GreyWorldHidesWater(grey_world);
  SetWaterLook(graphics, water_);
  // Les unités posées au sol : ce sont des modèles, et elles ne se téléversent
  // que lorsque l'ensemble posé a bougé. Leur horloge à elles les tient figées
  // jusqu'à ce qu'elles se déclenchent. Elles se PEIGNENT plus bas, sur le
  // cadre de la case. ⚠ AVANT LA COMPOSITION, qui relit leurs emprises.
  if (const std::vector<ro::render::ModelInstances>* placed =
          ground_units_->Changed((*stage_), world_);
      placed != nullptr) {
    if (auto uploaded = ground_unit_models_.Upload(*placed); !uploaded) {
      present_scene();
      return std::unexpected(uploaded.error());
    }
  }
  // LES ACTEURS SE COMPOSENT AVANT TOUTE PEINTURE : leur silhouette entre dans
  // l'ombre du soleil, que le sol lit.
  const bool sun_asked = SunShadowsAsked(stages);
  ComposeActors(now_ms, pick_tuning, sun_asked);
  // LA LUMIÈRE DE LA CARTE SOUS LES CHARRETTES ET LES FAUCONS : la même que sous
  // les corps, sans l'ombre cuite quand celle du soleil la remplace.
  const ro::render::GroundLight* actor_ground = !graphics.lightmaps() ? nullptr
                                                : sun_asked           ? &stage_->ground_laid_light
                                                                      : &stage_->ground_light;
  // LES CHARRETTES AVANCENT ICI : leur silhouette entre dans l'ombre du soleil.
  std::span<const ro::render::DrawnActor> carts;
  if (link_.is_open() && pieces_.wardrobe->has_value()) {
    carts = pieces_.carts->Update(
        CartFrame{&world_, &planner_, &*stage_, vfs_, camera_.yaw_degrees, now_ms,
                  graphics.summon_translucent(), actor_ground, graphics.cold_light(), !sun_asked,
                  graphics.frame_interpolation(), &**pieces_.wardrobe, &styles_});
  }
  // LES FAUCONS AUSSI. Ils se peignent plus bas, après les corps.
  std::span<const ro::render::DrawnActor> falcons;
  if (link_.is_open()) {
    falcons = pieces_.falcons->Update(
        FalconFrame{&world_, &planner_, &*stage_, vfs_, camera_.yaw_degrees, now_ms,
                    graphics.summon_translucent(), actor_ground, graphics.cold_light(),
                    graphics.frame_interpolation(),
                    pieces_.wardrobe->has_value() ? &**pieces_.wardrobe : nullptr, &styles_});
  }
  // LES SPRITES DE DÉCOR du document d'édition : peints avec les corps, ombrés
  // comme eux, et portant ombre comme une charrette.
  pieces_.map_sprites->Update(MapSpriteFrame{
      &map_edits_.Document(stage_->name),
      pieces_.wardrobe->has_value() ? &**pieces_.wardrobe : nullptr, &stage_->scene.gnd,
      camera_.yaw_degrees, now_ms, actor_ground, graphics.cold_light(), !sun_asked});
  // LES COMPAGNONS QUI PORTENT OMBRE, réunis en un lot, les projectiles en vol compris.
  const ProjectileCasters& projectiles = effect_nodes_->projectile_casters();
  const std::vector<ro::render::DrawnActor> companions =
      JoinedCasterLots({carts, falcons, pieces_.map_sprites->all(), projectiles.silhouettes()});
  // LE CIEL DE L'IMAGE : la lumière de la carte, à l'heure que l'établi impose.
  const ro::render::SkyLight sky = SkyOfFrame(now_ms);
  // La nuit de cette image décide des effets « nuit seulement » de la suivante.
  effect_night_ = ro::render::NightStrength(sky.light, MapClosedToSky());
  effect_hour_ = sky.hour;
  const ro::render::SunShadowView sun =
      DrawSunShadowIfAsked(sun_asked, models_shown, companions, sky);
  if (sun.map != nullptr) {
    stages.shadowmap = false;
  }
  // LES LUMIÈRES PONCTUELLES : celles du document d'édition (docs/adr/0119) et
  // des modèles (0126), puis celles des effets et des acteurs (0120). Leurs
  // ombres se peignent ici, avant la passe de couleur (docs/adr/0123).
  const std::span<const ro::render::PointLight> carried = actor_lights_.Gather(
      scene_actors_.light_bearers,
      pieces_.wardrobe->has_value() ? &(*pieces_.wardrobe)->catalog().tables : nullptr,
      graphics.effect_lights(), static_cast<double>(now_ms));
  ro::render::PointLightSet points = DrawPointShadowsIfAsked(
      ro::render::WithActorLights(
          ro::render::WithEffectLights(
              ro::render::MapPointLights(
                  ro::render::SceneLights(map_edits_.Document(stage_->name),
                                          map_edits_.Document(ro::mapedit::kModelLightsDocument),
                                          stage_->scene),
                  ro::render::MapEffectFrame{stage_->scene.gnd.width(), stage_->scene.gnd.height()},
                  sky.light, MapClosedToSky(), camera_.look_at, static_cast<double>(now_ms),
                  sky.hour),
              effect_lights_, camera_.look_at),
          carried, camera_.look_at),
      models_shown, companions);
  // LA LAVE N'ÉCLAIRE QUE PEINTE : une nappe cachée ne rougit rien.
  points.lava = water_shown ? water_.LavaLightAt(now_ms) : ro::render::LavaLight();
  terrain_.Draw(camera_, sky.light, aspect_ratio_, ClearColorOf(*stage_, background_, fog_shown),
                stages, fog, sun, points);
  models_.SetTextureFilter(graphics.decor_filter());
  ground_unit_models_.SetTextureFilter(graphics.decor_filter());
  sprites_.SetSmoothing(graphics.sprite_smoothing());
  models_.SetSmoothing(graphics.decor_smoothing());
  ground_unit_models_.SetSmoothing(graphics.decor_smoothing());
  // LES FACES À TEXTURE MÊLÉE attendent la passe translucide, plus bas.
  if (models_shown) {
    models_.Draw(camera_, sky.light, aspect_ratio_, ro::render::ModelStages{.blended_apart = true},
                 &model_clock_, fog, pieces_.decor_veil->opacities(), sun, points);
  }
  // LES CREUX DU SOL ET DES MODÈLES, avant tout ce qui se peint par-dessus.
  ambient_occlusion_.Apply(camera_.ProjectionMatrix(aspect_ratio_), graphics.ambient_occlusion());
  pieces_.weather->NoticeMarks(world_, planner_, *stage_, scene_actors_.drawn, scene_actors_.ids,
                               graphics.snow(), now_ms);
  pieces_.weather->CoverSurfaces(camera_, aspect_ratio_, *stage_, terrain_,
                                 models_shown ? &models_ : nullptr, &model_clock_,
                                 sky.light.tint * sky.light.daylight, points, now_ms);

  // LA CASE QUE LE CADRE MARQUE : figée sous l'emprise d'une unité au sol.
  const bool over_unit =
      !interface_->gate().mouse_to_ui &&
      PickGroundUnit(camera_, aspect_ratio_, ground_units_->picks(), mouse_.x, mouse_.y,
                     pick_tuning.ground_floor_pixels, static_cast<float>(shell_.width()),
                     static_cast<float>(shell_.height()))
          .has_value();
  const std::optional<ro::sim::CellPosition> marked_cell =
      CellCursorOf(hovered_cell, over_unit, cell_cursor_);
  // CE QUI SE PEINT SUR LE SOL, dans l'ordre de `kGroundPaintOrder`. L'eau n'en
  // est pas : elle passe après les corps, qu'elle plonge — voir plus bas.
  for (const GroundPaint pass : kGroundPaintOrder) {
    switch (pass) {
      case GroundPaint::kGreyWorld:
        pieces_.effect_ground->Draw(
            camera_,
            pieces_.grey_world->Cells(*vfs_, grey_world, *stage_, world_, planner_, now_ms),
            aspect_ratio_, fog);
        break;
      case GroundPaint::kGraffiti:
        if (graffiti_.has_value()) {
          const auto scribbles = graffiti_->Compose(
              world_, *stage_, guild_emblems_.has_value() ? &guild_emblems_->plates() : nullptr,
              now_ms);
          pieces_.effect_ground->Draw(camera_, scribbles, aspect_ratio_, fog);
        }
        break;
      case GroundPaint::kSkillAreas:
        // LA ZONE DES SORTS EN COURS D'INCANTATION, à la même couche que le
        // curseur au sol et pour la même raison : elle marque le TERRAIN, et qui
        // se tient dessus doit la couvrir. ⚠ AVANT le curseur, pour qu'une case
        // désignée reste lisible par-dessus une zone.
        if (skill_areas_.has_value()) {
          pieces_.effect_ground->Draw(
              camera_,
              skill_areas_->Areas(settings_->options().skill_area(), world_,
                                  pieces_.skill_tree->has_value() ? &**pieces_.skill_tree : nullptr,
                                  *stage_, now_ms, grimoire_.armed(), hovered_cell),
              aspect_ratio_, fog);
        }
        break;
      case GroundPaint::kCompanionZones:
        pieces_.effect_ground->Draw(camera_, pieces_.companion_zones->lots(), aspect_ratio_, fog);
        break;
      case GroundPaint::kNaviTrail:
        // Par le renderer des lots : chaque direction de flèche apporte son image.
        if (stage_->gat.has_value() && navi_.guide.active() && navi_.prefs.ground_trail) {
          const std::span<const ro::render::DrawnGroundQuads> trail =
              navi_.trail_view.Compose(*vfs_, stage_->scene.gnd, *stage_->gat,
                                       navi_.guide.path_cells(), navi_.prefs.trail_icon, now_ms);
          if (!trail.empty()) pieces_.effect_ground->Draw(camera_, trail, aspect_ratio_, fog);
        }
        break;
      case GroundPaint::kCellCursor:
        // Le cadre sur la case désignée : il couvre le sol, et ce qui se tient
        // dessus le couvre à son tour — la planche d'un piège comme un
        // personnage. ⚠ PAS SUR UNE CASE QUE LA GRILLE DE MARCHE REFUSE : le
        // cadre promet un pas, et le curseur y montre déjà l'interdiction.
        if (stage_->gat.has_value() && marked_cell.has_value() && pieces_.ground_cursor->ready() &&
            GroundHoverOn(*stage_, marked_cell) != GroundHover::kRefused) {
          if (const std::optional<ro::render::GroundQuad> marked = ro::render::ComposeGroundCursor(
                  stage_->scene.gnd, *stage_->gat, static_cast<std::int32_t>(marked_cell->x),
                  static_cast<std::int32_t>(marked_cell->y));
              marked.has_value()) {
            pieces_.ground_cursor->Draw(camera_, std::span(&*marked, 1), aspect_ratio_, fog);
          }
        }
        break;
      case GroundPaint::kGroundUnits: {
        // LEUR LUMIÈRE EST FIXE, MAIS LA NUIT LES TEINTE : ce sont des modèles
        // comme le décor.
        ro::render::SceneLight unit_light = ro::render::kGroundUnitModelLight;
        unit_light.tint = sky.light.tint;
        unit_light.daylight = sky.light.daylight;
        ground_unit_models_.Draw(camera_, unit_light, aspect_ratio_, ro::render::ModelStages(),
                                 &ground_units_->Advance(world_, now_ms), fog, nullptr,
                                 ro::render::SunShadowView(), points);
        break;
      }
    }
  }

  // SANS GARDE-ROBE — les tables du client ne se lisent pas —, rien à animer.
  // 🔴 MAIS LE CURSEUR SE COMPOSE QUAND MÊME : `LoadCursor` cache celui du système,
  // et l'écran resterait sinon SANS AUCUN pointeur.
  if (!pieces_.wardrobe->has_value()) {
    if (water_shown) {
      water_.Draw(camera_, aspect_ratio_, now_ms, fog, sky.light.tint * sky.light.daylight);
    }
    DrawMapEffects();
    if (models_shown) {
      pieces_.decor_veil->Draw(models_, camera_, *stage_, sky.light, aspect_ratio_, &model_clock_,
                               fog, points);
    }
    present_scene();
    ComposeCursor(nullptr, hovered_cell, now_ms);
    return {};
  }

  // APRÈS le terrain et le décor, que le mélange alpha doit trouver peints.
  ghosts_.Drawn(now_ms, scene_actors_.behind);
  // ⚠ SEULS LES CORPS ÉCRIVENT LEUR PROFONDEUR : un halo découperait son porteur.
  using Silhouette = ro::render::SpriteRenderer::BodySilhouette;
  using DepthWrite = ro::render::SpriteRenderer::DepthWrite;
  // `shaded` : ce qui se tient au sol prend l'ombre du soleil et l'heure du ciel — ⚠ pas
  // la nuit du serveur.
  const glm::vec3 body_daylight =
      (sky.body_shown ? sky.light.daylight : glm::vec3(1.0F)) * pieces_.weather->sky_tint();
  const ro::render::EffectLighting effect_lighting{
      .light = sky.light, .sun = sun, .points = &points};
  const auto paint = [this, &fog, &sun, &body_daylight, &points](
                         std::span<const ro::render::DrawnActor> actors_to_draw,
                         ro::render::SpriteRenderer::DepthWrite depth,
                         ro::render::SpriteRenderer::BodySilhouette silhouette =
                             ro::render::SpriteRenderer::BodySilhouette::kIgnored,
                         bool shaded = false) {
    if (!actors_to_draw.empty()) {
      sprites_.Draw(
          camera_, actors_to_draw, aspect_ratio_, ro::render::SpriteRenderer::Blending::kOver,
          depth, ro::render::SpriteRenderer::DepthTest::kOn, fog,
          ro::render::SpriteRenderer::DrawOrder::kFarthestFirst, silhouette,
          shaded ? sun : ro::render::SunShadowView(), shaded ? body_daylight : glm::vec3(1.0F),
          shaded ? points : ro::render::PointLightSet());
    }
  };
  const MirroredActors mirrored{scene_actors_.drawn, scene_actors_.behind, scene_actors_.front,
                                falcons};
  // LES FLAQUES, avant les corps qui s'y tiennent et s'y mirent.
  if (graphics.puddles()) {
    const auto paint_lot = [&paint](std::span<const ro::render::DrawnActor> lot, bool shaded) {
      paint(lot, shaded ? DepthWrite::kOn : DepthWrite::kOff, Silhouette::kIgnored, shaded);
    };
    pieces_.weather->DrawPuddles(
        camera_, aspect_ratio_, *stage_, sky.light.tint * sky.light.daylight, now_ms,
        {.bodies = MirrorInPuddles(
             sprites_, camera_, mirrored, carts, pieces_.map_sprites->opaque(), paint_lot,
             MirrorEffects(*effects_, *effect_nodes_, effect_renderer_, sprites_, {}, camera_,
                           aspect_ratio_, fog, effect_lighting)),
         .decor = [&](float level) {
           ro::render::TerrainStages ground = stages;
           ground.mirror_level = level;
           terrain_.Draw(camera_, sky.light, aspect_ratio_, {}, ground, fog, sun, points);
           if (models_shown) {
             models_.Draw(camera_, sky.light, aspect_ratio_, {.mirror_level = level}, &model_clock_,
                          fog, pieces_.decor_veil->opacities(), sun, points);
           }
         }});
  }
  // LES EFFETS QUI PASSENT DERRIÈRE LES CORPS : le pilier d'un butin rare recouvrirait
  // sinon le butin qu'il signale. ⚠ CE LOT EST CELUI DE L'IMAGE PRÉCÉDENTE :
  // `DrawEffectLayers` le remplit plus bas.
  if (effects_.has_value()) {
    if (const std::span<const ro::render::DrawnEffect> behind_actors =
            effects_->DrawnBehindActors();
        !behind_actors.empty()) {
      effect_renderer_.Draw(camera_, behind_actors, aspect_ratio_);
    }
    // Et les sprites de la même file : l'ombre d'un costume.
    PaintClassSpritesBehindActors(*effects_, sprites_, camera_, aspect_ratio_, fog,
                                  effect_lighting);
  }
  // LES MODÈLES AVANT LES SPRITES : un sprite qui passe derrière doit s'y couper.
  if (link_.is_open() && pieces_.actor_models->has_value() &&
      pieces_.actor_model_renderer->has_value()) {
    (*pieces_.actor_model_renderer)
        ->Draw(camera_, (*pieces_.actor_models)->drawn(), aspect_ratio_, fog, sun,
               sky.light.daylight, points);
  }
  // LES CORPS ET LEURS OMBRES laissent leur silhouette à l'eau et aux halos.
  paint(scene_actors_.drawn, ro::render::SpriteRenderer::DepthWrite::kOn, Silhouette::kLeft,
        /*shaded=*/true);
  // LES CHARRETTES : translucide, une charrette n'écrit pas sa profondeur.
  paint(carts,
        settings_->options().graphics().summon_translucent()
            ? ro::render::SpriteRenderer::DepthWrite::kOff
            : ro::render::SpriteRenderer::DepthWrite::kOn,
        Silhouette::kLeft, /*shaded=*/true);
  paint(pieces_.map_sprites->opaque(), ro::render::SpriteRenderer::DepthWrite::kOn,
        Silhouette::kLeft, /*shaded=*/true);
  paint(pieces_.map_sprites->translucent(), ro::render::SpriteRenderer::DepthWrite::kOff,
        Silhouette::kLeft, /*shaded=*/true);
  // SANS SOLEIL, LES PROJECTILES EN VOL PORTENT L'OMBRE RONDE DES CORPS, que l'eau couvre aussi.
  paint(projectiles.GroundShadows(sun_asked), ro::render::SpriteRenderer::DepthWrite::kOff,
        Silhouette::kIgnored, /*shaded=*/true);
  // 🔴 LA NAPPE D'EAU APRÈS LES CORPS, LEURS OMBRES ET LES CHARRETTES : éprouvée contre
  // la profondeur qu'ils ont écrite, elle recouvre ce qui est SOUS sa surface — les pieds
  // de qui patauge, son ombre, la part noyée des pointes. Puis cheminées, dessus.
  effect_renderer_.DrawUnderWater(camera_, effect_nodes_->WorldQuads(), aspect_ratio_, fog,
                                  effect_lighting);
  if (water_shown) {
    if (graphics.water_ripples()) {
      water_ripples_.Update(scene_actors_.drawn, stage_->scene.shore_foam.depth_map, now_ms);
    } else {
      water_ripples_.Clear();
    }
    water_.Draw(camera_, aspect_ratio_, now_ms, fog, sky.light.tint * sky.light.daylight,
                water_ripples_.Gathered(now_ms),
                MirrorEffects(*effects_, *effect_nodes_, effect_renderer_, sprites_, mirrored,
                              camera_, aspect_ratio_, fog, effect_lighting));
  }
  DrawMapEffects();
  // LES HALOS ET LES RÉMANENCES, sur l'eau mais DERRIÈRE tout corps, dont ils évitent la
  // silhouette. Les voiles viennent plus bas : peints avant leur porteur, il les masquerait.
  paint(scene_actors_.behind, ro::render::SpriteRenderer::DepthWrite::kOff, Silhouette::kAvoided);
  // LA GLACE DES GELÉS, après les corps qu'elle enferme : éprouvée en
  // profondeur, un mur la cache comme il cache le gelé.
  if (link_.is_open()) {
    paint(DrawnFrozenIce(pieces_, now_ms, scene_actors_.drawn, scene_actors_.ids, world_,
                         settings_->options().graphics().summon_translucent()),
          ro::render::SpriteRenderer::DepthWrite::kOff);
    // ET LA MARQUE DES MAUDITS, devant ou derrière le corps selon sa face.
    paint(DrawnCurseMarks(pieces_, now_ms, camera_.yaw_degrees, scene_actors_.drawn,
                          scene_actors_.ids, world_,
                          settings_->options().graphics().summon_translucent()),
          ro::render::SpriteRenderer::DepthWrite::kOff);
  }
  paint(scene_actors_.front, ro::render::SpriteRenderer::DepthWrite::kOff);
  // LES FAUCONS APRÈS LES CORPS : translucide, un oiseau en serait découpé.
  paint(falcons, ro::render::SpriteRenderer::DepthWrite::kOff, Silhouette::kIgnored,
        /*shaded=*/true);
  // LA FLÈCHE DE LA CIBLE, un nœud de la scène comme les acteurs qu'elle surmonte.
  DrawSelectionMarker(now_ms);

  // Ce que les acteurs FONT ENTENDRE, après la composition qui les montre.
  const ro::render::SpriteCatalog* tables =
      pieces_.wardrobe->has_value() ? &(*pieces_.wardrobe)->catalog() : nullptr;
  // ⚠ LA SCÈNE SONORE SE CONSTRUIT MÊME EN SILENCE : les effets la lisent aussi, plus bas.
  // Seule l'ÉCOUTE se garde — chercher puis décoder ce qu'on n'entendra pas est du travail pur.
  const SoundStage scene{&audio_,
                         tables,
                         &camera_,
                         &*stage_,
                         &world_,
                         &planner_,
                         now_ms,
                         pieces_.wardrobe->has_value() ? &**pieces_.wardrobe : nullptr,
                         effects_.has_value() ? &*effects_ : nullptr,
                         settings_->options().pages().sprite_sounds->mutes(),
                         &scene_actors_.head_shifts,
                         &scene_actors_.hover_pixels,
                         ProjectileLooksOf(settings_->options().graphics()),
                         settings_->options().graphics().frame_interpolation()};
  if (audio_.sound_audible()) {
    actor_sounds_->Hear(scene, scene_actors_.drawn, scene_actors_.ids);
    actor_sounds_->HearMapAmbience(scene);
    pieces_.weather->Hear(audio_, now_ms);
  }

  RaiseMapSky(now_ms);

  // LES EFFETS DE LA CARTE, montés à la première image de chaque scène.
  AdvanceMapEffects(now_ms);

  // Les effets par-dessus les acteurs, qu'ils ÉCLAIRCISSENT. LA TEINTURE DES
  // EFFETS DE CHAPEAU avant la porte de dessin, qui la range sous chaque naissance.
  NoticeHatEffectDyes(*effects_, world_,
                      style_view_.has_value() ? style_view_->HatEffectPreviews()
                                              : std::span<const WornHatEffectDye>{});
  effects_->NoticeDrawGate(world_, &party_);
  DrawEffectLayers(*effects_, *effect_nodes_, *actor_sounds_, footprints_, drops_, scene, sprites_,
                   effect_renderer_, pieces_.effect_ground, aspect_ratio_,
                   static_cast<float>(size_.width), static_cast<float>(size_.height), fog,
                   effect_lighting);
  // LES LUMIÈRES DES SORTS QUI VIENNENT DE SE PEINDRE, pour l'image suivante.
  effect_lights_.clear();
  if (settings_->options().graphics().effect_lights()) {
    GatherEffectLights(*effects_, *effect_nodes_, camera_, effect_glows_, effect_sprite_glows_,
                       effect_lights_);
  }
  if (const std::optional<std::uint32_t> quake = effects_->TakeScreenQuake()) {
    aim_.shake.Request(*quake);
  }
  SettleActorEffects(world_, effects_->TakeActorEffects());
  ShadeVoid(sky);
  pieces_.weather->DrawFalling(camera_, aspect_ratio_, *stage_, sky.light.tint * sky.light.daylight,
                               points, now_ms);
  // LE DÉCOR VOILÉ DEVANT LE JOUEUR, et les faces mêlées du décor, sur tout ce
  // qui est peint derrière.
  if (models_shown) {
    pieces_.decor_veil->Draw(models_, camera_, *stage_, sky.light, aspect_ratio_, &model_clock_,
                             fog, points);
  }

  // LA FIN DU MONDE PEINT : terrain, décor, personnages, effets. Ce qui suit se
  // pose PAR-DESSUS, hors du post-traitement, sans épreuve de profondeur.
  present_scene();

  // LES BULLES DU SOMMEIL, LES POINTS DU SILENCE, LES ÉTOILES DE L'ÉTOURDI, LES
  // MARQUES DE QUÊTE ET LE MARQUEUR DE CIBLE DES COMPAGNONS, en avant de toute
  // la scène.
  for (const std::span<const ro::render::DrawnActor> held :
       DrawnHeldChildSprites(pieces_, now_ms, scene_actors_.drawn, scene_actors_.ids, world_,
                             settings_->options().graphics().summon_translucent())) {
    sprites_.Draw(camera_, held, aspect_ratio_, ro::render::SpriteRenderer::Blending::kOver,
                  ro::render::SpriteRenderer::DepthWrite::kOff,
                  ro::render::SpriteRenderer::DepthTest::kOff);
  }
  // Les bulles au-dessus des têtes, avant les nombres, et SANS ÉPREUVE DE
  // PROFONDEUR comme eux : la silhouette de l'acteur les découperait.
  if (pieces_.emotions->has_value() && link_.is_open() && !scene_actors_.drawn.empty()) {
    const std::span<const ro::render::DrawnActor> bubbles =
        (*pieces_.emotions)->Drawn(now_ms, scene_actors_.drawn, scene_actors_.ids, world_);
    if (!bubbles.empty()) {
      sprites_.Draw(camera_, bubbles, aspect_ratio_, ro::render::SpriteRenderer::Blending::kOver,
                    ro::render::SpriteRenderer::DepthWrite::kOff,
                    ro::render::SpriteRenderer::DepthTest::kOff);
    }
  }
  // Les nombres par-dessus les acteurs : ils vivent au-dessus d'eux.
  //
  // ⚠ ET SANS ÉPREUVE DE PROFONDEUR, PUISQUE L'ACTEUR ÉCRIT LA SIENNE. Un
  // nombre se pose à l'aplomb de sa victime, donc à SA profondeur : le test le
  // rejetterait partout où la silhouette est écrite, et l'on lirait « 11 » et
  // « 10 » de part et d'autre du personnage, les chiffres du milieu mangés. Ce
  // nombre n'est pas un objet de la scène mais ce qu'elle DIT, et rien de la
  // scène ne doit le cacher.
  if (pieces_.numbers->has_value() && link_.is_open()) {
    const std::span<const ro::render::DrawnActor> shown =
        (*pieces_.numbers)
            ->Drawn(now_ms, (*stage_), world_, planner_, settings_->options().damage_look(),
                    NumberScreen{&camera_, aspect_ratio_, static_cast<float>(shell_.width()),
                                 static_cast<float>(shell_.height())});
    // ⚠ TELS QUE DONNÉS, dans l'ordre de naissance : le dernier sorti par-dessus
    // les autres, quelle que soit la distance où sa dérive les a portés. Voir
    // `HitPopups::Drawn`.
    if (!shown.empty()) {
      sprites_.Draw(camera_, shown, aspect_ratio_, ro::render::SpriteRenderer::Blending::kOver,
                    ro::render::SpriteRenderer::DepthWrite::kOff,
                    ro::render::SpriteRenderer::DepthTest::kOff, ro::render::SceneFog(),
                    ro::render::SpriteRenderer::DrawOrder::kAsGiven);
    }
  }

  // Tant que le bouton reste enfoncé, la marche se refait vers la case que la
  // souris désigne MAINTENANT : c'est ce qui rend le déplacement continu.
  //
  // ⚠ LE DÉLAI EST CE QUI SÉPARE UN CLIC D'UN MAINTIEN, et il n'est pas là pour
  // ménager le serveur. La caméra suit le personnage : une souris immobile
  // désigne une case qui S'ÉLOIGNE avec lui, et refaire la demande à chaque
  // image ferait courir le personnage après elle. Voir kWalkRepeatMs.
  //
  // ⚠ ET LE DEMI-TOUR SE REFAIT AUSSI, à sa cadence à lui. Il n'avance que d'un
  // huitième par demande : sans cette reprise, tenir le bouton ne servirait à
  // rien et chaque huitième coûterait un clic. Le natif rejoue le sien au même
  // endroit, cent millisecondes après le dernier envoi chez le joueur — c'est
  // l'HORLOGE qui déclenche, la case n'étant que ce qu'il relit en passant.
  //
  // ⚠ NI SOUS UNE SOURIS FIGÉE, NI CTRL TENU : la reprise rejuge les deux à
  // chaque fois, comme le clic — voir `WorldTakesClicks` et `GroundClickMoves`.
  if (link_.is_open() && hovered_cell.has_value() && !over_unit &&
      WorldTakesClicks(MouseRouteOf(world_, grimoire_, world_mouse_.engagement, now_ms)) &&
      GroundClickMoves((SDL_GetModState() & SDL_KMOD_CTRL) != 0)) {
    // ⚠ STRICTEMENT PLUS que le délai, comme le plancher de la marche : à
    // égalité, la reprise partirait pour tomber aussitôt sur lui, et la
    // suivante attendrait un délai de plus.
    //
    // Et la reprise ne vise jamais la case où l'on se tient : voir `StandsOn`.
    if (world_mouse_.held_click == HeldClick::kWalk &&
        now_ms - world_mouse_.held_since_ms > kWalkRepeatMs && !StandsOn(world_, *hovered_cell)) {
      RequestGroundWalk(link_, world_, grimoire_.approach_clock(), &world_mouse_.deferred_walk,
                        scene_actors_.player_gesture, *hovered_cell, now_ms);
      // Chaque reprise est une marche demandée : elle fait retomber l'engagement.
      EndDeed(world_mouse_.engagement);
      world_mouse_.held_since_ms = now_ms;
    } else if (world_mouse_.held_click == HeldClick::kTurn &&
               now_ms - world_mouse_.held_since_ms >= kTurnRepeatMs) {
      // La scène de clic, refaite : le demi-tour lit le chemin et la case sous
      // la souris exactement comme à l'appui. ⚠ MAJ N'Y EST PLUS CONSULTÉE —
      // c'est l'appui qui a tranché, voir HeldClick.
      static_cast<void>(TurnTowardCell({.link = &link_,
                                        .world = &world_,
                                        .stage = &*stage_,
                                        .camera = &camera_,
                                        .planner = &planner_,
                                        .now_ms = now_ms},
                                       *hovered_cell));
      world_mouse_.held_since_ms = now_ms;
    }
  }

  // TOUT CE QUI SE PEINT EN COORDONNÉES D'ÉCRAN, dans son ordre. Voir screen_overlays.h.
  const ScreenOverlays overlays{
      .pieces = &pieces_,
      .world = &world_,
      .party = &party_,
      .camera = &camera_,
      .actors = &scene_actors_,
      .book = &grimoire_,
      .bench = &effect_bench_,
      .armed_skill = settings_->options().armed_skill(),
      .pick_boxes_on_screen = windows_.staff_tools->look.picking.boxes_shown && Rights().staff_tools
                                  ? &*windows_.pick_boxes
                                  : nullptr,
      .bubbles = settings_->options().bubbles(),
      .bubbles_on_screen = &chat_bubbles_,
      .bubble_texts = &bubble_texts_,
      .item_icon = chat_tabs_.has_value() ? &chat_tabs_->rich().item_icon : nullptr,
      .setting_reach = SettingReachOf(pieces_),
      .quest_book = pieces_.quests->link_book(),
      .entity_bars = settings_->options().entity_bars(),
      .entity_bars_on_screen = &entity_bars_,
      .signboards = settings_->options().pages().signboards->Style(
          settings_->options().shops().signboards_shown()),
      .options_open = windows_.options->open,
      .cast_bars_on_screen = &cast_bars_,
      .entity_names = settings_->options().entity_names(),
      .guild = &guild_book_,
      .emblems = guild_emblems_.has_value() ? &guild_emblems_->plates() : nullptr,
      .arena_status = &survivors_presence_->labels,
      .pvp_hud = settings_->options().pvp_hud(),
      .battleground = settings_->options().pages().battleground->settings(),
      // L'ADMINISTRATEUR comme le menu d'entité le reconnaît : le niveau de
      // groupe que le serveur nous annonce.
      .sees_concealed_enemies = Rights().staff_tools && world_.group_level() >= kAdminMinGroupLevel,
      .items = pieces_.wardrobe->has_value() ? &(*pieces_.wardrobe)->catalog().items : nullptr,
      .words = &*pieces_.item_words,
      .creators =
          item_description_.has_value() ? item_description_->creator_names() : CreatorNames(),
      .connected = link_.is_open(),
      .talkbox_speakers =
          ground_units_.has_value() ? ground_units_->speakers() : std::span<const GroundUnitPick>(),
      .game_hud = &pieces_.over_world->game_hud(),
      .voice = &*windows_.voice,
      .speaking_icon =
          static_cast<SpeakingIcon>(settings_->options().pages().voice->settings().speaking_icon)};
  // 🔴 ET LA VEILLE LES EFFACE AUSSI, pas seulement les fenêtres. Chez le client
  // d'origine, les étiquettes de nom et les bulles sortent du MÊME appel que
  // les fenêtres. Ici ce sont deux chemins, et n'en couper qu'un laisserait les
  // noms et les jauges flotter sur un décor qu'on a justement vidé.
  const bool ui_hidden = interface_hidden_ || afk_screen_.hiding_ui(settings_->options().afk());
  const HoveredActor designated =
      ui_hidden
          ? HoveredActor{}
          : DrawScreenOverlays(overlays, aspect_ratio_, mouse_, static_cast<float>(shell_.width()),
                               static_cast<float>(shell_.height()), now_ms);

  // « QUI EST-CE ? » — ET SEULEMENT DE CE QUE LA SOURIS DÉSIGNE.
  //
  // 🔴 LE SERVEUR NE POUSSE PAS LA CARTE D'UN JOUEUR À L'ENTRÉE EN VUE : il ne
  // l'envoie qu'aux instants où elle CHANGE, si bien qu'un joueur déjà posé
  // quand on arrive n'en enverra jamais. Sans cette demande, aucune guilde,
  // aucun groupe, aucun titre ne paraît jamais — et l'étiquette se réduit au
  // nom que l'apparition portait.
  //
  // ⚠ ET ELLE NE SE POSE QU'UNE FOIS PAR SURVOL : voir `NameCardAsker`, et
  // `ro/net/actor_name.h` pour ce que le serveur refuse de dire.
  if (link_.is_open()) {
    if (const std::uint32_t asked_id = name_card_asker_.AskedFor(designated.actor); asked_id != 0) {
      ReportRefusal(ro::net::RequestActorName(link_, asked_id));
    }
  }

  ComposeCursor(designated.actor, hovered_cell, now_ms);
  return {};
}

void Game::ComposeActors(std::uint32_t now_ms, const ro::ui::PickTuning& pick_tuning,
                         bool sun_shadows) {
  if (!pieces_.wardrobe->has_value()) {
    return;
  }
  const auto elapsed_ms = static_cast<float>(now_ms - static_cast<std::uint32_t>(start_ticks_));
  scene_actors_.Clear();
  scene_actors_.ground_units = ground_units_->picks();
  if (link_.is_open()) {
    // LA TEINTE QUI RESTE se relit avant la scène qui la montre.
    pieces_.ailment_tints->Observe(world_, now_ms);
    TimeComposedScene(settings_->options().graphics(), scene_actors_);
    SceneCensus census = ComposeScene(
        pieces_.wardrobe->has_value() ? &**pieces_.wardrobe : nullptr, world_, planner_, (*stage_),
        camera_.yaw_degrees, now_ms, elapsed_ms, &styles_, scene_actors_, ghosts_, drops_,
        pieces_.frozen_poses,
        ActorLightingOf(settings_->options().graphics(),
                        sun_shadows ? &stage_->ground_laid_light : &stage_->ground_light,
                        &*pieces_.ailment_tints));
    NoteShownStep(pieces_.glide_watch, world_, scene_actors_.player_shown);
    // LES ACTEURS EN MODÈLE rejoignent la scène APRÈS les sprites : ils n'y ont
    // qu'une emprise, et leurs triangles se peignent à part, plus bas.
    if (pieces_.actor_models->has_value() && pieces_.wardrobe->has_value()) {
      (*pieces_.actor_models)
          ->Compose(
              ActorModels::Frame{&(*pieces_.wardrobe)->catalog(), &**pieces_.wardrobe, &world_,
                                 &planner_, &*stage_, &camera_, &guild_book_,
                                 guild_emblems_.has_value() ? &guild_emblems_->plates() : nullptr,
                                 now_ms, settings_->options().graphics().frame_interpolation()},
              scene_actors_, census);
      if (effects_.has_value()) {
        for (const ro::render::ActorModelMeshEvent& event :
             (*pieces_.actor_models)->mesh_events()) {
          static_cast<void>(effects_->PlayById(event.effect_id, event.position, now_ms));
        }
      }
    }
    // ⚠ LE BALAYAGE VIENT APRÈS LA COMPOSITION, jamais pendant : oublier un style détruit
    // les tenues qui le portaient, et le parcours les lirait mortes, comme la scène
    // d'avant que la désignation à la souris relit jusqu'ici.
    styles_.Sweep(**pieces_.wardrobe, world_.styles());
    // LES TEXTURES DES PALETTES OUBLIÉES s'en vont avec elles, éditeur compris :
    // sans cela, chaque style changé resterait en mémoire vidéo jusqu'au
    // changement de carte.
    sprites_.ForgetPaletteSerials((*pieces_.wardrobe)->TakeRetiredPaletteSerials());
    ReportCensus(census, reported_census_);
    // LA MARCHE QU'UN GESTE RETENAIT part dès que la motion a changé, d'après ce
    // que cette image vient de composer : voir `DeferredWalk`.
    static_cast<void>(ReleaseDeferredWalk(link_, world_, grimoire_.approach_clock(),
                                          world_mouse_.deferred_walk, scene_actors_.player_gesture,
                                          now_ms));
    // ET L'ÉTAPE SUIVANTE D'UN CLIC LOINTAIN, quand la précédente s'achève.
    ContinueLongWalk(link_, world_, planner_, grimoire_.approach_clock(),
                     world_mouse_.deferred_walk, now_ms);
    ReportMissingSprites(pieces_.wardrobe->has_value() ? &**pieces_.wardrobe : nullptr,
                         reported_missing_);
    NoteScreenTargets();
  }

  ApplyPickTuning(pick_tuning, scene_actors_.drawn, scene_actors_.ids, world_);
  scene_actors_.ground_unit_floor_pixels = pick_tuning.ground_floor_pixels;
  // SOUS LE SOLEIL, UN CORPS N'A PLUS D'OMBRE RONDE : sa silhouette en porte
  // une. Celui qui n'a plus que son ombre la garde : le joueur dissimulé, et le
  // corps transparent d'un objectif de quête, que seule son ombre désigne.
  if (sun_shadows) {
    for (ro::render::DrawnActor& drawn : scene_actors_.drawn) {
      if (drawn.actor != nullptr && !ro::render::PaintsNothing(*drawn.actor)) {
        drawn.shadow = nullptr;
      }
    }
  }
}

}  // namespace moonclient
