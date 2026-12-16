#pragma once

#include <cstdint>
#include <future>
#include <optional>
#include <string>

#include <glm/glm.hpp>

#include "ro/audio/audio_engine.h"
#include "ro/render/camera.h"
#include "ro/render/model_renderer.h"
#include "ro/render/puddle_map.h"
#include "ro/render/puddle_pass.h"
#include "ro/render/rain_clock.h"
#include "ro/render/rain_renderer.h"
#include "ro/render/sky_cover_map.h"
#include "ro/render/terrain_renderer.h"
#include "ro/render/wet_surface_pass.h"
#include "ro/sim/world_fwd.h"

#include "world/map_stage.h"

namespace moonclient {

// LA PLUIE D'UNE CARTE : le temps que le serveur annonce, ce qui tombe, ce qui se
// mouille, et le bruit que cela fait.
//
// ⚠ UN PILOTE QUI REFUSE UNE PIÈCE laisse jouer sans pluie, sans la retenter.
class RainStage {
 public:
  // LE TEMPS DE CETTE IMAGE. `wanted` : le joueur veut la voir, et la carte est à
  // ciel ouvert. Une carte où il pleut déjà s'ouvre trempée.
  void Update(const ro::sim::World& world, const MapStage& stage, bool wanted,
              std::uint32_t now_ms);
  void Forget();

  // Il pleut, ou le sol est encore mouillé : la scène demande alors sa cible.
  [[nodiscard]] bool active() const noexcept { return !refused_ && clock_.active(); }
  // Ce que l'averse laisse de la lumière du jour.
  [[nodiscard]] glm::vec3 sky_tint() const { return ro::render::RainSkyTint(clock_.strength()); }

  // APRÈS LE SOL ET LE DÉCOR, avant les corps. `models` nul : un décor caché.
  void WetSurfaces(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                   const ro::render::TerrainRenderer& terrain,
                   const ro::render::ModelRenderer* models, const ro::render::ModelClock* clock,
                   const glm::vec3& sky_light);
  // APRÈS LES CORPS, qui s'y reflètent, et avant les effets.
  void DrawPuddles(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                   const glm::vec3& sky_light, std::uint32_t now_ms);
  // APRÈS LES CORPS ET LES EFFETS.
  void DrawDrops(const ro::render::Camera& camera, float aspect_ratio, const MapStage& stage,
                 const glm::vec3& sky_light, std::uint32_t now_ms);
  // Le bruit, relancé avant que le précédent ne s'achève.
  void Hear(ro::audio::AudioEngine& audio, std::uint32_t now_ms);

 private:
  // Les pièces du dessin, montées à la première averse.
  struct Pieces {
    ro::render::SkyCoverMap cover;
    ro::render::WetSurfacePass surfaces;
    ro::render::RainRenderer drops;
    ro::render::PuddlePass puddles;
  };
  [[nodiscard]] bool Mount();

  ro::render::RainClock clock_;
  std::optional<Pieces> pieces_;
  bool refused_ = false;
  // La carte en cours, et l'heure où elle s'est ouverte.
  std::string map_name_;
  std::uint32_t opened_ms_ = 0;
  std::optional<std::uint32_t> last_sound_ms_;
  // LES FLAQUES DE LA CARTE se calculent à sa première averse, hors du fil de
  // l'image : elles paraissent quand elles sont prêtes. ⚠ LE CALCUL NE REGARDE
  // QUE SA COPIE DU SOL : la carte peut partir sans lui.
  std::future<ro::render::PuddleMap> filling_;
  bool puddles_asked_ = false;
};

}  // namespace moonclient
