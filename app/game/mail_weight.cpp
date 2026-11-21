// Le poids des pièces jointes, dit au joueur. Voir l'en-tête.

#include "game/mail_weight.h"

#include <algorithm>

#include "ro/core/i18n.h"
#include "ro/sim/mailbox.h"

#include "game/braces_filled.h"

namespace moonclient {

std::string MailOverWeightText(std::string_view item, std::int64_t limit, std::int64_t attached,
                               std::optional<std::uint32_t> weight_tenths) {
  if (limit <= 0) {
    return BracesFilled(ro::core::Tr("{} ne peut pas être joint : le courrier serait trop lourd."),
                        {item});
  }
  const std::string most = std::to_string(limit);
  const std::string already = std::to_string(attached);
  const std::optional<std::int64_t> room =
      weight_tenths.has_value() ? ro::sim::MailAttachRoom(limit, attached, *weight_tenths)
                                : std::nullopt;
  if (!room.has_value()) {
    return BracesFilled(ro::core::Tr("{} ne peut pas être joint : les pièces jointes ne peuvent "
                                     "pas dépasser {} de poids ({} déjà joints)."),
                        {item, most, already});
  }
  const std::string more = std::to_string(*room);
  return BracesFilled(ro::core::Tr("{} ne peut pas être joint : les pièces jointes ne peuvent pas "
                                   "dépasser {} de poids ({} déjà joints) ; au plus {} de plus."),
                      {item, most, already, more});
}

int MailAttachableAmount(int left, std::int64_t limit, std::int64_t attached,
                         std::optional<std::uint32_t> weight_tenths) noexcept {
  if (left <= 0 || !weight_tenths.has_value()) {
    return std::max(left, 0);
  }
  const std::optional<std::int64_t> room = ro::sim::MailAttachRoom(limit, attached, *weight_tenths);
  if (!room.has_value()) {
    return left;
  }
  return static_cast<int>(std::clamp<std::int64_t>(*room, 1, left));
}

}  // namespace moonclient
