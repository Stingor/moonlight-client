#include "ro/render/puddle_mirror.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "ro/render/sprite_billboard.h"
#include "ro/render/water_ripples.h"

namespace ro::render {
namespace {

// Jusqu'où, vers l'œil, une flaque montre encore le reflet d'un corps : sa hauteur à
// peu près, en unités du monde.
constexpr float kMirrorReach = 24.0F;
// Une vue presque rasante enverrait le bas du sprite à l'infini.
constexpr float kMinimumDive = 0.2F;
// LE SOL QU'ON FOULE ET CELUI QUI SE DESSINE diffèrent un peu : à moins de cela, en
// unités du monde, le corps se tient dans la flaque, et se retourne à ses pieds.
constexpr float kSameGround = 1.5F;
// Deux acteurs posés au même point, à l'arrondi près, n'en font qu'un.
constexpr float kSamePlace = 0.01F;

glm::vec3 TowardEye(const Camera& camera) {
  const glm::vec3 forward = MakeBillboardBasis(camera).forward;
  const glm::vec3 level(-forward.x, 0.0F, -forward.z);
  const float length = glm::length(level);
  constexpr float kShortestLevel = 1e-3F;
  return length < kShortestLevel ? glm::vec3(0.0F) : level / length;
}

glm::vec3 OnGround(const DrawnActor& actor) {
  return {actor.ground_position.x, actor.shadow_ground_height.value_or(actor.ground_position.y),
          actor.ground_position.z};
}

}  // namespace

glm::vec3 PaintedFoot(const DrawnActor& body, const Camera& camera, float bottom_pixels) {
  const glm::vec3 ground = OnGround(body);
  // UN CORPS POSÉ peint parfois son bas un peu au-dessus de son origine : il la touche
  // quand même. Plus haut, il vole.
  const float lowest = bottom_pixels <= -kRippleAirborneLiftPixels ? 0.0F : bottom_pixels;
  const glm::vec2 bottom(0.0F, lowest * body.scale * body.height_scale * body.body_stretch.y);
  const glm::vec3 seen = BillboardPoint(bottom, ground, MakeBillboardBasis(camera));
  // SUR LA LIGNE DE VISÉE elle-même : au bord de l'écran, elle n'est pas l'axe de la
  // caméra.
  const glm::vec3 sight = seen - camera.Position();
  const float length = glm::length(sight);
  if (-sight.y < kMinimumDive * length) {
    return ground;
  }
  return camera.Position() + (sight * ((ground.y - camera.Position().y) / sight.y));
}

std::optional<float> PuddleLevelAt(const PuddleMap& puddles, float world_x, float world_z) {
  const auto column = static_cast<std::int32_t>(std::floor(world_x / kPuddleSpacing));
  const auto row =
      static_cast<std::int32_t>(std::floor((puddles.ground.row_zero_z - world_z) / kPuddleSpacing));
  if (column < 0 || row < 0 || column >= puddles.ground.columns || row >= puddles.ground.rows) {
    return std::nullopt;
  }
  const std::size_t index = puddles.ground.IndexOf(column, row);
  if (index >= puddles.depth.size() || !(puddles.depth[index] > 0.0F)) {
    return std::nullopt;
  }
  return puddles.ground.height[index];
}

std::optional<float> NearestPuddleLevel(const PuddleMap& puddles, const glm::vec3& place) {
  // Par anneaux carrés autour du point, en points de la grille.
  constexpr int kFarthestRing = 40;
  for (int ring = 0; ring <= kFarthestRing; ++ring) {
    for (int row = -ring; row <= ring; ++row) {
      const int step = std::abs(row) == ring ? 1 : std::max(2 * ring, 1);
      for (int column = -ring; column <= ring; column += step) {
        if (const std::optional<float> level =
                PuddleLevelAt(puddles, place.x + static_cast<float>(column) * kPuddleSpacing,
                              place.z + static_cast<float>(row) * kPuddleSpacing)) {
          return level;
        }
      }
    }
  }
  return std::nullopt;
}

glm::vec3 PuddleFeet::FootOf(const DrawnActor& actor) const {
  return PaintedFoot(actor, *camera_, actor.actor != nullptr ? bottom_of_(*actor.actor) : 0.0F);
}

void PuddleFeet::Learn(std::span<const DrawnActor> bodies) {
  for (const DrawnActor& body : bodies) {
    known_.push_back({body.ground_position, FootOf(body)});
  }
}

std::optional<MirrorFoot> PuddleFeet::Of(const DrawnActor& actor) const {
  const auto bearer = std::ranges::find_if(known_, [&actor](const Known& known) {
    return glm::distance(known.ground_position, actor.ground_position) < kSamePlace;
  });
  const glm::vec3 foot = bearer != known_.end() ? bearer->foot : FootOf(actor);
  const glm::vec3 toward_eye = TowardEye(*camera_);
  for (float away = 0.0F; away <= kMirrorReach; away += kPuddleSpacing) {
    const glm::vec3 place = foot + toward_eye * away;
    if (const std::optional<float> level = PuddleLevelAt(*puddles_, place.x, place.z)) {
      const bool stands_in_it = std::abs(foot.y - *level) < kSameGround;
      return MirrorFoot{.foot = foot, .water_level = stands_in_it ? foot.y : *level};
    }
  }
  return std::nullopt;
}

}  // namespace ro::render
