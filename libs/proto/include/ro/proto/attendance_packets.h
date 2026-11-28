#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ro/core/error.h"

namespace ro::proto {

// ── LA PRÉSENCE SUR LE FIL ──────────────────────────────────────────────────
//
// Les deux demandes natives que le serveur garde pour la présence (ADR 0156).
// Il répond aux deux par `ZcMoonlightAttendance` (0x0F6F), structure engendrée.

// « Montre-moi la présence » : `CZ_OPEN_UI` du type de la présence
// (`IN_UI_ATTENDANCE`).
//
//     0A68 <type>.B
struct AttendanceOpenRequest {
  static constexpr std::uint16_t kOpcode = 0x0A68;
  static constexpr std::size_t kWireSize = 3;
  static constexpr std::uint8_t kAttendanceUiType = 5;
};

// « Je réclame le jour » (`clif_parse_attendance_request`) : 0AEF, sans champ.
struct AttendanceClaimRequest {
  static constexpr std::uint16_t kOpcode = 0x0AEF;
  static constexpr std::size_t kWireSize = 2;
};

// « Je récupère ici ce que j'ai réclamé sur le site » : 0F70, sans champ.
struct AttendanceCollectRequest {
  static constexpr std::uint16_t kOpcode = 0x0F70;
  static constexpr std::size_t kWireSize = 2;
};

[[nodiscard]] core::Result<std::vector<std::uint8_t>> Encode(const AttendanceOpenRequest& request);
[[nodiscard]] core::Result<std::vector<std::uint8_t>> Encode(const AttendanceClaimRequest& request);
[[nodiscard]] core::Result<std::vector<std::uint8_t>> Encode(
    const AttendanceCollectRequest& request);

}  // namespace ro::proto
