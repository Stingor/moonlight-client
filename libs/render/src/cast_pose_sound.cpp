#include "ro/render/cast_pose_sound.h"

#include <algorithm>
#include <array>

namespace ro::render {
namespace {

struct CastPoseSoundEntry {
  std::uint32_t skill_id = 0;
  std::string_view sound;
};

constexpr std::array kCastPoseSounds = std::to_array<CastPoseSoundEntry>({
    {2352, "effect\\달빛세레나데.wav"},  // WA_MOONLIT_SERENADE
    {2419, "effect\\나락의노래.wav"},    // WM_POEMOFNETHERWORLD
    {2431, "effect\\레라드의이슬.wav"},  // WM_LERADS_DEW
});

}  // namespace

std::string_view CastPoseSound(std::uint32_t skill_id) {
  const auto found = std::ranges::find(kCastPoseSounds, skill_id, &CastPoseSoundEntry::skill_id);
  return found == kCastPoseSounds.end() ? std::string_view() : found->sound;
}

}  // namespace ro::render
