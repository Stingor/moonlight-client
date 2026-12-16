#include "world/rain_stage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "ro/audio/rain_sound.h"
#include "ro/audio/sound_channel.h"
#include "ro/core/log.h"
#include "ro/sim/map_weather.h"
#include "ro/sim/world.h"

namespace moonclient {
namespace {

// Une pluie annoncée si peu après l'ouverture d'une carte y tombait déjà.
constexpr std::uint32_t kAlreadyRainingMs = 5000;

constexpr const char* kRainSoundName = "moonclient\\rain.wav";
// Sous cette force, le bruit se tait : l'averse s'achève.
constexpr float kFaintestHeard = 0.15F;
constexpr float kRainSoundGain = 0.55F;

// LA NAPPE la plus proche de ce que vise la caméra.
std::optional<float> WaterHeightOf(const MapStage& stage, float look_height) {
  const auto& zones = stage.scene.water.zones;
  if (zones.empty()) {
    return std::nullopt;
  }
  // L'axe vertical du fichier descend, celui du monde monte.
  const auto gap = [look_height](const ro::render::WaterZoneMesh& zone) {
    return std::abs(-zone.settings.level - look_height);
  };
  return -std::ranges::min_element(zones, {}, gap)->settings.level;
}

}  // namespace

void RainStage::Update(const ro::sim::World& world, const MapStage& stage, bool wanted,
                       std::uint32_t now_ms) {
  if (map_name_ != stage.name) {
    Forget();
    map_name_ = stage.name;
    opened_ms_ = now_ms;
  }
  const std::optional<std::uint32_t> since_ms = wanted ? ro::sim::RainSince(world) : std::nullopt;
  if (since_ms.has_value() && !clock_.active() && *since_ms < opened_ms_ + kAlreadyRainingMs) {
    clock_.SettleInRain(now_ms);
    return;
  }
  clock_.Advance(since_ms.has_value(), now_ms);
}

void RainStage::Forget() {
  clock_.Clear();
  map_name_.clear();
  last_sound_ms_.reset();
  puddles_asked_ = false;
  if (pieces_.has_value()) {
    pieces_->puddles.Upload(ro::render::PuddleMap());
  }
}

bool RainStage::Mount() {
  if (pieces_.has_value() || refused_) {
    return pieces_.has_value();
  }
  auto cover = ro::render::SkyCoverMap::Create();
  auto surfaces = ro::render::WetSurfacePass::Create();
  auto drops = ro::render::RainRenderer::Create();
  auto puddles = ro::render::PuddlePass::Create();
  if (!cover || !surfaces || !drops || !puddles) {
    refused_ = true;
    ro::core::LogWarning("graphismes : la pluie ne s'est pas montée — {}",
                         ro::core::Describe(!cover      ? cover.error()
                                            : !surfaces ? surfaces.error()
                                            : !drops    ? drops.error()
                                                        : puddles.error()));
    return false;
  }
  pieces_.emplace(
      Pieces{std::move(*cover), std::move(*surfaces), std::move(*drops), std::move(*puddles)});
  return true;
}

void RainStage::WetSurfaces(const ro::render::Camera& camera, float aspect_ratio,
                            const MapStage& stage, const ro::render::TerrainRenderer& terrain,
                            const ro::render::ModelRenderer* models,
                            const ro::render::ModelClock* clock, const glm::vec3& sky_light) {
  if (!clock_.active() || !Mount()) {
    return;
  }
  pieces_->cover.Refresh(terrain, stage.scene.terrain, models, clock, camera.look_at);
  pieces_->surfaces.Apply(camera, aspect_ratio, pieces_->cover, clock_.wetness(), sky_light);
}

void RainStage::DrawPuddles(const ro::render::Camera& camera, float aspect_ratio,
                            const MapStage& stage, const glm::vec3& sky_light,
                            std::uint32_t now_ms) {
  if (clock_.puddles() <= 0.0F || !pieces_.has_value()) {
    return;
  }
  if (!puddles_asked_) {
    // UN CALCUL D'UNE CARTE QUITTÉE s'attend ici : deux ne tournent jamais à la fois.
    filling_ =
        std::async(std::launch::async,
                   [ground = ro::render::ReadPuddleGround(
                        stage.scene.gnd, stage.scene.shore_foam.depth_map,
                        stage.scene.invisible_tiles, stage.scene.ground_subdivisions)]() mutable {
                     return ro::render::FillPuddles(std::move(ground));
                   });
    puddles_asked_ = true;
  }
  if (filling_.valid() && filling_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    pieces_->puddles.Upload(filling_.get());
  }
  pieces_->puddles.Draw(camera, aspect_ratio, pieces_->cover, clock_.puddles(), clock_.strength(),
                        sky_light, now_ms);
}

void RainStage::DrawDrops(const ro::render::Camera& camera, float aspect_ratio,
                          const MapStage& stage, const glm::vec3& sky_light, std::uint32_t now_ms) {
  if (clock_.strength() <= 0.0F || !pieces_.has_value()) {
    return;
  }
  pieces_->drops.Draw(camera, aspect_ratio, pieces_->cover, clock_.strength(),
                      WaterHeightOf(stage, camera.look_at.y), sky_light, now_ms);
}

void RainStage::Hear(ro::audio::AudioEngine& audio, std::uint32_t now_ms) {
  if (clock_.strength() < kFaintestHeard) {
    last_sound_ms_.reset();
    return;
  }
  if (last_sound_ms_.has_value() && now_ms - *last_sound_ms_ < ro::audio::kRainSoundPeriodMs) {
    return;
  }
  if (!audio.KnowsSound(kRainSoundName)) {
    if (const auto loaded = audio.LoadSound(kRainSoundName, ro::audio::RainSoundWav()); !loaded) {
      return;
    }
  }
  last_sound_ms_ = now_ms;
  audio.PlaySound(kRainSoundName, kRainSoundGain * clock_.strength(), 0.0F,
                  ro::audio::SoundChannel::kAmbience);
}

}  // namespace moonclient
