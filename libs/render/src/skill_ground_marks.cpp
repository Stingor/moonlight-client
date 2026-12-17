// CE QUE CHAQUE SORT FAIT AU SOL : le feu fond, le froid pose neige et glaçons, la
// terre et les chocs tassent. L'élément est celui que le serveur donne au sort ;
// les rayons, en cases, suivent son aire.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "ro/render/ground_marks.h"
#include "ro/render/terrain_mesh.h"

namespace ro::render {
namespace {

struct SkillRow {
  std::uint16_t skill_id = 0;
  SkillGroundMark mark;
};
// UNE PLUIE DE MÉTÉORES annonce chacun d'eux sur sa case avant qu'il ne touche,
// qu'il y ait quelqu'un dessous ou non : c'est la case visée qui porte sa marque.
constexpr std::uint32_t kMeteorFallMs = 700;
constexpr std::uint32_t kSlowMeteorFallMs = 1000;
// Et les rochers de Violent Quake, les fleurs de All Bloom.
constexpr std::uint32_t kRockRiseMs = 300;

// Triée par compétence.
constexpr auto kSkillMarks = std::to_array<SkillRow>({
    {14, {GroundMarkKind::kIce, 0.9F, 0.0F}},
    {15, {GroundMarkKind::kIce, 1.0F, 0.0F}},
    {17, {GroundMarkKind::kMelt, 1.6F, 0.0F}},
    {18, {GroundMarkKind::kMelt, 0.9F, 0.0F}},
    {19, {GroundMarkKind::kMelt, 1.2F, 0.0F}},
    {80, {GroundMarkKind::kMelt, 1.6F, 1.6F}},
    {81, {GroundMarkKind::kMelt, 1.4F, 0.0F}},
    {83, {GroundMarkKind::kMelt, 0.0F, 2.6F, kMeteorFallMs}},
    {86, {GroundMarkKind::kIce, 1.3F, 0.0F}},
    {88, {GroundMarkKind::kIce, 1.2F, 0.0F}},
    {89, {GroundMarkKind::kFrost, 0.0F, 5.5F}},
    {90, {GroundMarkKind::kPress, 1.3F, 0.0F}},
    {91, {GroundMarkKind::kPress, 1.2F, 2.8F}},
    {116, {GroundMarkKind::kPress, 1.6F, 0.0F}},
    {121, {GroundMarkKind::kIce, 1.4F, 0.0F}},
    {123, {GroundMarkKind::kMelt, 2.0F, 0.0F}},
    {229, {GroundMarkKind::kMelt, 1.2F, 1.5F}},
    {285, {GroundMarkKind::kMelt, 0.0F, 3.5F}},
    {534, {GroundMarkKind::kMelt, 1.2F, 0.0F}},
    {535, {GroundMarkKind::kMelt, 1.0F, 2.5F}},
    {536, {GroundMarkKind::kMelt, 2.0F, 0.0F}},
    {537, {GroundMarkKind::kIce, 1.0F, 0.0F}},
    {539, {GroundMarkKind::kIce, 1.6F, 0.0F}},
    {769, {GroundMarkKind::kMelt, 0.0F, 2.6F, kSlowMeteorFallMs}},
    {1006, {GroundMarkKind::kMelt, 1.2F, 0.0F}},
    {2008, {GroundMarkKind::kMelt, 1.4F, 4.0F}},
    {2203, {GroundMarkKind::kFrost, 0.0F, 5.0F}},
    {2204, {GroundMarkKind::kIce, 1.4F, 0.0F}},
    {2211, {GroundMarkKind::kMelt, 3.2F, 0.0F}},
    {2212, {GroundMarkKind::kMelt, 1.8F, 0.0F}},
    {2213, {GroundMarkKind::kMelt, 4.0F, 5.0F}},
    {2216, {GroundMarkKind::kPress, 1.4F, 0.0F}},
    {2218, {GroundMarkKind::kMelt, 1.4F, 0.0F}},
    {2219, {GroundMarkKind::kIce, 1.2F, 0.0F}},
    {2221, {GroundMarkKind::kPress, 1.4F, 0.0F}},
    {2225, {GroundMarkKind::kMelt, 1.2F, 0.0F}},
    {2227, {GroundMarkKind::kIce, 1.0F, 0.0F}},
    {2228, {GroundMarkKind::kPress, 1.0F, 0.0F}},
    {2249, {GroundMarkKind::kMelt, 2.0F, 0.0F}},
    {2250, {GroundMarkKind::kIce, 1.4F, 0.0F}},
    {2253, {GroundMarkKind::kMelt, 2.0F, 0.0F}},
    {2254, {GroundMarkKind::kIce, 1.6F, 0.0F}},
    {2260, {GroundMarkKind::kIce, 1.2F, 0.0F}},
    {2443, {GroundMarkKind::kMelt, 1.0F, 0.0F}},
    {2446, {GroundMarkKind::kPress, 1.3F, 3.0F}},
    {2447, {GroundMarkKind::kFrost, 0.0F, 4.0F}},
    {2452, {GroundMarkKind::kMelt, 0.0F, 3.0F}},
    {2485, {GroundMarkKind::kMelt, 1.2F, 2.0F}},
    {5004, {GroundMarkKind::kIce, 1.2F, 0.0F}},
    {5028, {GroundMarkKind::kPress, 0.0F, 2.4F, kMeteorFallMs}},
    {5042, {GroundMarkKind::kPress, 0.0F, 2.4F, kMeteorFallMs}},
    {5216, {GroundMarkKind::kFrost, 0.0F, 4.5F}},
    {5218, {GroundMarkKind::kPress, 0.0F, 0.0F}},
    {5219, {GroundMarkKind::kPress, 0.0F, 2.2F, kRockRiseMs}},
    {5221, {GroundMarkKind::kPress, 1.4F, 4.0F}},
    {5222, {GroundMarkKind::kMelt, 1.6F, 5.0F}},
    {5223, {GroundMarkKind::kMelt, 0.0F, 2.4F, kRockRiseMs}},
    {5224, {GroundMarkKind::kMelt, 0.0F, 3.6F, kRockRiseMs}},
    {5226, {GroundMarkKind::kIce, 1.6F, 0.0F}},
    {5229, {GroundMarkKind::kMelt, 1.4F, 4.0F}},
    {5233, {GroundMarkKind::kPress, 2.4F, 0.0F}},
    {5235, {GroundMarkKind::kMelt, 1.2F, 0.0F}},
    {5236, {GroundMarkKind::kMelt, 2.6F, 0.0F}},
    {5237, {GroundMarkKind::kIce, 1.6F, 0.0F}},
    {5335, {GroundMarkKind::kMelt, 1.6F, 0.0F}},
    {5369, {GroundMarkKind::kFrost, 0.0F, 5.0F}},
    {5372, {GroundMarkKind::kMelt, 1.4F, 3.5F}},
    {5373, {GroundMarkKind::kPress, 1.4F, 4.0F}},
    {5389, {GroundMarkKind::kMelt, 2.2F, 0.0F}},
    {5390, {GroundMarkKind::kIce, 2.0F, 0.0F}},
    {5392, {GroundMarkKind::kPress, 2.0F, 0.0F}},
    {5455, {GroundMarkKind::kMelt, 0.0F, 2.6F}},
    {5457, {GroundMarkKind::kFrost, 0.0F, 4.5F}},
    {5458, {GroundMarkKind::kPress, 1.6F, 4.0F}},
    {5488, {GroundMarkKind::kMelt, 2.6F, 0.0F}},
    {5489, {GroundMarkKind::kIce, 2.0F, 0.0F}},
    {5491, {GroundMarkKind::kPress, 2.0F, 0.0F}},
});

// Un sort que la table ignore : un choc sous la cible.
constexpr float kPlainStruckCells = 0.7F;

// Les unités qui brûlent : Fire Wall, Fire Pillar allumé, Volcano, Demonstration,
// Kaensin, Fire Walk, Warmer, Demonic Fire, Fire Insignia, Lava Slide, Flame Cross, Fire Rain,
// All Bloom, Floral Flare Road et Conflagration. Triées.
constexpr std::array<std::uint32_t, 15> kBurningUnits = {
    0x7F, 0x88, 0x9A, 0xB1, 0xBD, 0xDC, 0xE4, 0xE7, 0xF1, 0xF6, 0xFF, 0x105, 0x10F, 0x111, 0x11C};

// Combien de glaçons par case carrée d'une neige posée, et au plus.
constexpr float kIcePerSquareCell = 0.22F;
constexpr std::size_t kMostIce = 26;
// Une neige de sort tombe pendant ce temps, et ses glaçons avec elle.
constexpr std::uint32_t kIceFallMs = 3800;

// Un tirage de zéro à un, d'une graine qu'il fait avancer.
float Draw(std::uint32_t& state) {
  state = state * 747796405U + 2891336453U;
  const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
  return static_cast<float>((word >> 22U ^ word) >> 8U) / 16777216.0F;
}

void LayIce(std::size_t count, float spread, glm::vec2 place, std::uint32_t born_ms,
            std::uint32_t spell_ms, std::uint32_t& state, GroundMarks& into) {
  for (std::size_t index = 0; index < count; ++index) {
    const float angle = Draw(state) * 2.0F * std::numbers::pi_v<float>;
    const float away = std::sqrt(Draw(state)) * spread;
    const float size = std::lerp(0.9F, 2.4F, Draw(state));
    into.Add(GroundMark{.kind = GroundMarkKind::kIce,
                        .place = place + glm::vec2(std::cos(angle), std::sin(angle)) * away,
                        .turn = Draw(state) * 2.0F * std::numbers::pi_v<float>,
                        .half_size = glm::vec2(size, size * std::lerp(0.6F, 0.95F, Draw(state))),
                        .born_ms = born_ms + static_cast<std::uint32_t>(
                                                 Draw(state) * static_cast<float>(spell_ms))});
  }
}

}  // namespace

SkillGroundMark SkillGroundMarkOf(std::uint16_t skill_id) noexcept {
  const auto row = std::ranges::lower_bound(kSkillMarks, skill_id, {}, &SkillRow::skill_id);
  return row != kSkillMarks.end() && row->skill_id == skill_id
             ? row->mark
             : SkillGroundMark{.struck_cells = kPlainStruckCells};
}

bool GroundUnitBurns(std::uint32_t unit_id) noexcept {
  return std::ranges::binary_search(kBurningUnits, unit_id);
}

void LaySkillMark(GroundMarkKind kind, float radius_cells, glm::vec2 place, std::uint32_t born_ms,
                  std::uint32_t seed, GroundMarks& into) {
  if (radius_cells <= 0.0F) {
    return;
  }
  const float radius = radius_cells * kWorldUnitsPerCell;
  std::uint32_t state = seed;
  if (kind == GroundMarkKind::kIce) {
    LayIce(2 + static_cast<std::size_t>(radius_cells), radius, place, born_ms, 0, state, into);
    return;
  }
  into.Add(GroundMark{.kind = kind,
                      .place = place,
                      .turn = Draw(state) * 2.0F * std::numbers::pi_v<float>,
                      .half_size = glm::vec2(radius),
                      .born_ms = born_ms});
  if (kind == GroundMarkKind::kFrost) {
    const float wanted =
        kIcePerSquareCell * radius_cells * radius_cells * std::numbers::pi_v<float>;
    LayIce(std::min(static_cast<std::size_t>(wanted), kMostIce), radius * 0.85F, place, born_ms,
           kIceFallMs, state, into);
  }
}

}  // namespace ro::render
