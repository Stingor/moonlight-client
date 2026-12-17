#include "world/ground_mark_sources.h"

#include <algorithm>
#include <array>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "ro/render/terrain_mesh.h"
#include "ro/sim/world.h"

namespace moonclient {
namespace {

// Une unité qui brûle redit sa fonte à cet intervalle, bien avant que la marque ne
// s'efface.
constexpr std::uint32_t kBurnAgainMs = 8000;
constexpr float kBurningCells = 1.1F;
// Un sort plus vieux que cela, à l'arrivée sur une carte, n'y marque plus rien.
constexpr std::uint32_t kTooOldMs = 4000;

// Sans la hauteur, qui coûte et ne sert pas ici.
glm::vec2 PlaceOf(const MapStage& stage, float cell_x, float cell_y) {
  const std::array<float, 3> ground = ro::render::CellPositionAt(stage.scene.gnd, cell_x, cell_y);
  return {ground[0], ground[2]};
}

// Ce qu'un sort laisse là où il n'y a pas de neige : le froid seul.
bool ShowsWithoutSnow(ro::render::GroundMarkKind kind) {
  return kind == ro::render::GroundMarkKind::kIce || kind == ro::render::GroundMarkKind::kFrost;
}

// LES MARQUES DÉJÀ AU SOL, par carreau : de quoi savoir s'il y en a une pareille tout
// près sans les relire toutes.
class MarkIndex {
 public:
  explicit MarkIndex(const ro::render::GroundMarks& marks) {
    for (const ro::render::GroundMark& mark : marks.all()) {
      tiles_[KeyOf(mark.kind, TileOf(mark.place))].push_back(mark.place);
    }
  }
  // Vrai si une marque de cette sorte est à moins de `reach` de là, ou de `kSameMark`.
  [[nodiscard]] bool Near(ro::render::GroundMarkKind kind, glm::vec2 place,
                          float reach = 0.0F) const {
    const float within = std::max(reach, kSameMark);
    const glm::ivec2 first = TileOf(place - within);
    const glm::ivec2 last = TileOf(place + within);
    for (int row = first.y; row <= last.y; ++row) {
      for (int column = first.x; column <= last.x; ++column) {
        const auto found = tiles_.find(KeyOf(kind, {column, row}));
        if (found != tiles_.end() &&
            std::ranges::any_of(found->second, [place, within](const glm::vec2& other) {
              return glm::distance(other, place) < within;
            })) {
          return true;
        }
      }
    }
    return false;
  }

 private:
  // Les deux tiers d'une case.
  static constexpr float kSameMark = ro::render::kWorldUnitsPerCell * 0.66F;
  static glm::ivec2 TileOf(glm::vec2 place) { return {glm::floor(place / kSameMark)}; }
  static std::uint64_t KeyOf(ro::render::GroundMarkKind kind, glm::ivec2 tile) {
    constexpr std::uint64_t kTileMask = 0xFFFFFF;
    constexpr unsigned kTileBits = 24;
    return (static_cast<std::uint64_t>(kind) << (2 * kTileBits)) |
           ((static_cast<std::uint64_t>(tile.x) & kTileMask) << kTileBits) |
           (static_cast<std::uint64_t>(tile.y) & kTileMask);
  }
  std::unordered_map<std::uint64_t, std::vector<glm::vec2>> tiles_;
};

// Les huit directions du serveur, en cases : du nord, en tournant vers l'ouest.
constexpr std::array<std::array<float, 2>, 8> kDirectionCells = {{{0.0F, 1.0F},
                                                                  {-1.0F, 1.0F},
                                                                  {-1.0F, 0.0F},
                                                                  {-1.0F, -1.0F},
                                                                  {0.0F, -1.0F},
                                                                  {1.0F, -1.0F},
                                                                  {1.0F, 0.0F},
                                                                  {1.0F, 1.0F}}};

}  // namespace

void GroundMarkSources::LearnFeet(const ro::sim::World& world,
                                  std::span<const ro::render::DrawnActor> bodies,
                                  std::span<const std::uint32_t> ids) {
  for (std::size_t rank = 0; rank < std::min(bodies.size(), ids.size()); ++rank) {
    const ro::sim::Actor* actor = world.Find(ids[rank]);
    if (actor == nullptr || bodies[rank].actor == nullptr || bodies[rank].actor->quads.empty()) {
      continue;
    }
    const auto look = static_cast<std::uint16_t>(actor->look.job);
    // ⚠ VU EN L'AIR, il se relit : un corps qui sautait finit par se poser.
    const auto known = feet_.find(look);
    if (known == feet_.end() || known->second.airborne) {
      feet_.insert_or_assign(look, ro::render::FootOf(bodies[rank]));
    }
  }
}

void GroundMarkSources::Recall(std::vector<ro::sim::RememberedMark>& told_marks,
                               const MapStage& stage, bool snow_lies, bool give_up,
                               ro::render::GroundMarks& marks) const {
  std::vector<ro::sim::RememberedMark> waiting;
  const MarkIndex seen(marks);
  std::set<std::tuple<ro::sim::RememberedMarkKind, std::int16_t, std::int16_t>> laid;
  for (const ro::sim::RememberedMark& told : told_marks) {
    const auto cell_x = static_cast<float>(told.cell_x);
    const auto cell_y = static_cast<float>(told.cell_y);
    // LA MÊME TRACE REDITE : deux envois peuvent se suivre à l'arrivée.
    if (!laid.insert({told.kind, told.cell_x, told.cell_y}).second) {
      continue;
    }
    const glm::vec2 place = PlaceOf(stage, cell_x, cell_y);
    if (told.kind == ro::sim::RememberedMarkKind::kStep) {
      const auto known = feet_.find(told.subject);
      if (known == feet_.end() && !give_up) {
        waiting.push_back(told);
        continue;
      }
      const ro::render::Foot foot = known != feet_.end() ? known->second : ro::render::Foot{};
      const std::array<float, 2>& toward = kDirectionCells[told.direction % kDirectionCells.size()];
      const glm::vec2 stride = PlaceOf(stage, cell_x + toward[0], cell_y + toward[1]) - place;
      if (!snow_lies || foot.airborne || glm::length(stride) <= 0.0F ||
          seen.Near(ro::render::GroundMarkKind::kPress, place)) {
        continue;
      }
      ro::render::LayRememberedStep(foot, place, glm::normalize(stride), told.born_ms, marks);
      continue;
    }
    const bool aimed = told.kind == ro::sim::RememberedMarkKind::kAimedSkill;
    const ro::render::SkillGroundMark mark = ro::render::SkillGroundMarkOf(told.subject);
    const float radius_cells = aimed ? mark.aimed_cells : mark.struck_cells;
    // Des glaçons se dispersent dans tout le rayon du sort.
    const float reach = mark.kind == ro::render::GroundMarkKind::kIce
                            ? radius_cells * ro::render::kWorldUnitsPerCell
                            : 0.0F;
    if ((!snow_lies && !ShowsWithoutSnow(mark.kind)) || seen.Near(mark.kind, place, reach)) {
      continue;
    }
    const auto seed = static_cast<std::uint32_t>(told.cell_x) * 65537U ^
                      static_cast<std::uint32_t>(told.cell_y) * 257U ^ told.subject;
    ro::render::LaySkillMark(mark.kind, radius_cells, place,
                             told.born_ms + (aimed ? mark.aimed_delay_ms : 0U), seed, marks);
  }
  told_marks = std::move(waiting);
}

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
