#include "world/weather_stage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "ro/audio/rain_sound.h"
#include "ro/audio/sound_channel.h"
#include "ro/core/log.h"
#include "ro/render/map_weather.h"
#include "ro/sim/map_weather.h"
#include "ro/sim/world.h"

namespace moonclient {
namespace {

// Un temps annoncé si peu après l'ouverture d'une carte y régnait déjà.
constexpr std::uint32_t kAlreadyFallingMs = 5000;

constexpr const char* kRainSoundName = "moonclient\\rain.wav";
// Sous cette force, le bruit se tait : l'averse s'achève.
constexpr float kFaintestHeard = 0.15F;
constexpr float kRainSoundGain = 0.55F;

// CE QUE LE VOILE PREND SUR UNE CARTE DÉJÀ PEINTE SOUS LA NEIGE, comme Lutie : de
// quoi la poudrer, pas de quoi effacer ses pavés et ses décors.
constexpr float kPaintedSnowShare = 0.4F;

// Vrai quand la carte porte sa propre neige.
bool SnowsOnItsOwn(const MapStage& stage) {
  return std::ranges::find(stage.scene.weather_effects, ro::render::kSnowEffect) !=
         stage.scene.weather_effects.end();
}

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

void WeatherStage::Update(const ro::sim::World& world, const MapStage& stage, Wanted wanted,
                          std::uint32_t now_ms) {
  if (map_name_ != stage.name) {
    Forget();
    map_name_ = stage.name;
    opened_ms_ = now_ms;
  }
  const auto already_there = [this](const std::optional<std::uint32_t>& since_ms) {
    return since_ms.has_value() && *since_ms < opened_ms_ + kAlreadyFallingMs;
  };
  const std::optional<std::uint32_t> rain_since =
      wanted.rain ? ro::sim::WeatherSince(world, ro::sim::kRainWeatherEffect) : std::nullopt;
  if (already_there(rain_since) && !rain_.active()) {
    rain_.SettleInRain(now_ms);
  } else {
    rain_.Advance(rain_since.has_value(), now_ms);
  }
  // LA NEIGE DE LA CARTE, celle de Lutie, y tombe depuis toujours.
  const bool snowy_map = SnowsOnItsOwn(stage);
  const std::optional<std::uint32_t> snow_since =
      !wanted.snow ? std::nullopt
      : snowy_map  ? std::optional(opened_ms_)
                   : ro::sim::WeatherSince(world, ro::sim::kSnowWeatherEffect);
  if (already_there(snow_since) && !snow_.active()) {
    snow_.SettleInSnow(now_ms);
  } else {
    snow_.Advance(snow_since.has_value(), rain_.strength(), now_ms);
  }
}

void WeatherStage::Forget() {
  rain_.Clear();
  snow_.Clear();
  marks_.Clear();
  mark_sources_.Forget();
  map_name_.clear();
  last_sound_ms_.reset();
  puddles_asked_ = false;
  if (pieces_.has_value()) {
    pieces_->puddles.Upload(ro::render::PuddleMap());
  }
}

bool WeatherStage::Mount() {
  if (pieces_.has_value() || refused_) {
    return pieces_.has_value();
  }
  auto cover = ro::render::SkyCoverMap::Create();
  auto surfaces = ro::render::WetSurfacePass::Create();
  auto drops = ro::render::RainRenderer::Create();
  auto puddles = ro::render::PuddlePass::Create();
  auto snow = ro::render::SnowSurfacePass::Create();
  auto flakes = ro::render::SnowRenderer::Create();
  auto marks = ro::render::GroundMarkMap::Create();
  if (!cover || !surfaces || !drops || !puddles || !snow || !flakes || !marks) {
    refused_ = true;
    ro::core::LogWarning("graphismes : la pluie et la neige ne se sont pas montées — {}",
                         ro::core::Describe(!cover      ? cover.error()
                                            : !surfaces ? surfaces.error()
                                            : !drops    ? drops.error()
                                            : !puddles  ? puddles.error()
                                            : !snow     ? snow.error()
                                            : !flakes   ? flakes.error()
                                                        : marks.error()));
    return false;
  }
  pieces_.emplace(Pieces{std::move(*cover), std::move(*surfaces), std::move(*drops),
                         std::move(*puddles), std::move(*snow), std::move(*flakes),
                         std::move(*marks)});
  return true;
}

void WeatherStage::NoticeMarks(const ro::sim::World& world, ro::sim::WalkPlanner& planner,
                               const MapStage& stage,
                               std::span<const ro::render::DrawnActor> bodies, bool wanted,
                               std::uint32_t now_ms) {
  if (!wanted) {
    marks_.Clear();
    return;
  }
  marks_.Expire(now_ms);
  mark_sources_.Notice(world, planner, stage, bodies, snow_.cover() > 0.0F || marks_.has_cold(),
                       now_ms, marks_);
}

void WeatherStage::CoverSurfaces(const ro::render::Camera& camera, float aspect_ratio,
                                 const MapStage& stage, const ro::render::TerrainRenderer& terrain,
                                 const ro::render::ModelRenderer* models,
                                 const ro::render::ModelClock* clock, const glm::vec3& sky_light,
                                 std::uint32_t now_ms) {
  if (!active() || !Mount()) {
    return;
  }
  pieces_->cover.Refresh(terrain, stage.scene.terrain, models, clock, camera.look_at);
  pieces_->surfaces.Apply(camera, aspect_ratio, pieces_->cover, rain_.wetness(), sky_light);
  pieces_->marks.Print(marks_, camera.look_at, now_ms);
  pieces_->snow.Apply(camera, aspect_ratio, pieces_->cover, pieces_->marks, !marks_.all().empty(),
                      snow_.cover() * (SnowsOnItsOwn(stage) ? kPaintedSnowShare : 1.0F), sky_light);
}

void WeatherStage::DrawPuddles(const ro::render::Camera& camera, float aspect_ratio,
                               const MapStage& stage, const glm::vec3& sky_light,
                               std::uint32_t now_ms) {
  if (rain_.puddles() <= 0.0F || !pieces_.has_value()) {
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
  pieces_->puddles.Draw(camera, aspect_ratio, pieces_->cover, rain_.puddles(), rain_.strength(),
                        sky_light, now_ms);
}

void WeatherStage::DrawFalling(const ro::render::Camera& camera, float aspect_ratio,
                               const MapStage& stage, const glm::vec3& sky_light,
                               std::uint32_t now_ms) {
  if (!pieces_.has_value()) {
    return;
  }
  const std::optional<float> water_height = WaterHeightOf(stage, camera.look_at.y);
  pieces_->drops.Draw(camera, aspect_ratio, pieces_->cover, rain_.strength(), water_height,
                      sky_light, now_ms);
  pieces_->flakes.Draw(camera, aspect_ratio, pieces_->cover, snow_.strength(), water_height,
                       sky_light, now_ms);
}

void WeatherStage::Hear(ro::audio::AudioEngine& audio, std::uint32_t now_ms) {
  if (rain_.strength() < kFaintestHeard) {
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
  audio.PlaySound(kRainSoundName, kRainSoundGain * rain_.strength(), 0.0F,
                  ro::audio::SoundChannel::kAmbience);
}

}  // namespace moonclient
