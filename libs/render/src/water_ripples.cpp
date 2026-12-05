#include "ro/render/water_ripples.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ro::render {
namespace {

[[nodiscard]] float DistanceSquared(float ax, float az, float bx, float bz) {
  const float dx = ax - bx;
  const float dz = az - bz;
  return dx * dx + dz * dz;
}

// Les pieds d'un corps qui vole ne touchent pas l'eau.
[[nodiscard]] bool Airborne(const DrawnActor& drawn) {
  const std::optional<float> lift = PaintedLiftPixels(*drawn.actor);
  return lift.has_value() && *lift * drawn.scale * drawn.height_scale * drawn.body_stretch.y >=
                                 kRippleAirborneLiftPixels;
}

[[nodiscard]] bool InWater(const WaterDepthMap& depth_map, float x, float z) {
  const float depth = WaterDepthAt(depth_map, x, z);
  // Un NaN échoue à toute comparaison : hors de la grille, rien ne ride.
  return depth >= kRippleMinDepth;
}

}  // namespace

std::optional<float> PaintedLiftPixels(const ComposedActor& body) {
  std::optional<float> lowest_y;
  for (std::size_t index = 0; index < body.quads.size(); ++index) {
    if (index < body.sources.size() && !HasImage(body.sources[index])) {
      continue;
    }
    // Dans le repère du sprite, Y descend : le bas est le plus grand.
    for (const glm::vec2& corner : body.quads[index].corners) {
      lowest_y = std::max(lowest_y.value_or(corner.y), corner.y);
    }
  }
  if (!lowest_y.has_value()) {
    return std::nullopt;
  }
  return -*lowest_y;
}

float WaterDepthAt(const WaterDepthMap& depth_map, float world_x, float world_z) {
  if (depth_map.empty()) {
    return std::numeric_limits<float>::quiet_NaN();
  }
  // Le repère de la grille : voir `WaterDepthMap::row_zero_z`.
  const float point_i = world_x / kWaterDepthSpacing;
  const float point_j = (depth_map.row_zero_z - world_z) / kWaterDepthSpacing;
  const float floor_i = std::floor(point_i);
  const float floor_j = std::floor(point_j);
  const auto i = static_cast<std::int32_t>(floor_i);
  const auto j = static_cast<std::int32_t>(floor_j);
  const float across = point_i - floor_i;
  const float along = point_j - floor_j;
  const float near_edge = std::lerp(depth_map.At(i, j), depth_map.At(i + 1, j), across);
  const float far_edge = std::lerp(depth_map.At(i, j + 1), depth_map.At(i + 1, j + 1), across);
  return std::lerp(near_edge, far_edge, along);
}

void WaterRipples::Clear() {
  sources_.clear();
  rings_.clear();
  last_now_ms_ = 0;
}

void WaterRipples::Spawn(Source& source, std::uint32_t now_ms) {
  rings_.push_back(WaterRipple{.x = source.x, .z = source.z, .born_ms = now_ms});
  source.last_ring_x = source.x;
  source.last_ring_z = source.z;
  source.next_ring_ms = now_ms + kRippleIdleIntervalMs;
}

void WaterRipples::Update(std::span<const DrawnActor> actors, const WaterDepthMap& depth_map,
                          std::uint32_t now_ms) {
  // Une horloge qui recule est une autre partie, ou un autre banc : rien de ce
  // qu'on tient ne s'y rapporte.
  if (now_ms < last_now_ms_) {
    Clear();
  }
  last_now_ms_ = now_ms;

  for (Source& source : sources_) {
    source.seen = false;
  }
  constexpr float kMatchSquared =
      WaterRipples::kRippleMatchRadius * WaterRipples::kRippleMatchRadius;
  constexpr float kTrailSquared = kRippleTrailStep * kRippleTrailStep;
  std::vector<Source> arrived;
  for (const DrawnActor& drawn : actors) {
    const float x = drawn.ground_position.x;
    const float z = drawn.ground_position.z;
    if (drawn.actor == nullptr || Airborne(drawn) || !InWater(depth_map, x, z)) {
      continue;
    }
    Source* match = nullptr;
    float best = kMatchSquared;
    for (Source& source : sources_) {
      const float squared = DistanceSquared(source.x, source.z, x, z);
      if (!source.seen && squared <= best) {
        best = squared;
        match = &source;
      }
    }
    if (match == nullptr) {
      // Un corps qui entre dans l'eau, ou qui y apparaît : un anneau tout de
      // suite. Comme chacun arrive à son heure, leurs pulsations ne battent
      // pas ensemble.
      Source& source = arrived.emplace_back(Source{.x = x, .z = z, .seen = true});
      Spawn(source, now_ms);
      continue;
    }
    match->seen = true;
    match->x = x;
    match->z = z;
    if (DistanceSquared(match->last_ring_x, match->last_ring_z, x, z) >= kTrailSquared ||
        now_ms >= match->next_ring_ms) {
      Spawn(*match, now_ms);
    }
  }
  std::erase_if(sources_, [](const Source& source) { return !source.seen; });
  sources_.insert(sources_.end(), arrived.begin(), arrived.end());

  std::erase_if(rings_, [&](const WaterRipple& ring) {
    return now_ms - ring.born_ms >= kRippleLifetimeMs || !InWater(depth_map, ring.x, ring.z);
  });
  // Les anneaux naissent dans l'ordre du temps : les plus vieux sont devant.
  if (rings_.size() > kMaxWaterRipples) {
    rings_.erase(rings_.begin(),
                 rings_.begin() + static_cast<std::ptrdiff_t>(rings_.size() - kMaxWaterRipples));
  }
}

std::vector<glm::vec3> WaterRipples::Gathered(std::uint32_t now_ms) const {
  std::vector<glm::vec3> gathered;
  gathered.reserve(rings_.size());
  for (const WaterRipple& ring : rings_) {
    const std::uint32_t age_ms = now_ms >= ring.born_ms ? now_ms - ring.born_ms : 0;
    const float age =
        std::min(1.0F, static_cast<float>(age_ms) / static_cast<float>(kRippleLifetimeMs));
    gathered.emplace_back(ring.x, ring.z, age);
  }
  return gathered;
}

}  // namespace ro::render
