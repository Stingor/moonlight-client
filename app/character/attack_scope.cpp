#include "character/attack_scope.h"

#include <string_view>
#include <vector>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

// Les bits `BF_*` du serveur, à la lettre.
constexpr std::int32_t kAttackWeapon = 0x0001;
constexpr std::int32_t kAttackMagic = 0x0002;
constexpr std::int32_t kAttackMisc = 0x0004;
constexpr std::int32_t kAttackNatures = kAttackWeapon | kAttackMagic | kAttackMisc;
constexpr std::int32_t kAttackShort = 0x0010;
constexpr std::int32_t kAttackLong = 0x0040;
constexpr std::int32_t kAttackRanges = kAttackShort | kAttackLong;
constexpr std::int32_t kAttackSkill = 0x0100;
constexpr std::int32_t kAttackNormal = 0x0200;
constexpr std::int32_t kAttackKinds = kAttackSkill | kAttackNormal;

}  // namespace

std::string AttackScopeText(std::int32_t attack_flag) {
  if ((attack_flag & kAttackNatures) == 0) {
    attack_flag |= kAttackWeapon;
  }
  std::vector<std::string_view> parts;
  if ((attack_flag & kAttackNatures) != kAttackNatures) {
    if ((attack_flag & kAttackWeapon) != 0) {
      parts.emplace_back(ro::core::Tr("physique"));
    }
    if ((attack_flag & kAttackMagic) != 0) {
      parts.emplace_back(ro::core::Tr("magique"));
    }
    if ((attack_flag & kAttackMisc) != 0) {
      parts.emplace_back(ro::core::Tr("divers"));
    }
  }
  if ((attack_flag & kAttackRanges) == kAttackShort) {
    parts.emplace_back(ro::core::Tr("mêlée"));
  } else if ((attack_flag & kAttackRanges) == kAttackLong) {
    parts.emplace_back(ro::core::Tr("distance"));
  }
  if ((attack_flag & kAttackKinds) == kAttackNormal) {
    parts.emplace_back(ro::core::Tr("coups normaux"));
  } else if ((attack_flag & kAttackKinds) == kAttackSkill) {
    parts.emplace_back(ro::core::Tr("skills"));
  }
  std::string scope;
  for (const std::string_view part : parts) {
    scope += scope.empty() ? " (" : ", ";
    scope += part;
  }
  return scope.empty() ? scope : scope + ")";
}

}  // namespace moonclient
