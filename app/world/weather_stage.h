#pragma once

#include <cstdint>
#include <future>
#include <optional>
#include <span>
#include <string>

#include <glm/glm.hpp>

#include "ro/audio/audio_engine.h"
#include "ro/formats/rsw.h"
#include "ro/net/world_update.h"
#include "ro/render/camera.h"
#include "ro/render/flame.h"
#include "ro/render/ground_mark_map.h"
#include "ro/render/ground_marks.h"
#include "ro/render/model_renderer.h"
#include "ro/render/point_lights.h"
#include "ro/render/puddle_map.h"
#include "ro/render/puddle_pass.h"
#include "ro/render/rain_clock.h"
#include "ro/render/rain_renderer.h"
#include "ro/render/sky_cover_map.h"
#include "ro/render/snow_clock.h"
#include "ro/render/snow_renderer.h"
#include "ro/render/snow_surface_pass.h"
#include "ro/render/terrain_renderer.h"
#include "ro/render/weather_fade.h"
#include "ro/render/wet_surface_pass.h"
#include "ro/sim/ground_memory.h"
#include "ro/sim/world_fwd.h"
#include "ro/vfs/vfs.h"

#include "world/ground_mark_sources.h"
#include "world/map_stage.h"

namespace moonclient {

// LE TEMPS D'UNE CARTE : ce que le serveur annonce, ce qui tombe, ce qui se mouille
// ou blanchit, et le bruit que cela fait. La neige vient aussi de la carte
// elle-même : il neige toujours à Lutie.
//
// ⚠ UN PILOTE QUI REFUSE UNE PIÈCE laisse jouer par temps sec, sans la retenter.
class WeatherStage {
 public:
  // CE QUE LE JOUEUR VEUT VOIR de ce temps ; rien sur une carte fermée au ciel.
  struct Wanted {
    bool rain = false;
    bool snow = false;
  };
  // LA TRACE DE CHAQUE CLASSE dans la neige : voir `ro/vfs/footprints.h`.
  void LoadFootprints(ro::vfs::Vfs& vfs);

  // LE TEMPS DE CETTE IMAGE. Une autre carte repart à neuf ; un téléport sur la même
  // garde sa neige, ses flaques et ses traces.
  void Update(const ro::sim::World& world, const MapStage& stage, Wanted wanted,
              std::uint32_t now_ms);

  // CE QUE LE SERVEUR DIT D'AVANT L'ARRIVÉE : l'âge du temps qu'il fait, et les traces.
  // `map_entry` est `World::map_entries` : une autre entrée sur carte les jette.
  [[nodiscard]] ro::net::FrameOutcome ApplyFrame(const ro::net::Frame& frame,
                                                 std::uint32_t map_entry, std::uint32_t now_ms);

  // Il tombe quelque chose, ou le sol en garde la trace : la scène demande alors sa
  // cible.
  [[nodiscard]] bool active() const noexcept {
    return !refused_ && (rain_.active() || snow_.active() || marks_.has_cold());
  }
  // Ce que ce ciel laisse de la lumière du jour.
  [[nodiscard]] glm::vec3 sky_tint() const {
    return ro::render::RainSkyTint(shown_.rain) * ro::render::SnowSkyTint(shown_.snowfall);
  }

  // CE QUI A MARQUÉ LE SOL depuis l'image précédente : les pas de `bodies`, les
  // sorts ; `ids` va avec eux. `wanted` : le joueur veut la neige qui tient ; un sort de froid en
  // pose même sans météo, et même à l'intérieur.
  void NoticeMarks(const ro::sim::World& world, ro::sim::WalkPlanner& planner,
                   const MapStage& stage, std::span<const ro::render::DrawnActor> bodies,
                   std::span<const std::uint32_t> ids, bool wanted, std::uint32_t now_ms);

  // LES FEUX DE L'IMAGE font fondre la neige autour d'eux : les torches de la carte, et
  // les flammes qu'un acteur ou un effet porte.
  void NoticeFires(std::span<const ro::formats::RswEffect> map_effects,
                   std::span<const ro::render::DrawnFlame> flames, const MapStage& stage,
                   std::uint32_t now_ms);

  // APRÈS LE SOL ET LE DÉCOR, avant les corps. `models` nul : un décor caché.
  // `sky_light` : ce que la carte ET l'heure laissent de la lumière, ici et plus bas ;
  // `points` : les lumières que le sol a reçues.
  void CoverSurfaces(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                     const ro::render::TerrainRenderer& terrain,
                     const ro::render::ModelRenderer* models, const ro::render::ModelClock* clock,
                     const glm::vec3& sky_light, const ro::render::PointLightSet& points,
                     std::uint32_t now_ms);
  // AVANT LES CORPS, qui se tiennent dessus ; `mirror` peint ceux qui s'y mirent.
  void DrawPuddles(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                   const glm::vec3& sky_light, std::uint32_t now_ms,
                   const ro::render::PuddleMirrorPaint& mirror);
  // APRÈS LES CORPS ET LES EFFETS : gouttes et flocons.
  void DrawFalling(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                   const glm::vec3& sky_light, const ro::render::PointLightSet& points,
                   std::uint32_t now_ms);
  // Le bruit, relancé avant que le précédent ne s'achève.
  void Hear(ro::audio::AudioEngine& audio, std::uint32_t now_ms);

 private:
  void Forget();
  // Les pièces du dessin, montées au premier mauvais temps.
  struct Pieces {
    ro::render::SkyCoverMap cover;
    ro::render::WetSurfacePass surfaces;
    ro::render::RainRenderer drops;
    ro::render::PuddlePass puddles;
    ro::render::SnowSurfacePass snow;
    ro::render::SnowRenderer flakes;
    ro::render::GroundMarkMap marks;
  };
  [[nodiscard]] bool Mount();
  // Le serveur a annoncé ce temps il y a peu, sans l'avoir encore confirmé.
  [[nodiscard]] bool Announced(std::uint32_t age_ms, std::uint32_t now_ms) const;

  ro::render::RainClock rain_;
  ro::render::SnowClock snow_;
  // Ce qui se montre des deux : le même temps, sauf pendant un fondu.
  ro::render::WeatherShown shown_;
  ro::render::WeatherFade fade_;
  ro::render::GroundMarks marks_;
  GroundMarkSources mark_sources_;
  // Ce que le serveur a dit et qui n'est pas encore posé, et l'entrée sur carte où il
  // l'a dit.
  ro::sim::GroundMemory told_;
  std::uint32_t told_entry_ = 0;
  // Quand le serveur a dit le temps, et ce qu'il a dit. ⚠ IL L'ANNONCE AVANT LE
  // CHARGEMENT et ne le confirme qu'après : entre les deux, il neige toujours.
  std::uint32_t weather_told_ms_ = 0;
  ro::sim::WeatherAges announced_;
  // Quand les flaques de la carte ont été prêtes : elles s'emplissent à partir de là.
  std::uint32_t puddles_ready_ms_ = 0;
  std::optional<Pieces> pieces_;
  bool refused_ = false;
  // La carte en cours.
  std::string map_name_;
  std::optional<std::uint32_t> last_sound_ms_;
  // LES FLAQUES DE LA CARTE se calculent à sa première averse, hors du fil de
  // l'image : elles paraissent quand elles sont prêtes. ⚠ LE CALCUL NE REGARDE
  // QUE SA COPIE DU SOL : la carte peut partir sans lui.
  std::future<ro::render::PuddleMap> filling_;
  bool puddles_asked_ = false;
};

}  // namespace moonclient
