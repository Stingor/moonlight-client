#include "ro/net/staff_trace.h"

#include <span>

#include "ro/core/byte_reader.h"
#include "ro/core/text.h"
#include "ro/proto/map_packets.h"

namespace ro::net {

bool IsStaffTraceFrame(const Frame& frame) noexcept {
  return frame.opcode == proto::ZcMoonlightStaffTrace::kOpcode;
}

std::optional<StaffTraceNotice> ReadStaffTrace(const Frame& frame) {
  if (!IsStaffTraceFrame(frame)) {
    return std::nullopt;
  }
  proto::ZcMoonlightStaffTrace fixed;
  if (!proto::Decode(frame.bytes, fixed) ||
      frame.bytes.size() < proto::ZcMoonlightStaffTrace::kWireSize) {
    return std::nullopt;
  }
  StaffTraceNotice notice;
  notice.kind = static_cast<StaffTraceKind>(fixed.kind);
  notice.scope = static_cast<StaffTraceScope>(fixed.scope);
  notice.source = static_cast<StaffTraceSource>(fixed.source);
  notice.is_string = fixed.is_string != 0;
  notice.npc_id = fixed.npc_id;
  notice.array_index = fixed.array_index;
  notice.quest_id = fixed.quest_id;
  notice.before_num = fixed.before_num;
  notice.after_num = fixed.after_num;

  core::ByteReader reader(std::span(frame.bytes).subspan(proto::ZcMoonlightStaffTrace::kWireSize));
  notice.variable_name = core::Utf8FromWire(reader.CString());
  notice.before_text = core::Utf8FromWire(reader.CString());
  notice.after_text = core::Utf8FromWire(reader.CString());
  notice.npc_name = core::Utf8FromWire(reader.CString());
  notice.function_name = core::Utf8FromWire(reader.CString());
  if (!reader.ok()) {
    return std::nullopt;
  }
  return notice;
}

}  // namespace ro::net
