// LES ÉVÉNEMENTS EN COURS : la trame du serveur décodée en état, un genre
// inconnu sauté, le détail rangé en UTF-8, l'état entier qui remplace le
// précédent, et les pastilles composées — titre, ampleur, carte affichée,
// compte à rebours.

#include "world/server_events_stage.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/proto/map_packets.h"
#include "ro/vfs/map_display_names.h"

#include "support/net_frames.h"

using moonclient::ServerEventsStage;
using moonclient::ServerEventsWindows;
using ro::net::FrameOutcome;
using ro::proto::ZcMoonlightEvents;
using ro::proto::ZcMoonlightEventsSub;
using ro::sim::ServerEventKind;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint32_t kNowMs = 50000;
constexpr std::uint8_t kUnknownKind = 99;
// « Château » écrit dans la page de code du serveur : « â » y vaut 0xE2.
constexpr char kCp1252Castle[] = "Ch\xE2teau";

[[nodiscard]] ro::net::Frame EventsFrame(std::vector<ZcMoonlightEventsSub> entries) {
  ZcMoonlightEvents packet;
  packet.entries = std::move(entries);
  return FrameOf(ro::proto::Encode(packet));
}

[[nodiscard]] ro::vfs::MapDisplayNames MapNames() {
  auto names = ro::vfs::MapDisplayNames::Parse(
      "version: 1\nmaps:\n  prt_fild05:\n    name: Prontera Field\n");
  REQUIRE(names.has_value());
  return std::move(*names);
}

}  // namespace

TEST_CASE("Événements : le compte à rebours et l'ampleur s'écrivent court", "[app][evenements]") {
  CHECK(moonclient::ServerEventCountdown(3900) == "1 h 05");
  CHECK(moonclient::ServerEventCountdown(3600) == "1 h 00");
  CHECK(moonclient::ServerEventCountdown(2520) == "42 min");
  CHECK(moonclient::ServerEventCountdown(59) == "< 1 min");
  CHECK(moonclient::ServerEventRate(200) == "x2");
  CHECK(moonclient::ServerEventRate(150) == "x1.5");
  CHECK(moonclient::ServerEventRate(0).empty());
}

TEST_CASE("Événements : la trame devient l'état, genre inconnu sauté", "[app][evenements]") {
  ServerEventsStage stage;
  const ro::net::Frame frame = EventsFrame({
      {.kind = 2, .flags = 0, .secondsLeft = 2520, .value = 200, .detail = ""},
      {.kind = kUnknownKind, .flags = 0, .secondsLeft = 0, .value = 0, .detail = "?"},
      {.kind = 1, .flags = 0, .secondsLeft = 0, .value = 0, .detail = kCp1252Castle},
  });
  REQUIRE(stage.ApplyFrame(frame, kNowMs) == FrameOutcome::kApplied);
  const std::vector<ro::sim::ServerEvent>& events = stage.events().events();
  REQUIRE(events.size() == 2);
  CHECK(events[0].kind == ServerEventKind::kExp);
  CHECK(events[0].percent == 200);
  CHECK(events[0].ends_at_ms == kNowMs + 2520U * 1000U);
  CHECK(events[1].kind == ServerEventKind::kWoe);
  CHECK_FALSE(events[1].ends_at_ms.has_value());
  CHECK(events[1].detail == "Ch\xC3\xA2teau");

  // L'ÉTAT ENTIER REMPLACE LE PRÉCÉDENT : une trame vide dit qu'il n'y a plus rien.
  REQUIRE(stage.ApplyFrame(EventsFrame({}), kNowMs) == FrameOutcome::kApplied);
  CHECK(stage.events().events().empty());
}

TEST_CASE("Événements : une autre trame ne les regarde pas", "[app][evenements]") {
  ServerEventsStage stage;
  ro::proto::ZcMoonlightFairPlay other;
  other.tool_name = "outil";
  CHECK(stage.ApplyFrame(FrameOf(ro::proto::Encode(other)), kNowMs) == FrameOutcome::kUnhandled);
}

TEST_CASE("Événements : les pastilles se composent, et leur compte tourne", "[app][evenements]") {
  ServerEventsStage stage;
  REQUIRE(stage.ApplyFrame(
              EventsFrame({
                  {.kind = 2, .flags = 0, .secondsLeft = 2520, .value = 200, .detail = ""},
                  {.kind = 4, .flags = 0, .secondsLeft = 0, .value = 0, .detail = "prt_fild05"},
                  {.kind = 4, .flags = 0, .secondsLeft = 0, .value = 0, .detail = "inconnue"},
              }),
              kNowMs) == FrameOutcome::kApplied);
  const ro::vfs::MapDisplayNames names = MapNames();
  ServerEventsWindows windows;
  stage.Compose(windows, &names, kNowMs);
  REQUIRE(windows.badges.size() == 3);
  CHECK(windows.badges[0].title == "Event exp x2");
  CHECK(windows.badges[0].countdown == "42 min");
  CHECK(windows.badges[0].tone == ro::ui::SkinTone::kGood);
  CHECK(windows.badges[0].tooltip.find("x2") != std::string_view::npos);
  CHECK(windows.badges[1].title == "Invasion");
  CHECK(windows.badges[1].detail == "Prontera Field");
  CHECK(windows.badges[1].countdown.empty());
  CHECK(windows.badges[1].tooltip.find("Prontera Field") != std::string_view::npos);
  CHECK(windows.badges[2].detail == "inconnue");

  // Vingt minutes plus tard, sans un mot du serveur.
  constexpr std::uint32_t kTwentyMinutesMs = 20U * 60U * 1000U;
  stage.Compose(windows, &names, kNowMs + kTwentyMinutesMs);
  CHECK(windows.badges[0].countdown == "22 min");
  // Une fin dépassée ne compte pas à rebours au-delà de zéro.
  stage.Compose(windows, &names, kNowMs + 3U * kTwentyMinutesMs);
  CHECK(windows.badges[0].countdown == "< 1 min");

  stage.StartSession();
  stage.Compose(windows, &names, kNowMs);
  CHECK(windows.badges.empty());
}
