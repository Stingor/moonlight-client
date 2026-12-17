// CE QUE LE SERVEUR RETIENT DU SOL : l'âge de la neige et les traces, lus du fil.

#include "ro/net/ground_memory.h"

#include <cstdint>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/proto/map_packets.h"

#include "support/net_frames.h"

using ro::net::ApplyGroundMemoryFrame;
using ro::net::FrameOutcome;
using ro::proto::ZcMoonlightGroundMarks;
using ro::proto::ZcMoonlightGroundMarksSub;
using ro::sim::RememberedMarkKind;
using ro::test_support::FrameOf;

TEST_CASE("l'âge de la neige et de la pluie arrive avec la carte", "[net][ground_memory]") {
  ro::proto::ZcMoonlightWeather packet;
  packet.snowMs = 3600000;
  ro::sim::GroundMemory memory;
  CHECK(ApplyGroundMemoryFrame(FrameOf(ro::proto::Encode(packet)), memory, 5000) ==
        FrameOutcome::kApplied);
  REQUIRE(memory.weather.has_value());
  CHECK(memory.weather->snow_ms == 3600000);
  CHECK(memory.weather->rain_ms == 0);
}

TEST_CASE("les traces s'ajoutent, datées sur l'horloge du client même jeune",
          "[net][ground_memory]") {
  constexpr std::uint8_t kUnknownKind = 9;
  constexpr std::uint8_t kUnknownDirection = 8;
  ZcMoonlightGroundMarks packet;
  packet.entries = {
      {.x = 150, .y = 180, .ageDs = 800, .kind = 0, .dir = 6, .what = 1002},
      {.x = 151, .y = 180, .ageDs = 10, .kind = 1, .dir = 0, .what = 83},
      {.x = 1, .y = 1, .ageDs = 0, .kind = kUnknownKind, .dir = 0, .what = 0},
      {.x = 1, .y = 1, .ageDs = 0, .kind = 0, .dir = kUnknownDirection, .what = 0},
  };
  const auto frame = FrameOf(ro::proto::Encode(packet));
  ro::sim::GroundMemory memory;
  CHECK(ApplyGroundMemoryFrame(frame, memory, 40000) == FrameOutcome::kApplied);
  REQUIRE(memory.marks.size() == 2);
  // 80 secondes, sur un client lancé depuis 40.
  CHECK(memory.marks[0].born_ms == -40000);
  CHECK(memory.marks[0].kind == RememberedMarkKind::kStep);
  CHECK(memory.marks[0].direction == 6);
  CHECK(memory.marks[0].subject == 1002);
  CHECK(memory.marks[1].born_ms == 39000);
  CHECK(memory.marks[1].kind == RememberedMarkKind::kAimedSkill);
  CHECK(ApplyGroundMemoryFrame(frame, memory, 40000) == FrameOutcome::kApplied);
  CHECK(memory.marks.size() == 4);
}
