// Les verbes du staff qui partent au serveur. Voir l'en-tête.

#include "world/staff_verb_actions.h"

namespace moonclient {

ro::net::PlayerAdminAction PlayerAdminOf(EntityVerb verb) {
  switch (verb) {
    case EntityVerb::kComeHere:
      return ro::net::PlayerAdminAction::kComeHere;
    case EntityVerb::kSitStand:
      return ro::net::PlayerAdminAction::kSitStand;
    case EntityVerb::kEventPoints:
      return ro::net::PlayerAdminAction::kEventPoints;
    case EntityVerb::kMute:
      return ro::net::PlayerAdminAction::kMute;
    case EntityVerb::kUnmute:
      return ro::net::PlayerAdminAction::kUnmute;
    case EntityVerb::kNuke:
      return ro::net::PlayerAdminAction::kNuke;
    case EntityVerb::kJail:
      return ro::net::PlayerAdminAction::kJailToggle;
    case EntityVerb::kClientInfo:
      return ro::net::PlayerAdminAction::kClientInfo;
    case EntityVerb::kBlockAccount:
    default:
      break;
  }
  return ro::net::PlayerAdminAction::kBlock;
}

ro::net::NpcAdminAction NpcAdminOf(EntityVerb verb) {
  switch (verb) {
    case EntityVerb::kNpcMoveHere:
      return ro::net::NpcAdminAction::kMoveToMe;
    case EntityVerb::kNpcUnload:
      return ro::net::NpcAdminAction::kUnload;
    default:
      break;
  }
  return ro::net::NpcAdminAction::kReloadFile;
}

}  // namespace moonclient
