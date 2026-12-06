#include "items/armory_look_tiers.h"

#include <string>
#include <string_view>

#include "ro/core/i18n.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// Ce que rapporte le succès : son score, et le titre qu'il donne. Un score nul
// ne se dit pas.
[[nodiscard]] std::string RewardOf(const ro::vfs::AchievementInfo& info,
                                   const ro::render::TitleTable* titles) {
  const std::string score = std::to_string(info.score);
  const std::string_view title =
      ro::vfs::AchievementInfo::Grants(info.reward_title) && titles != nullptr
          ? titles->Find(*info.reward_title)
          : std::string_view();
  if (!title.empty() && info.score > 0) {
    return BracesFilled(Tr("{} points, et le titre « {} »"), {score, std::string(title)});
  }
  if (!title.empty()) {
    return BracesFilled(Tr("Le titre « {} »"), {std::string(title)});
  }
  if (info.score <= 0) {
    return {};
  }
  return BracesFilled(Tr("{} points"), {score});
}

}  // namespace

std::vector<ArmoryLookTier> ArmoryLookTiersOf(const ro::vfs::AchievementCatalog* achievements,
                                              const ro::render::TitleTable* titles,
                                              std::span<const std::uint32_t> achievement_ids) {
  std::vector<ArmoryLookTier> tiers;
  if (achievements == nullptr) {
    return tiers;
  }
  for (const std::uint32_t achievement_id : achievement_ids) {
    const ro::vfs::AchievementInfo* const info = achievements->Find(achievement_id);
    if (info == nullptr || info->objectives.empty() || info->objectives.front().target == 0) {
      continue;
    }
    tiers.push_back(ArmoryLookTier{.threshold = static_cast<int>(info->objectives.front().target),
                                   .name = info->name,
                                   .reward = RewardOf(*info, titles)});
  }
  return tiers;
}

}  // namespace moonclient
