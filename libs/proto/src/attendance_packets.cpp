// La présence sur le fil. Voir l'en-tête.

#include "ro/proto/attendance_packets.h"

#include <array>
#include <string_view>

#include "ro/core/byte_writer.h"

#include "layout_holds.h"
#include "opcode_only.h"

namespace ro::proto {
namespace {

constexpr std::string_view kOpenHandler = "clif_parse_open_ui";
constexpr std::string_view kClaimHandler = "clif_parse_attendance_request";
constexpr std::string_view kCollectHandler = "clif_parse_moonlight_attendance_collect";

// Le type d'interface, juste après l'opcode.
constexpr std::array<std::uint16_t, 1> kOpenOffsets = {2};

}  // namespace

core::Result<std::vector<std::uint8_t>> Encode(const AttendanceOpenRequest& /*request*/) {
  if (!FixedLayoutHolds<AttendanceOpenRequest>(kOpenHandler, kOpenOffsets)) {
    return core::Fail(core::ErrorCode::kUnsupportedVersion,
                      "la demande de présence ne correspond plus à ce que le serveur déclare lire");
  }
  std::vector<std::uint8_t> frame;
  frame.reserve(AttendanceOpenRequest::kWireSize);
  core::ByteWriter writer(frame);
  writer.U16(AttendanceOpenRequest::kOpcode);
  writer.U8(AttendanceOpenRequest::kAttendanceUiType);
  return frame;
}

core::Result<std::vector<std::uint8_t>> Encode(const AttendanceClaimRequest& /*request*/) {
  return EncodeOpcodeOnly<AttendanceClaimRequest>(kClaimHandler, "la réclamation de présence");
}

core::Result<std::vector<std::uint8_t>> Encode(const AttendanceCollectRequest& /*request*/) {
  return EncodeOpcodeOnly<AttendanceCollectRequest>(kCollectHandler, "la récupération de présence");
}

}  // namespace ro::proto
