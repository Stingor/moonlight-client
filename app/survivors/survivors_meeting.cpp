#include "survivors/survivors_meeting.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>

#include "ro/sim/survivors_terrain.h"

#include "survivors/survivors_book.h"

namespace moonclient {
namespace {

// Assez de morceaux pour que la recherche à cheval sur leurs bords ne les
// régénère pas sans cesse.
constexpr std::int32_t kSearchCacheSideChunks = 4;

[[nodiscard]] constexpr std::int64_t Squared(std::int64_t value) noexcept { return value * value; }

// LE MILIEU DE LA PIÈCE de clé `piece_key` la plus proche de la case
// (`wanted_x`, `wanted_y`), à kMeetingSearchCells au plus ; la première posée
// à égalité. Les milieux se comptent en demi-cases, pour qu'une emprise paire
// tombe juste.
[[nodiscard]] std::optional<ro::sim::FieldPoint> PieceCentreNear(
    const ro::sim::TerrainRule& terrain, std::uint64_t run_seed, std::int32_t wanted_x,
    std::int32_t wanted_y, std::string_view piece_key) {
  const ro::sim::TerrainPieceRule* piece_rule = nullptr;
  for (const ro::sim::TerrainPieceRule& piece : terrain.pieces) {
    if (piece_key == piece.key) piece_rule = &piece;
  }
  if (piece_rule == nullptr) return std::nullopt;
  const std::int64_t wanted_x2 = 2 * std::int64_t{wanted_x} + 1;
  const std::int64_t wanted_y2 = 2 * std::int64_t{wanted_y} + 1;
  const std::int64_t reach2 = 2 * std::int64_t{kMeetingSearchCells};
  std::optional<ro::sim::FieldPoint> nearest;
  std::int64_t nearest_squared = 0;
  for (std::int32_t chunk_y = ro::sim::TerrainChunkOf(wanted_y - kMeetingSearchCells);
       chunk_y <= ro::sim::TerrainChunkOf(wanted_y + kMeetingSearchCells); ++chunk_y) {
    for (std::int32_t chunk_x = ro::sim::TerrainChunkOf(wanted_x - kMeetingSearchCells);
         chunk_x <= ro::sim::TerrainChunkOf(wanted_x + kMeetingSearchCells); ++chunk_x) {
      const ro::sim::TerrainChunk chunk =
          ro::sim::GenerateTerrainChunk(terrain, run_seed, chunk_x, chunk_y);
      for (const ro::sim::PlacedPiece& placed : chunk.pieces) {
        if (placed.piece_id != piece_rule->piece_id) continue;
        const ro::sim::FootprintSize size = ro::sim::FootprintSizeOf(*piece_rule, placed.quarter);
        const std::int64_t centre_x2 = 2 * std::int64_t{placed.x} + size.width;
        const std::int64_t centre_y2 = 2 * std::int64_t{placed.y} + size.height;
        const std::int64_t squared =
            Squared(centre_x2 - wanted_x2) + Squared(centre_y2 - wanted_y2);
        if (squared > Squared(reach2)) continue;
        if (nearest.has_value() && squared >= nearest_squared) continue;
        nearest = ro::sim::FieldPoint{
            .x = static_cast<std::int32_t>(centre_x2 * ro::sim::kSubunitsPerCell / 2),
            .y = static_cast<std::int32_t>(centre_y2 * ro::sim::kSubunitsPerCell / 2)};
        nearest_squared = squared;
      }
    }
  }
  return nearest;
}

}  // namespace

const SurvivorsMeetingRule* MeetingOfClass(std::string_view class_key) noexcept {
  const auto found =
      std::ranges::find(kShippedMeetings, class_key, &SurvivorsMeetingRule::class_key);
  return found != kShippedMeetings.end() ? &*found : nullptr;
}

const ro::sim::ClassRule* ClassAwaitingMeeting(const ro::sim::SurvivorsRules& rules,
                                               const ro::sim::ArenaRule& arena,
                                               const SurvivorsRunBoard& board,
                                               const SurvivorsSave& save) {
  if (board.kind != SurvivorsBoardKind::kFree || board.coop) return nullptr;
  const auto awaiting = std::ranges::find_if(rules.classes, [&](const ro::sim::ClassRule& rule) {
    const SurvivorsMeetingRule* meeting = MeetingOfClass(rule.key);
    return meeting != nullptr && std::string_view(arena.key) == meeting->arena_key &&
           ClassUnlockFeat(rule) == meeting->feat_key && !ClassUnlocked(rules, rule, save);
  });
  return awaiting != rules.classes.end() ? &*awaiting : nullptr;
}

std::optional<ro::sim::FieldPoint> MeetingPlaceOf(const ro::sim::SurvivorsGround& ground,
                                                  ro::sim::FieldPoint start,
                                                  const SurvivorsMeetingRule& meeting) {
  if (ground.rule() == nullptr) return std::nullopt;
  const ro::sim::SurvivorsGround asked = ro::sim::SurvivorsGround::Generated(
      *ground.rule(), ground.run_seed(), kSearchCacheSideChunks);
  const std::int32_t wanted_x = start.x / ro::sim::kSubunitsPerCell + meeting.east_cells;
  const std::int32_t wanted_y = start.y / ro::sim::kSubunitsPerCell + meeting.north_cells;
  if (!meeting.piece_key.empty()) {
    return PieceCentreNear(*ground.rule(), ground.run_seed(), wanted_x, wanted_y,
                           meeting.piece_key);
  }
  std::optional<ro::sim::FieldPoint> nearest;
  std::int64_t nearest_squared = 0;
  // Par anneaux croissants : un anneau plus loin que la meilleure case trouvée
  // ne peut plus en donner de plus proche.
  for (std::int32_t ring = 0; ring <= kMeetingSearchCells; ++ring) {
    if (nearest.has_value() && Squared(ring) > nearest_squared) break;
    for (std::int32_t east = -ring; east <= ring; ++east) {
      for (std::int32_t north = -ring; north <= ring; ++north) {
        if (std::max(std::abs(east), std::abs(north)) != ring) continue;
        if (!asked.Passable(wanted_x + east, wanted_y + north)) continue;
        const std::int64_t squared = Squared(east) + Squared(north);
        if (nearest.has_value() && squared >= nearest_squared) continue;
        nearest = ro::sim::CellCenter(wanted_x + east, wanted_y + north);
        nearest_squared = squared;
      }
    }
  }
  return nearest;
}

void SurvivorsMeeting::Place(ro::sim::FieldPoint at, std::uint64_t leaves_at_run_ms,
                             std::uint32_t zeny_wanted, std::int32_t reach_cells,
                             std::uint64_t hold_ms) noexcept {
  at_ = at;
  met_ms_.reset();
  left_ms_.reset();
  near_since_ms_.reset();
  leaves_at_run_ms_ = leaves_at_run_ms;
  zeny_wanted_ = zeny_wanted;
  reach_cells_ = reach_cells > 0 ? reach_cells : kMeetingReachCells;
  hold_ms_ = hold_ms;
}

bool SurvivorsMeeting::Follow(ro::sim::FieldPoint hero, std::uint64_t run_ms, std::uint64_t now_ms,
                              std::uint32_t hero_zeny) noexcept {
  if (!at_.has_value() || met_ms_.has_value() || left_ms_.has_value()) return false;
  if (leaves_at_run_ms_ != 0 && run_ms >= leaves_at_run_ms_) {
    left_ms_ = now_ms;
    return false;
  }
  if (ro::sim::DistanceSquared(hero, *at_) > Squared(ro::sim::Cells(reach_cells_))) {
    near_since_ms_.reset();
    return false;
  }
  // Sans la somme, il attend : le héros peut revenir avec.
  if (hero_zeny < zeny_wanted_) return false;
  if (!near_since_ms_.has_value()) near_since_ms_ = now_ms;
  if (now_ms - *near_since_ms_ < hold_ms_) return false;
  met_ms_ = now_ms;
  return true;
}

std::optional<ro::sim::FieldPoint> SurvivorsMeeting::waiting_at() const noexcept {
  return met_ms_.has_value() || left_ms_.has_value() ? std::nullopt : at_;
}

std::optional<SurvivorsMeetingBody> SurvivorsMeeting::BodyAt(std::uint64_t now_ms) const noexcept {
  if (!at_.has_value()) return std::nullopt;
  const std::optional<std::uint64_t> gone_ms = met_ms_.has_value() ? met_ms_ : left_ms_;
  if (!gone_ms.has_value()) return SurvivorsMeetingBody{.at = *at_};
  const std::uint64_t elapsed_ms = now_ms > *gone_ms ? now_ms - *gone_ms : 0;
  if (elapsed_ms >= kMeetingFarewellMs) return std::nullopt;
  return SurvivorsMeetingBody{
      .at = *at_,
      .opacity = 1.0F - static_cast<float>(elapsed_ms) / static_cast<float>(kMeetingFarewellMs)};
}

bool SurvivorsMeeting::TellingAt(std::uint64_t now_ms) const noexcept {
  return met_ms_.has_value() && now_ms < *met_ms_ + kMeetingNoticeMs;
}

}  // namespace moonclient
