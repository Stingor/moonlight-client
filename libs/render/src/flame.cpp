#include "ro/render/flame.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ro::render {
namespace {

// LA GRAINE SE TIRE DE LA PLACE, au quart d'unité : deux semis au même point
// rendent la même, deux torches voisines non. Trois poids premiers entre eux
// la répandent sur ses seize bits.
constexpr float kSeedCellsPerWorldUnit = 4.0F;
constexpr std::uint32_t kSeedWeightX = 73;
constexpr std::uint32_t kSeedWeightY = 19;
constexpr std::uint32_t kSeedWeightZ = 37;
constexpr std::uint32_t kSeedMask = 0xFFFF;

// L'allure de la plus petite flamme, et les échelles entre lesquelles elle
// retombe à un.
constexpr float kPaceOfSmallestFlame = 1.5F;
constexpr float kPaceSmallScale = 0.1F;
constexpr float kPaceFullScale = 1.0F;

constexpr double kMillisecondsPerSecond = 1000.0;

[[nodiscard]] std::uint32_t SeedCell(float world) {
  return static_cast<std::uint32_t>(
      static_cast<std::int32_t>(std::lround(world * kSeedCellsPerWorldUnit)));
}

}  // namespace

float FlameHalfWidthRatio(const mapedit::FlameLook& look) {
  return kFlameHalfWidthPixels * look.width / (kFlameHeightPixels * look.height);
}

namespace {

// La demi-largeur du panneau, en hauteurs de flamme.
[[nodiscard]] float PanelHalfWidth(const mapedit::FlameLook& look) {
  return std::max(kFlamePanelHalfWidth, kFlamePanelHalfWidths * FlameHalfWidthRatio(look));
}

}  // namespace

std::array<glm::vec2, 4> FlamePanelPixels(float scale, const mapedit::FlameLook& look) {
  const float height = kFlameHeightPixels * scale * look.height;
  const float axis = kFlameAxisShiftPixels * scale;
  const float base = kFlameBaseDropPixels * scale;
  const float half_width = PanelHalfWidth(look);
  const float left = axis - half_width * height;
  const float right = axis + half_width * height;
  const float top = base - kFlamePanelAboveBase * height;
  const float bottom = base + kFlamePanelBelowBase * height;
  return {glm::vec2{left, top}, glm::vec2{right, top}, glm::vec2{right, bottom},
          glm::vec2{left, bottom}};
}

std::array<glm::vec2, 4> FlamePanelLocals(const mapedit::FlameLook& look) {
  const float half_width = PanelHalfWidth(look);
  return {glm::vec2{-half_width, kFlamePanelAboveBase}, glm::vec2{half_width, kFlamePanelAboveBase},
          glm::vec2{half_width, -kFlamePanelBelowBase},
          glm::vec2{-half_width, -kFlamePanelBelowBase}};
}

std::uint32_t FlameSeedAt(glm::vec3 anchor) {
  return (SeedCell(anchor.x) * kSeedWeightX + SeedCell(anchor.y) * kSeedWeightY +
          SeedCell(anchor.z) * kSeedWeightZ) &
         kSeedMask;
}

float FlamePace(float scale) {
  const float grown =
      std::clamp((scale - kPaceSmallScale) / (kPaceFullScale - kPaceSmallScale), 0.0F, 1.0F);
  return kPaceOfSmallestFlame + (1.0F - kPaceOfSmallestFlame) * grown;
}

LitFlames::Ember* LitFlames::Find(const BurningFlame& asked) {
  for (Ember& ember : embers_) {
    if (ember.bearer_id != asked.bearer_id) {
      continue;
    }
    // UNE FLAMME PORTÉE SE RECONNAÎT À SON PORTEUR, qui marche ; une flamme
    // posée, à sa place.
    if (asked.bearer_id != 0) {
      return &ember;
    }
    const glm::vec3 apart = ember.flame.anchor - asked.anchor;
    if (glm::dot(apart, apart) < kFlameSamePlaceWorld * kFlameSamePlaceWorld) {
      return &ember;
    }
  }
  return nullptr;
}

void LitFlames::Step(std::span<const BurningFlame> burning, std::uint32_t now_ms) {
  // Le premier passage ne rattrape rien : aucun instant ne le précède.
  const float elapsed_seconds =
      started_ ? static_cast<float>(static_cast<double>(now_ms - last_ms_) / kMillisecondsPerSecond)
               : 0.0F;
  started_ = true;
  last_ms_ = now_ms;

  for (Ember& ember : embers_) {
    ember.fed = false;
  }
  for (const BurningFlame& asked : burning) {
    Ember* ember = Find(asked);
    if (ember == nullptr) {
      // ELLE NAÎT ÉTEINTE, et prend.
      Ember born;
      born.bearer_id = asked.bearer_id;
      born.flame.seed = FlameSeedAt(asked.anchor);
      born.flame.strength = 0.0F;
      embers_.push_back(born);
      ember = &embers_.back();
    }
    ember->fed = true;
    ember->fed_ms = now_ms;
    ember->flame.anchor = asked.anchor;
    ember->flame.scale = asked.scale;
    ember->flame.fogged = asked.fogged;
    ember->flame.look = asked.look;
  }

  for (Ember& ember : embers_) {
    if (ember.fed) {
      ember.flame.strength =
          std::min(1.0F, ember.flame.strength + elapsed_seconds / kFlameKindleSeconds);
    } else if (ember.bearer_id != 0 || now_ms - ember.fed_ms > kFlameLingerMs) {
      ember.flame.strength -= elapsed_seconds / kFlameDieDownSeconds;
    }
  }
  std::erase_if(embers_,
                [](const Ember& ember) { return !ember.fed && ember.flame.strength <= 0.0F; });

  drawn_.clear();
  for (Ember& ember : embers_) {
    ember.flame.clock_seconds = static_cast<double>(now_ms) / kMillisecondsPerSecond *
                                static_cast<double>(FlamePace(ember.flame.scale));
    drawn_.push_back(ember.flame);
  }
}

void LitFlames::Clear() {
  embers_.clear();
  drawn_.clear();
  started_ = false;
}

void LitFlames::Shift(glm::vec3 world_delta) {
  for (Ember& ember : embers_) {
    ember.flame.anchor += world_delta;
  }
  for (DrawnFlame& flame : drawn_) {
    flame.anchor += world_delta;
  }
}

}  // namespace ro::render
