#include "ro/render/ground_marks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "ro/render/sprite_billboard.h"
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

// LE PAS, en unités du monde : après combien un pied se pose, et de combien il
// s'écarte du chemin, en part de la taille du corps.
constexpr float kStepLength = 2.6F;
constexpr float kFootAside = 0.12F;
// Ce qu'un pied prend de la taille du corps, et ses bornes.
constexpr float kFootShare = 0.095F;
constexpr float kSmallestFoot = 0.34F;
constexpr float kLargestFoot = 1.3F;
constexpr float kFootStretch = 1.7F;

// LA TAILLE DU CORPS SEUL, en unités du monde, entre sa largeur et sa hauteur. ⚠ NI CAPE,
// NI ARME, NI COIFFE : un joueur aux grandes ailes n'a pas de plus grands pieds.
float BodySize(const DrawnActor& drawn) {
  glm::vec2 least(0.0F);
  glm::vec2 most(0.0F);
  bool found = false;
  for (std::size_t index = 0; index < drawn.actor->quads.size(); ++index) {
    if (index < drawn.actor->parts.size() && drawn.actor->parts[index] != ActorPart::kBody) {
      continue;
    }
    for (const glm::vec2& corner : drawn.actor->quads[index].corners) {
      least = found ? glm::min(least, corner) : corner;
      most = found ? glm::max(most, corner) : corner;
      found = true;
    }
  }
  const glm::vec2 size = (most - least) * drawn.body_stretch;
  return std::sqrt(std::max(size.x * size.y, 0.0F)) * drawn.scale / kSpritePixelsPerWorldUnit;
}

bool Airborne(const DrawnActor& drawn) {
  const std::optional<float> lift = PaintedLiftPixels(*drawn.actor);
  return lift.has_value() && *lift * drawn.scale * drawn.height_scale * drawn.body_stretch.y >=
                                 kRippleAirborneLiftPixels;
}

GroundMark FootMark(const Foot& foot, glm::vec2 place, glm::vec2 way, bool left,
                    std::int64_t born_ms) {
  return GroundMark{.kind = GroundMarkKind::kPress,
                    .place = place + glm::vec2(-way.y, way.x) * (left ? foot.aside : -foot.aside),
                    .turn = std::atan2(way.y, way.x),
                    .half_size = glm::vec2(foot.half_width * kFootStretch, foot.half_width),
                    .born_ms = born_ms};
}

}  // namespace

Foot FootOf(const DrawnActor& body) {
  const float size = BodySize(body);
  const float half_width = std::clamp(size * kFootShare, kSmallestFoot, kLargestFoot);
  return Foot{.half_width = half_width,
              .aside = half_width + size * kFootAside * 0.5F,
              .airborne = Airborne(body)};
}

void LayRememberedStep(const Foot& foot, glm::vec2 place, glm::vec2 way, std::int64_t born_ms,
                       GroundMarks& into) {
  const glm::vec2 half_step = way * (kStepLength * 0.5F);
  into.Add(FootMark(foot, place - half_step, way, true, born_ms));
  into.Add(FootMark(foot, place + half_step, way, false, born_ms));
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

bool GroundMarks::has_cold() const noexcept {
  return std::ranges::any_of(marks_, [](const GroundMark& mark) {
    return mark.kind == GroundMarkKind::kIce || mark.kind == GroundMarkKind::kFrost;
  });
}

void StepTracker::Update(std::span<const DrawnActor> bodies, std::uint32_t now_ms,
                         GroundMarks& into) {
  for (Walker& walker : walkers_) {
    walker.seen = false;
  }
  std::vector<Walker> arrived;
  for (const DrawnActor& body : bodies) {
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
    if (length < kStepLength) {
      continue;
    }
    const glm::vec2 way = stride / length;
    match->left = !match->left;
    match->last_step = place;
    into.Add(FootMark(FootOf(body), place, way, match->left, now_ms));
  }
  std::erase_if(walkers_, [](const Walker& walker) { return !walker.seen; });
  walkers_.insert(walkers_.end(), arrived.begin(), arrived.end());
}

}  // namespace ro::render
