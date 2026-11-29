#include "ro/sim/server_events.h"

#include <utility>

namespace ro::sim {
namespace {

constexpr std::uint32_t kMsPerSecond = 1000;

}  // namespace

bool IsKnownServerEvent(std::uint8_t kind) noexcept {
  return kind >= static_cast<std::uint8_t>(ServerEventKind::kWoe) &&
         kind <= static_cast<std::uint8_t>(ServerEventKind::kBgHappyHour);
}

void ServerEvents::Tell(std::vector<ServerEvent> events) { events_ = std::move(events); }

std::optional<std::uint32_t> ServerEventSecondsLeft(const ServerEvent& event,
                                                    std::uint32_t now_ms) noexcept {
  if (!event.ends_at_ms.has_value()) {
    return std::nullopt;
  }
  // ⚠ L'HORLOGE DU CLIENT FAIT LE TOUR en 49 jours : l'écart signé dit de quel
  // côté de la fin on se trouve.
  const auto left_ms = static_cast<std::int32_t>(*event.ends_at_ms - now_ms);
  if (left_ms <= 0) {
    return 0;
  }
  return static_cast<std::uint32_t>(left_ms) / kMsPerSecond;
}

}  // namespace ro::sim
