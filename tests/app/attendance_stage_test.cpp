// L'ÉTAGE DE LA PRÉSENCE contre un serveur en boucle locale : l'ouverture
// demandée par le serveur, l'icône qui redemande l'état, la réclamation qui
// part une fois, et la vue composée par jour.

#include "game/attendance_stage.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/proto/map_packets.h"

#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::AttendanceLooks;
using moonclient::AttendanceStage;
using moonclient::AttendanceWindows;
using ro::net::FrameOutcome;
using ro::test::LoopbackServer;
using ro::test_support::FrameOf;
using ro::ui::AttendanceDayLook;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr int kSilenceMs = 150;
constexpr std::uint32_t kPotion = 547;
constexpr std::uint32_t kManual = 12208;
constexpr std::uint32_t kGum = 12210;

[[nodiscard]] ro::proto::ZcMoonlightAttendance PacketOf(std::uint8_t claimed, bool today,
                                                        bool open) {
  ro::proto::ZcMoonlightAttendance packet;
  packet.open = open ? 1 : 0;
  packet.cycleLength = 28;
  packet.claimedDays = claimed;
  packet.claimedToday = today ? 1 : 0;
  packet.daysLeft = 28;
  packet.webChargesLeft = 3;
  packet.webChargesMax = 3;
  packet.secondsUntilReset = 3600;
  packet.cycleStart = 20261128;
  packet.entries = {{.day = 1, .flags = 0, .itemId = kPotion, .amount = 20},
                    {.day = 7, .flags = 1, .itemId = kManual, .amount = 2},
                    {.day = 7, .flags = 1, .itemId = kGum, .amount = 1}};
  return packet;
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  AttendanceStage stage;
  AttendanceWindows windows;
  AttendanceLooks looks{.name_of = [](std::uint32_t item_id) { return std::to_string(item_id); },
                        .icon_of = {}};

  Bench() : link(Connect(server)) { stage.StartSession(windows); }

  static ro::net::Connection Connect(LoopbackServer& listening) {
    REQUIRE(listening.listening());
    return ro::test::Connect(listening);
  }

  void Apply(const ro::proto::ZcMoonlightAttendance& packet) {
    REQUIRE(stage.ApplyFrame(FrameOf(ro::proto::Encode(packet)), 0) == FrameOutcome::kApplied);
  }

  void Advance() { stage.Advance(windows, link, true, looks, 0); }
  void AdvanceAt(std::uint32_t now_ms) { stage.Advance(windows, link, true, looks, now_ms); }

  [[nodiscard]] bool Silent() { return server.Receive(1, kSilenceMs).empty(); }
};

}  // namespace

TEST_CASE("Présence : le serveur ouvre la fenêtre, et la vue suit le calendrier",
          "[app][attendance]") {
  Bench bench;
  bench.Advance();
  CHECK_FALSE(bench.windows.window.open);
  bench.Apply(PacketOf(0, false, /*open=*/true));
  bench.Advance();
  REQUIRE(bench.windows.window.open);
  const ro::ui::AttendanceView& view = bench.windows.view;
  REQUIRE(view.known);
  REQUIRE(view.days.size() == 28);
  CHECK(view.days[0].look == AttendanceDayLook::kToday);
  CHECK(view.days[0].rewards.size() == 1);
  CHECK(view.days[0].rewards[0].item.name == "547");
  CHECK(view.days[6].milestone);
  CHECK(view.days[6].rewards.size() == 2);
  CHECK(view.days[1].rewards.empty());
  CHECK(view.can_claim);
  CHECK(view.cycle_dates == "Cycle du 28/11 au 25/12");
  // UN SIMPLE ÉTAT ne rouvre pas une fenêtre que le joueur a fermée.
  bench.windows.window.open = false;
  bench.Apply(PacketOf(0, false, /*open=*/false));
  bench.Advance();
  CHECK_FALSE(bench.windows.window.open);
}

TEST_CASE("Présence : l'icône redemande l'état au serveur", "[app][attendance]") {
  Bench bench;
  bench.windows.toggle_asked = true;
  bench.Advance();
  CHECK(bench.windows.window.open);
  CHECK(bench.server.Receive(3) == Bytes{0x68, 0x0A, 0x05});
  bench.windows.toggle_asked = true;
  bench.Advance();
  CHECK_FALSE(bench.windows.window.open);
  CHECK(bench.Silent());
}

TEST_CASE("Présence : la réclamation part une fois", "[app][attendance]") {
  Bench bench;
  bench.Apply(PacketOf(0, false, /*open=*/true));
  bench.Advance();
  bench.windows.answer.claim = true;
  bench.Advance();
  CHECK(bench.server.Receive(2) == Bytes{0xEF, 0x0A});
  CHECK(bench.windows.view.waiting);
  // UN SECOND CLIC PENDANT L'ATTENTE ne repart pas.
  bench.windows.answer.claim = true;
  bench.Advance();
  CHECK(bench.Silent());
  // LA RÉPONSE dit la récompense reçue.
  ro::proto::ZcMoonlightAttendance answer = PacketOf(1, true, /*open=*/false);
  answer.result = 1;
  bench.Apply(answer);
  bench.Advance();
  CHECK(bench.windows.view.notice == "Récompense du jour 1 reçue.");
  CHECK(bench.windows.view.notice_good);
  CHECK(bench.windows.view.days[0].look == AttendanceDayLook::kClaimedInGame);
  CHECK_FALSE(bench.windows.view.can_claim);
}

TEST_CASE("Présence : les points d'event se comptent à part des items", "[app][attendance]") {
  Bench bench;
  ro::proto::ZcMoonlightAttendance packet = PacketOf(0, false, /*open=*/true);
  // LE BLOC DES POINTS vient avant les items du jour, sans item.
  packet.entries.insert(packet.entries.begin() + 1,
                        {.day = 7, .flags = 0x03, .itemId = 0, .amount = 2});
  bench.Apply(packet);
  bench.Advance();
  const ro::ui::AttendanceView& view = bench.windows.view;
  REQUIRE(view.days.size() == 28);
  CHECK(view.days[6].event_points == 2);
  CHECK(view.days[6].milestone);
  REQUIRE(view.days[6].rewards.size() == 2);
  CHECK(view.days[6].rewards[0].item.item_id == kManual);
  CHECK(view.days[0].event_points == 0);
}

TEST_CASE("Présence : le bonus de la date se lit au jour 0", "[app][attendance]") {
  Bench bench;
  ro::proto::ZcMoonlightAttendance packet = PacketOf(0, false, /*open=*/true);
  // LE BONUS vient en tête : ses points, puis ses items.
  packet.entries.insert(packet.entries.begin(),
                        {{.day = 0, .flags = 0x02, .itemId = 0, .amount = 10},
                         {.day = 0, .flags = 0, .itemId = kGum, .amount = 1}});
  bench.Apply(packet);
  bench.Advance();
  const ro::ui::AttendanceView& view = bench.windows.view;
  CHECK(view.bonus_event_points == 10);
  REQUIRE(view.bonus.size() == 1);
  CHECK(view.bonus[0].item.item_id == kGum);
  // LES JOURS DU CYCLE n'en héritent rien.
  REQUIRE(view.days.size() == 28);
  CHECK(view.days[0].rewards.size() == 1);
  CHECK(view.days[0].rewards[0].item.item_id == kPotion);
  CHECK(view.days[0].event_points == 0);
}

TEST_CASE("Présence : ce que le site a réclamé se récupère ici, une fois", "[app][attendance]") {
  Bench bench;
  ro::proto::ZcMoonlightAttendance packet = PacketOf(2, true, /*open=*/true);
  packet.webClaimedMask = 0x2;
  packet.webPendingMask = 0x2;
  packet.webPendingCount = 1;
  bench.Apply(packet);
  bench.Advance();
  CHECK(bench.windows.view.days[0].look == AttendanceDayLook::kClaimedInGame);
  CHECK(bench.windows.view.days[1].look == AttendanceDayLook::kToCollect);
  CHECK(bench.windows.view.web_pending == 1);
  REQUIRE(bench.windows.view.can_collect);
  bench.windows.answer.collect = true;
  bench.Advance();
  CHECK(bench.server.Receive(2) == Bytes{0x70, 0x0F});
  // UN SECOND CLIC PENDANT L'ATTENTE ne repart pas.
  bench.windows.answer.collect = true;
  bench.Advance();
  CHECK(bench.Silent());
  // LA RÉPONSE : plus rien n'attend, la case est prise sur le site.
  ro::proto::ZcMoonlightAttendance answer = PacketOf(2, true, /*open=*/false);
  answer.result = 5;
  answer.webClaimedMask = 0x2;
  bench.Apply(answer);
  bench.Advance();
  CHECK(bench.windows.view.days[1].look == AttendanceDayLook::kClaimedOnWeb);
  CHECK(bench.windows.view.notice == "Récompenses du site récupérées par ce personnage.");
  CHECK_FALSE(bench.windows.view.can_collect);
}

TEST_CASE("Présence : avant l'ouverture, la date et l'aperçu du premier mois",
          "[app][attendance]") {
  Bench bench;
  ro::proto::ZcMoonlightAttendance packet = PacketOf(0, false, /*open=*/true);
  packet.result = 3;
  packet.cycleStart = 20261201;
  bench.Apply(packet);
  bench.Advance();
  const ro::ui::AttendanceView& view = bench.windows.view;
  CHECK(view.closed);
  CHECK(view.preview);
  CHECK(view.opens_on == "La présence ouvre le 01/12.");
  REQUIRE(view.days.size() == 28);
  CHECK(view.days[0].look == AttendanceDayLook::kAhead);
  CHECK(view.days[6].milestone);
  CHECK_FALSE(view.can_claim);
  // FERMÉE SANS DATE : pas d'aperçu.
  packet.cycleStart = 0;
  bench.Apply(packet);
  bench.Advance();
  CHECK_FALSE(bench.windows.view.preview);
}

TEST_CASE("Présence : fermée, la fenêtre se ferme et ne redemande rien", "[app][attendance]") {
  Bench bench;
  // FERMÉE : un compte à rebours nul, que le serveur envoie fenêtre à ouvrir.
  ro::proto::ZcMoonlightAttendance closed = PacketOf(0, false, /*open=*/true);
  closed.result = 3;
  closed.secondsUntilReset = 0;
  bench.Apply(closed);
  bench.Advance();
  REQUIRE(bench.windows.window.open);
  // 🔴 AUCUNE REDEMANDE : elle bouclait, et chaque réponse rouvrait la fenêtre.
  for (int frame = 0; frame < 5; ++frame) {
    bench.Advance();
  }
  CHECK(bench.Silent());
  // LA CROIX OU ÉCHAP baissent l'interrupteur : elle reste fermée.
  bench.windows.window.open = false;
  for (int frame = 0; frame < 5; ++frame) {
    bench.Advance();
  }
  CHECK_FALSE(bench.windows.window.open);
  CHECK(bench.Silent());
}

TEST_CASE("Présence : à minuit, une seule redemande", "[app][attendance]") {
  Bench bench;
  ro::proto::ZcMoonlightAttendance packet = PacketOf(1, true, /*open=*/true);
  packet.secondsUntilReset = 1;
  bench.Apply(packet);
  bench.AdvanceAt(0);
  CHECK(bench.Silent());
  // LE COMPTE À REBOURS A COURU : l'état se redemande, une fois.
  bench.AdvanceAt(2000);
  CHECK(bench.server.Receive(3) == Bytes{0x68, 0x0A, 0x05});
  bench.AdvanceAt(3000);
  bench.AdvanceAt(4000);
  CHECK(bench.Silent());
}
