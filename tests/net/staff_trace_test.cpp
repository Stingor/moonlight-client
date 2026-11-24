// L'annonce du traceur du staff, lue comme le serveur l'écrit : l'en-tête
// engendré, puis cinq textes terminés chacun par un zéro.

#include "ro/net/staff_trace.h"

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/proto/map_packets.h"

#include "support/net_frames.h"

namespace {

constexpr std::size_t kLengthAt = 2;
constexpr std::uint8_t kByteMask = 0xFF;
constexpr int kByteBits = 8;

// La trame d'en-tête `fixed` suivie des textes `texts`, longueur réécrite.
[[nodiscard]] std::vector<std::uint8_t> TraceBytes(const ro::proto::ZcMoonlightStaffTrace& fixed,
                                                   std::initializer_list<std::string_view> texts) {
  std::vector<std::uint8_t> bytes = ro::proto::Encode(fixed);
  bytes.resize(ro::proto::ZcMoonlightStaffTrace::kWireSize);
  for (const std::string_view text : texts) {
    bytes.insert(bytes.end(), text.begin(), text.end());
    bytes.push_back(0);
  }
  bytes[kLengthAt] = static_cast<std::uint8_t>(bytes.size() & kByteMask);
  bytes[kLengthAt + 1] = static_cast<std::uint8_t>((bytes.size() >> kByteBits) & kByteMask);
  return bytes;
}

}  // namespace

TEST_CASE("le traceur lit une variable de perso posée par un PNJ", "[net][staff]") {
  ro::proto::ZcMoonlightStaffTrace fixed;
  fixed.kind = 1;
  fixed.scope = 1;
  fixed.source = 1;
  fixed.npc_id = 110000123;
  fixed.array_index = 3;
  fixed.before_num = 2;
  fixed.after_num = 3;

  const std::optional<ro::net::StaffTraceNotice> notice =
      ro::net::ReadStaffTrace(ro::test_support::FrameOf(
          TraceBytes(fixed, {"ep13_dorance", "", "", "Dorance#ep13", "F_X"})));

  REQUIRE(notice.has_value());
  CHECK(notice->kind == ro::net::StaffTraceKind::kVariable);
  CHECK(notice->scope == ro::net::StaffTraceScope::kCharacter);
  CHECK(notice->source == ro::net::StaffTraceSource::kScript);
  CHECK_FALSE(notice->is_string);
  CHECK(notice->npc_id == 110000123);
  CHECK(notice->array_index == 3);
  CHECK(notice->before_num == 2);
  CHECK(notice->after_num == 3);
  CHECK(notice->variable_name == "ep13_dorance");
  CHECK(notice->npc_name == "Dorance#ep13");
  CHECK(notice->function_name == "F_X");
}

TEST_CASE("le traceur lit les textes d'une variable chaîne", "[net][staff]") {
  ro::proto::ZcMoonlightStaffTrace fixed;
  fixed.kind = 1;
  fixed.scope = 4;
  fixed.is_string = 1;

  const std::optional<ro::net::StaffTraceNotice> notice = ro::net::ReadStaffTrace(
      ro::test_support::FrameOf(TraceBytes(fixed, {"@nom$", "avant", "après", "", ""})));

  REQUIRE(notice.has_value());
  CHECK(notice->scope == ro::net::StaffTraceScope::kTemporary);
  CHECK(notice->is_string);
  CHECK(notice->before_text == "avant");
  CHECK(notice->after_text == "après");
}

TEST_CASE("le traceur refuse une trame aux textes tronqués", "[net][staff]") {
  ro::proto::ZcMoonlightStaffTrace fixed;
  fixed.kind = 2;
  // Quatre textes au lieu de cinq : rien ne se rend.
  const ro::net::Frame frame = ro::test_support::FrameOf(TraceBytes(fixed, {"", "", "", ""}));

  CHECK(ro::net::IsStaffTraceFrame(frame));
  CHECK_FALSE(ro::net::ReadStaffTrace(frame).has_value());
}

TEST_CASE("le traceur ignore une autre trame", "[net][staff]") {
  const ro::net::Frame other = ro::test_support::FrameOf({0x64, 0x00, 0x00, 0x00});
  CHECK_FALSE(ro::net::IsStaffTraceFrame(other));
  CHECK_FALSE(ro::net::ReadStaffTrace(other).has_value());
}
