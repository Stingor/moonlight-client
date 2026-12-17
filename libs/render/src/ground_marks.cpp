#include "ro/render/ground_marks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "ro/render/snow_clock.h"
#include "ro/render/sprite_billboard.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/water_ripples.h"

namespace ro::render {
namespace {

// CE QUE DURE UNE MARQUE, ce qu'elle met à paraître, et ce qu'elle met à s'effacer.
struct Span {
  std::uint32_t life_ms = 0;
  std::uint32_t rise_ms = 0;
  std::uint32_t fade_ms = 0;
};
constexpr std::array<Span, kGroundMarkKinds> kSpans = {
    Span{.life_ms = 45000, .rise_ms = 120, .fade_ms = 20000},   // kPress
    Span{.life_ms = 70000, .rise_ms = 900, .fade_ms = 40000},   // kMelt
    Span{.life_ms = 24000, .rise_ms = 250, .fade_ms = 9000},    // kIce
    Span{.life_ms = 60000, .rise_ms = 3200, .fade_ms = 25000},  // kFrost
};
const Span& SpanOf(GroundMarkKind kind) noexcept { return kSpans[static_cast<std::size_t>(kind)]; }

// LE PIED DE RÉFÉRENCE, celui d'un High Wizard : sa demi-largeur, en unités du monde, et
// combien il est plus long que large.
constexpr float kFootHalfWidth = 0.78F;
constexpr float kFootStretch = 1.7F;
// D'une foulée à la suivante, à la taille de référence.
constexpr float kStepLength = 2.6F;
constexpr float kHopLength = 4.2F;
// Une traînée se redit avant la fin de la marque d'avant : elle ne se coupe pas.
constexpr float kTrailLength = 1.5F;
// Les foulées d'un tout petit et d'un géant ne suivent pas leur taille jusqu'au bout.
constexpr float kShortestStride = 0.55F;
constexpr float kLongestStride = 1.8F;

bool Airborne(const DrawnActor& drawn) {
  const std::optional<float> lift = PaintedLiftPixels(*drawn.actor);
  return lift.has_value() && *lift * drawn.scale * drawn.height_scale * drawn.body_stretch.y >=
                                 kRippleAirborneLiftPixels;
}

}  // namespace

float StrideLength(const vfs::Footprint& print) {
  const float reach = std::clamp(print.size, kShortestStride, kLongestStride);
  switch (print.gait) {
    case vfs::Gait::kHop:
      return kHopLength * reach;
    case vfs::Gait::kTrail:
      return kTrailLength * reach;
    default:
      return kStepLength * reach;
  }
}

void LayStride(const vfs::Footprint& print, glm::vec2 place, glm::vec2 way, bool left,
               std::int64_t born_ms, GroundMarks& into) {
  const glm::vec2 aside(-way.y, way.x);
  const float side = left ? 1.0F : -1.0F;
  const float half = kFootHalfWidth * print.size;
  // Une marque à `along` devant et `across` sur le côté.
  const auto press = [&](float along, float across, glm::vec2 half_size) {
    into.Add(GroundMark{.kind = GroundMarkKind::kPress,
                        .place = place + way * along + aside * across,
                        .turn = std::atan2(way.y, way.x),
                        .half_size = half_size,
                        .born_ms = born_ms});
  };
  switch (print.gait) {
    case vfs::Gait::kFeet:
      press(0.0F, side * half * 1.35F, {half * kFootStretch, half});
      return;
    case vfs::Gait::kPaws: {
      // Une patte avant et la patte arrière de l'autre côté, rondes et plus petites.
      const float paw = half * 0.62F;
      const float spread = half * 1.5F;
      press(half * 2.0F, side * spread, {paw * 1.2F, paw});
      press(-half * 2.0F, -side * spread, {paw * 1.2F, paw});
      return;
    }
    case vfs::Gait::kLegs: {
      // Trois appuis en triangle, deux d'un côté et un de l'autre.
      const float tip = std::max(half * 0.26F, 0.17F);
      const float spread = half * 1.7F;
      press(half * 1.4F, side * spread, {tip * 1.5F, tip});
      press(-half * 1.4F, side * spread, {tip * 1.5F, tip});
      press(0.0F, -side * spread * 1.15F, {tip * 1.5F, tip});
      return;
    }
    case vfs::Gait::kHop:
      press(0.0F, 0.0F, glm::vec2(half * 1.25F));
      return;
    case vfs::Gait::kTrail:
      press(0.0F, 0.0F, {StrideLength(print) * 1.1F, half * 0.9F});
      return;
    case vfs::Gait::kNone:
      return;
  }
}

void LayRememberedStep(const vfs::Footprint& print, glm::vec2 place, glm::vec2 way,
                       std::int64_t born_ms, GroundMarks& into) {
  const float stride = StrideLength(print);
  const int count = std::max(static_cast<int>(std::lround(kWorldUnitsPerCell / stride)), 1);
  for (int rank = 0; rank < count; ++rank) {
    const float along =
        ((static_cast<float>(rank) + 0.5F) / static_cast<float>(count) - 0.5F) * kWorldUnitsPerCell;
    LayStride(print, place + way * along, way, rank % 2 == 0, born_ms, into);
  }
}

bool IsColdMark(GroundMarkKind kind) noexcept {
  return kind == GroundMarkKind::kIce || kind == GroundMarkKind::kFrost;
}

std::uint32_t GroundMarkLifeMs(GroundMarkKind kind) noexcept { return SpanOf(kind).life_ms; }

float GroundMarkStrength(const GroundMark& mark, std::uint32_t now_ms) noexcept {
  const Span& span = SpanOf(mark.kind);
  if (now_ms < mark.born_ms || now_ms - mark.born_ms >= span.life_ms) {
    return 0.0F;
  }
  const auto age = static_cast<float>(now_ms - mark.born_ms);
  const float rise = std::min(age / static_cast<float>(span.rise_ms), 1.0F);
  const float left = (static_cast<float>(span.life_ms) - age) / static_cast<float>(span.fade_ms);
  return rise * std::min(left, 1.0F);
}

void GroundMarks::WarmBy(std::span<const GroundMark> melts, std::uint32_t now_ms) {
  // Le temps qu'un feu met à fondre la neige autour de lui, et qu'elle met à revenir.
  constexpr float kMeltMs = 12000.0F;
  constexpr float kReturnMs = 30000.0F;
  const bool already_burning = !fires_.has_value();
  if (already_burning) {
    fires_.emplace();
    warmed_ms_ = now_ms;
  }
  const float elapsed_ms = now_ms > warmed_ms_ ? static_cast<float>(now_ms - warmed_ms_) : 0.0F;
  warmed_ms_ = now_ms;
  for (auto& [place, fire] : *fires_) {
    fire.burning = false;
  }
  for (const GroundMark& melt : melts) {
    const std::pair<int, int> place(static_cast<int>(std::lround(melt.place.x)),
                                    static_cast<int>(std::lround(melt.place.y)));
    const auto [found, is_new] =
        fires_->try_emplace(place, Fire{.melt = melt, .warmth = already_burning ? 1.0F : 0.0F});
    Fire& fire = found->second;
    // Deux feux à la même place : le plus large.
    if (!is_new && (!fire.burning || melt.half_size.x > fire.melt.half_size.x)) {
      fire.melt = melt;
    }
    fire.burning = true;
  }
  std::erase_if(*fires_, [elapsed_ms](auto& entry) {
    Fire& fire = entry.second;
    fire.warmth = fire.burning ? std::min(fire.warmth + elapsed_ms / kMeltMs, 1.0F)
                               : fire.warmth - elapsed_ms / kReturnMs;
    return !fire.burning && fire.warmth <= 0.0F;
  });
}

std::optional<GroundMark> FireMelt(glm::vec2 place, float scale, float height) {
  // Le rayon d'une torche ordinaire posée au sol, en cases, et à quelle hauteur la
  // chaleur n'atteint plus rien.
  constexpr float kTorchCells = 2.6F;
  constexpr float kReachHeight = 34.0F;
  constexpr float kLeastCells = 0.5F;
  // Une grande flamme chauffe plus loin, mais pas d'autant qu'elle est grande.
  const float strength = std::clamp(std::sqrt(std::max(scale, 0.0F)), 0.5F, 1.7F);
  const float nearness = 1.0F - std::clamp(height / kReachHeight, 0.0F, 1.0F);
  const float cells = kTorchCells * strength * nearness;
  if (cells < kLeastCells) {
    return std::nullopt;
  }
  return GroundMark{.kind = GroundMarkKind::kMelt,
                    .place = place,
                    .half_size = glm::vec2(cells * kWorldUnitsPerCell)};
}

void GroundMarks::Add(const GroundMark& mark) {
  if (marks_.size() >= kMost) {
    marks_.erase(marks_.begin(), marks_.begin() + static_cast<std::ptrdiff_t>(kMost / 10));
  }
  marks_.push_back(mark);
}

void GroundMarks::Expire(std::uint32_t now_ms) {
  std::erase_if(marks_, [now_ms](const GroundMark& mark) {
    return now_ms >= mark.born_ms && now_ms - mark.born_ms >= GroundMarkLifeMs(mark.kind);
  });
}

void GroundMarks::MeltInRain(float rain, std::uint32_t now_ms) {
  const std::uint32_t before_ms = melted_ms_.value_or(now_ms);
  melted_ms_ = now_ms;
  if (rain <= 0.0F) {
    raining_ = false;
    return;
  }
  if (!raining_) {
    raining_ = true;
    rain_from_ms_ = now_ms;
  }
  rain_until_ms_ = now_ms;
  if (now_ms <= before_ms) {
    return;
  }
  const auto aged_ms = static_cast<std::int64_t>(
      std::lround(static_cast<float>(now_ms - before_ms) * rain * kRainMeltFactor));
  for (GroundMark& mark : marks_) {
    // Une marque à venir n'a encore rien à fondre.
    if (IsColdMark(mark.kind) && mark.born_ms <= now_ms) {
      mark.born_ms -= aged_ms;
    }
  }
}

void GroundMarks::RecallRain(std::int64_t from_ms) {
  raining_ = true;
  rain_from_ms_ = from_ms;
}

std::int64_t GroundMarks::MeltedSince(std::int64_t born_ms) const noexcept {
  const std::int64_t rained_ms =
      std::max<std::int64_t>(rain_until_ms_ - std::max(born_ms, rain_from_ms_), 0);
  return std::llround(static_cast<double>(rained_ms) * static_cast<double>(kRainMeltFactor));
}

bool GroundMarks::has_cold() const noexcept {
  return std::ranges::any_of(marks_, [](const GroundMark& mark) { return IsColdMark(mark.kind); });
}

void StepTracker::Update(std::span<const DrawnActor> bodies, const PrintOf& print_of,
                         std::uint32_t now_ms, GroundMarks& into) {
  for (Walker& walker : walkers_) {
    walker.seen = false;
  }
  std::vector<Walker> arrived;
  for (std::size_t rank = 0; rank < bodies.size(); ++rank) {
    const DrawnActor& body = bodies[rank];
    if (body.actor == nullptr || Airborne(body)) {
      continue;
    }
    const glm::vec2 place(body.ground_position.x, body.ground_position.z);
    Walker* match = nullptr;
    float best = WaterRipples::kRippleMatchRadius;
    for (Walker& walker : walkers_) {
      const float away = glm::distance(walker.place, place);
      if (!walker.seen && away <= best) {
        best = away;
        match = &walker;
      }
    }
    if (match == nullptr) {
      arrived.push_back(Walker{.place = place, .last_step = place, .seen = true});
      continue;
    }
    match->seen = true;
    match->place = place;
    const glm::vec2 stride = place - match->last_step;
    const float length = glm::length(stride);
    const vfs::Footprint print = print_of(rank);
    if (length < StrideLength(print)) {
      continue;
    }
    const glm::vec2 way = stride / length;
    match->left = !match->left;
    match->last_step = place;
    LayStride(print, place, way, match->left, now_ms, into);
  }
  std::erase_if(walkers_, [](const Walker& walker) { return !walker.seen; });
  walkers_.insert(walkers_.end(), arrived.begin(), arrived.end());
}

}  // namespace ro::render
