#include "game/pvp_rank_news.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>

#include "ro/core/i18n.h"
#include "ro/sim/pvp_rank.h"

namespace moonclient {

std::vector<InterfaceSoundFile> AnnouncePvpRankChange(ro::sim::World& world, std::uint32_t now_ms) {
  const std::optional<ro::sim::PvpRankChange> change = world.pvp_standing().TakeRankChange();
  if (!change.has_value()) {
    return {};
  }
  constexpr std::size_t kLineCapacity = 256;
  std::array<char, kLineCapacity> line{};
  switch (ro::sim::NewsOf(*change)) {
    case ro::sim::PvpRankNews::kRoseIntoTop:
      std::snprintf(line.data(), line.size(),
                    ro::core::Tr("Félicitations ! Le rang de %s monte à %d."),
                    world.player_name().c_str(), change->current);
      break;
    case ro::sim::PvpRankNews::kFellOutOfTop:
      std::snprintf(line.data(), line.size(), ro::core::Tr("Dommage ! Le rang de %s descend à %d."),
                    world.player_name().c_str(), change->current);
      break;
    case ro::sim::PvpRankNews::kNone:
      break;
  }
  if (line[0] != '\0') {
    world.RecordChat(ro::sim::ChatKind::kServer, 0, line.data(), now_ms, kPvpRankNewsColor);
  }
  return {NumberChangeSoundFile()};
}

}  // namespace moonclient
