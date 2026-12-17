#include "world/ground_mark_sources.h"

#include <algorithm>

#include "ro/sim/world.h"

namespace moonclient {
namespace {

// Une unité qui brûle redit sa fonte à cet intervalle, bien avant que la marque ne
// s'efface.
constexpr std::uint32_t kBurnAgainMs = 8000;
constexpr float kBurningCells = 1.1F;
// Un sort plus vieux que cela, à l'arrivée sur une carte, n'y marque plus rien.
constexpr std::uint32_t kTooOldMs = 4000;

glm::vec2 PlaceOf(const MapStage& stage, float cell_x, float cell_y) {
  const std::array<float, 3> ground = GroundPositionAt(stage, cell_x, cell_y);
  return {ground[0], ground[2]};
}

// Ce qu'un sort laisse là où il n'y a pas de neige : le froid seul.
bool ShowsWithoutSnow(ro::render::GroundMarkKind kind) {
  return kind == ro::render::GroundMarkKind::kIce || kind == ro::render::GroundMarkKind::kFrost;
}

}  // namespace

void GroundMarkSources::Forget() {
  steps_.Clear();
  laid_ms_.clear();
  burned_ms_.clear();
}

void GroundMarkSources::Notice(const ro::sim::World& world, ro::sim::WalkPlanner& planner,
                               const MapStage& stage,
                               std::span<const ro::render::DrawnActor> bodies, bool snow_lies,
                               std::uint32_t now_ms, ro::render::GroundMarks& marks) {
  if (snow_lies) {
    steps_.Update(bodies, now_ms, marks);
  } else {
    steps_.Clear();
  }

  for (const ro::sim::RecordedStrike& taken : strikes_.Take(world.strikes())) {
    const ro::sim::Strike& strike = taken.strike;
    if (strike.skill_id == 0 || strike.started_ms + kTooOldMs < now_ms) {
      continue;
    }
    const ro::render::SkillGroundMark mark = ro::render::SkillGroundMarkOf(strike.skill_id);
    if (!snow_lies && !ShowsWithoutSnow(mark.kind)) {
      continue;
    }
    glm::vec2 place(0.0F);
    if (strike.struck_unit_cell.has_value()) {
      place = PlaceOf(stage, static_cast<float>(strike.struck_unit_cell->x),
                      static_cast<float>(strike.struck_unit_cell->y));
    } else if (const ro::sim::Actor* target = world.Find(strike.target); target != nullptr) {
      const ro::sim::FractionalCell cell =
          ro::sim::InterpolatedCell(*target, planner.PathFor(*target), now_ms);
      place = PlaceOf(stage, cell.x, cell.y);
    } else {
      continue;
    }
    ro::render::LaySkillMark(mark.kind, mark.struck_cells, place,
                             strike.started_ms + strike.attack_motion_ms,
                             strike.target ^ strike.started_ms, marks);
  }

  const auto lay = [&](std::uint32_t caster_id, const ro::sim::GroundSkillUse& use) {
    const ro::render::SkillGroundMark mark = ro::render::SkillGroundMarkOf(use.skill_id);
    if (use.started_ms + kTooOldMs < now_ms || (!snow_lies && !ShowsWithoutSnow(mark.kind))) {
      return;
    }
    ro::render::LaySkillMark(
        mark.kind, mark.aimed_cells,
        PlaceOf(stage, static_cast<float>(use.cell.x), static_cast<float>(use.cell.y)),
        use.started_ms + mark.aimed_delay_ms, caster_id ^ use.started_ms, marks);
  };
  for (const auto& [id, actor] : world.actors()) {
    if (!actor.ground_skill.has_value()) {
      continue;
    }
    const auto [shown, fresh] = laid_ms_.try_emplace(id, actor.ground_skill->started_ms);
    if (fresh || shown->second != actor.ground_skill->started_ms) {
      shown->second = actor.ground_skill->started_ms;
      lay(id, *actor.ground_skill);
    }
  }
  for (const ro::sim::UnseenGroundSkill& unseen :
       unseen_skills_.Take(world.unseen_ground_skills())) {
    lay(unseen.caster_id, unseen.use);
  }

  std::erase_if(burned_ms_,
                [&world](const auto& kept) { return !world.skill_units().contains(kept.first); });
  if (!snow_lies) {
    return;
  }
  for (const auto& [id, unit] : world.skill_units()) {
    if (!ro::render::GroundUnitBurns(unit.unit_id)) {
      continue;
    }
    const auto [burned, fresh] = burned_ms_.try_emplace(id, now_ms);
    if (fresh || now_ms - burned->second >= kBurnAgainMs) {
      burned->second = now_ms;
      ro::render::LaySkillMark(
          ro::render::GroundMarkKind::kMelt, kBurningCells,
          PlaceOf(stage, static_cast<float>(unit.cell.x), static_cast<float>(unit.cell.y)), now_ms,
          id, marks);
    }
  }
}

}  // namespace moonclient
