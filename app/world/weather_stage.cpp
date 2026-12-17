#include "world/weather_stage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <vector>

#include "ro/audio/rain_sound.h"
#include "ro/audio/sound_channel.h"
#include "ro/core/log.h"
#include "ro/net/ground_memory.h"
#include "ro/render/map_effects.h"
#include "ro/render/map_weather.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/weather_replay.h"
#include "ro/sim/map_weather.h"
#include "ro/sim/world.h"

namespace moonclient {
namespace {

constexpr const char* kRainSoundName = "moonclient\\rain.wav";
// Sous cette force, le bruit se tait : l'averse s'achève.
constexpr float kFaintestHeard = 0.15F;
constexpr float kRainSoundGain = 0.55F;

// CE QUE LE SERVEUR MET AU PLUS à confirmer le temps qu'il a annoncé avant un
// chargement.
constexpr std::uint32_t kConfirmWithinMs = 10000;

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
  const bool arrived = map_name_ != stage.name;
  if (arrived) {
    Forget();
    map_name_ = stage.name;
  }
  if (told_entry_ != world.map_entries()) {
    told_ = {};
    announced_ = {};
  }
  const bool snowy_map = SnowsOnItsOwn(stage);
  if (told_.weather.has_value()) {
    // LA CARTE EST DÉJÀ À L'ÉCRAN : ce qu'on apprend d'elle s'y fond. À l'arrivée, elle
    // s'ouvre telle quelle.
    if (!arrived) {
      fade_.StartFrom(shown_, now_ms);
    }
    const std::uint32_t since_ms = now_ms - weather_told_ms_;
    const auto age_now = [since_ms](bool shown, std::uint32_t age_ms) {
      return shown && age_ms > 0 ? age_ms + since_ms : 0;
    };
    const ro::render::SnowClock own_snow = snow_;
    ro::render::ReplayWeather(age_now(wanted.rain, told_.weather->rain_ms),
                              age_now(wanted.snow, told_.weather->snow_ms), now_ms, rain_, snow_);
    if (snowy_map) {
      snow_ = own_snow;
    }
    if (const std::uint32_t rained_ms = age_now(wanted.rain, told_.weather->rain_ms);
        rained_ms > 0) {
      marks_.RecallRain(static_cast<std::int64_t>(now_ms) - rained_ms);
    }
    announced_ = *told_.weather;
    told_.weather.reset();
  }
  const auto falls = [&](bool shown, std::uint32_t effect, std::uint32_t& announced_ms) {
    const bool confirmed = ro::sim::WeatherSince(world, effect).has_value();
    // CONFIRMÉ, l'annonce a servi : un temps qui cesse ensuite cesse aussitôt.
    if (confirmed) {
      announced_ms = 0;
    }
    return shown && (confirmed || Announced(announced_ms, now_ms));
  };
  rain_.Advance(falls(wanted.rain, ro::sim::kRainWeatherEffect, announced_.rain_ms), now_ms);
  // LA NEIGE DE LA CARTE, celle de Lutie, y tombe depuis toujours : le voile est posé
  // à l'arrivée. Celle du serveur se dépose peu à peu.
  if (arrived && snowy_map && wanted.snow) {
    snow_.SettleInSnow(now_ms);
  } else {
    snow_.Advance((wanted.snow && snowy_map) ||
                      falls(wanted.snow, ro::sim::kSnowWeatherEffect, announced_.snow_ms),
                  rain_.strength(), now_ms);
  }
  shown_ = fade_.At({.rain = rain_.strength(),
                     .wetness = rain_.wetness(),
                     .puddles = rain_.puddles(),
                     .snowfall = snow_.strength(),
                     .snow_cover = snow_.cover()},
                    now_ms);
}

bool WeatherStage::Announced(std::uint32_t age_ms, std::uint32_t now_ms) const {
  return age_ms > 0 && now_ms - weather_told_ms_ < kConfirmWithinMs;
}

ro::net::FrameOutcome WeatherStage::ApplyFrame(const ro::net::Frame& frame, std::uint32_t map_entry,
                                               std::uint32_t now_ms) {
  if (told_entry_ != map_entry) {
    told_ = {};
    told_entry_ = map_entry;
  }
  const ro::net::FrameOutcome outcome = ro::net::ApplyGroundMemoryFrame(frame, told_, now_ms);
  if (told_.weather.has_value() && outcome == ro::net::FrameOutcome::kApplied) {
    weather_told_ms_ = now_ms;
  }
  return outcome;
}

void WeatherStage::LoadFootprints(ro::vfs::Vfs& vfs) {
  std::string refused;
  mark_sources_.UseFootprints(ro::vfs::FootprintTable::Load(vfs, &refused));
  if (!refused.empty()) {
    // UN FICHIER ÉDITÉ À LA MAIN peut porter une faute : elle se dit, et le reste sert.
    ro::core::LogWarning("pas dans la neige : {}", refused);
  }
}

void WeatherStage::Forget() {
  rain_.Clear();
  snow_.Clear();
  fade_.Clear();
  shown_ = {};
  marks_ = ro::render::GroundMarks();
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
                               std::span<const ro::render::DrawnActor> bodies,
                               std::span<const std::uint32_t> ids, bool wanted,
                               std::uint32_t now_ms) {
  if (!wanted) {
    marks_.Clear();
    told_.marks.clear();
    return;
  }
  marks_.MeltInRain(rain_.strength(), now_ms);
  marks_.Expire(now_ms);
  const bool snow_lies = snow_.cover() > 0.0F || marks_.has_cold();
  mark_sources_.Notice(world, planner, stage, bodies, ids, snow_lies, now_ms, marks_);
  if (!told_.marks.empty()) {
    mark_sources_.Recall(told_.marks, stage, snow_lies, marks_);
    told_.marks.clear();
  }
}

void WeatherStage::NoticeFires(std::span<const ro::formats::RswEffect> map_effects,
                               std::span<const ro::render::DrawnFlame> flames,
                               const MapStage& stage, std::uint32_t now_ms) {
  if (!active()) {
    marks_.ForgetFires();
    return;
  }
  std::vector<ro::render::GroundMark> melts;
  const auto burn = [&melts, &stage](const glm::vec3& place, float scale) {
    const float ground = ro::render::GroundHeightAt(stage.scene.gnd, place.x, place.z);
    if (const auto melt = ro::render::FireMelt({place.x, place.z}, scale, place.y - ground)) {
      melts.push_back(*melt);
    }
  };
  const ro::render::MapEffectFrame frame{stage.scene.gnd.width(), stage.scene.gnd.height()};
  for (const ro::formats::RswEffect& effect : map_effects) {
    if (ro::render::EffectIsDrawnAsFlame(static_cast<std::uint32_t>(effect.number))) {
      burn(frame.ToWorld({effect.position[0], effect.position[1], effect.position[2]}),
           effect.param[0]);
    }
  }
  for (const ro::render::DrawnFlame& flame : flames) {
    burn(flame.anchor, flame.scale);
  }
  marks_.WarmBy(melts, now_ms);
}

void WeatherStage::CoverSurfaces(const ro::render::Camera& camera, float aspect_ratio,
                                 const MapStage& stage, const ro::render::TerrainRenderer& terrain,
                                 const ro::render::ModelRenderer* models,
                                 const ro::render::ModelClock* clock, const glm::vec3& sky_light,
                                 const ro::render::PointLightSet& points, std::uint32_t now_ms) {
  if (!active() || !Mount()) {
    return;
  }
  pieces_->cover.Refresh(terrain, stage.scene.terrain, models, clock, camera.look_at);
  pieces_->surfaces.Apply(camera, aspect_ratio, pieces_->cover, shown_.wetness, sky_light);
  pieces_->marks.Print(marks_, camera.look_at, now_ms);
  pieces_->snow.Apply(camera, aspect_ratio, pieces_->cover, pieces_->marks,
                      !marks_.all().empty() || (shown_.snow_cover > 0.0F && marks_.has_fires()),
                      shown_.snow_cover * (SnowsOnItsOwn(stage) ? kPaintedSnowShare : 1.0F),
                      sky_light, points);
}

void WeatherStage::DrawPuddles(const ro::render::Camera& camera, float aspect_ratio,
                               const MapStage& stage, const glm::vec3& sky_light,
                               std::uint32_t now_ms, const ro::render::PuddleMirrorPaint& mirror) {
  if (shown_.puddles <= 0.0F || !pieces_.has_value()) {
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
    puddles_ready_ms_ = now_ms;
  }
  // PRÊTES APRÈS LA CARTE, elles s'emplissent le temps d'un fondu.
  const float filled = std::min(static_cast<float>(now_ms - puddles_ready_ms_) /
                                    static_cast<float>(ro::render::kWeatherFadeMs),
                                1.0F);
  pieces_->puddles.Draw(camera, aspect_ratio, pieces_->cover, shown_.puddles * filled, shown_.rain,
                        sky_light, now_ms, mirror);
}

void WeatherStage::DrawFalling(const ro::render::Camera& camera, float aspect_ratio,
                               const MapStage& stage, const glm::vec3& sky_light,
                               const ro::render::PointLightSet& points, std::uint32_t now_ms) {
  if (!pieces_.has_value()) {
    return;
  }
  const std::optional<float> water_height = WaterHeightOf(stage, camera.look_at.y);
  pieces_->drops.Draw(camera, aspect_ratio, pieces_->cover, shown_.rain, water_height, sky_light,
                      now_ms);
  pieces_->flakes.Draw(camera, aspect_ratio, pieces_->cover, shown_.snowfall, water_height,
                       sky_light, now_ms, points);
}

void WeatherStage::Hear(ro::audio::AudioEngine& audio, std::uint32_t now_ms) {
  if (shown_.rain < kFaintestHeard) {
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
  audio.PlaySound(kRainSoundName, kRainSoundGain * shown_.rain, 0.0F,
                  ro::audio::SoundChannel::kAmbience);
}

}  // namespace moonclient
