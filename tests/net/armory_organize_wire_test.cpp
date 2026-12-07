// L'ORGANISATION DE L'ARMURERIE SUR LE FIL — la règle 40, l'ouverture à
// 13 octets, les commandes 17 à 21 de `CZ 0x0F7A` et la trame `ZC 0x0F86` —
// et ce que `sim::Armory` en garde.
//
// Les octets attendus sont ceux de la capture du lot 21 a, recopiés à la main :
// une commande qui ne les reproduit pas serait lue autrement par le serveur.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/server_rules.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/session_settings.h"
#include "ro/sim/world.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/wire_bytes.h"

using ro::net::ApplyArmoryFrame;
using ro::net::ArmoryRequest;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmorySetFrame;
using ro::test_support::ArmorySetStyleFrame;
using ro::test_support::ArmorySetStyleSpec;
using ro::test_support::FrameOf;
using ro::test_support::kArmorySetLockedWire;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
// Les trois sets de la capture, et la marque qu'elle pose.
constexpr std::uint16_t kGuard = 1;
constexpr std::uint16_t kGuardCopy = 2;
constexpr std::uint16_t kThree = 3;
constexpr std::uint8_t kMark = 5;
// Un set qu'aucune liste n'a donné.
constexpr std::uint16_t kUnknownSet = 9;
// Un drapeau de style qu'aucune version ne connaît.
constexpr std::uint8_t kUnknownStyleFlag = 0x02;
// Le numéro de requête et les pièces du « prendre x3 » de la capture.
constexpr std::uint32_t kManyRequest = 0x2102;
constexpr std::uint32_t kUnknownPiece = 999'999;
// La page de journal de la capture, et un curseur.
constexpr std::uint32_t kLogLines = 10;
constexpr std::uint64_t kLogCursor = 0x0102030405060708;
// [op:2][len:2][cmd:1][arg:4], puis la queue.
constexpr std::size_t kCommandHead = 9;
constexpr std::size_t kFeaturesSize = 4;
constexpr std::size_t kCursorSize = 8;

[[nodiscard]] ro::sim::SessionSettings Served(bool organize) {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  session.armory_organize_served = organize;
  return session;
}

// Une armurerie tenue, sans pièce, avec les trois sets de la capture.
[[nodiscard]] Armory Opened() {
  Armory armory;
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(0, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(0)), armory) == FrameOutcome::kApplied);
  REQUIRE(armory.open());
  for (const std::uint16_t set_no : {kGuard, kGuardCopy, kThree}) {
    REQUIRE(ApplyArmoryFrame(
                FrameOf(ArmorySetFrame({.set_no = set_no, .order = set_no, .name = "Garde"})),
                armory) == FrameOutcome::kApplied);
  }
  return armory;
}

[[nodiscard]] FrameOutcome Apply(const std::vector<std::uint8_t>& frame, Armory& armory) {
  return ApplyArmoryFrame(FrameOf(frame), armory);
}

}  // namespace

TEST_CASE("Organisation : la règle 40 annonce l'organisation de l'armurerie",
          "[net][armory][organize][rules]") {
  ro::sim::World world;
  CHECK_FALSE(world.session().armory_organize_served);
  ro::proto::ZcMoonlightServerRules told;
  told.rules = {
      {.key = static_cast<std::uint16_t>(ro::net::ServerRuleKey::kArmoryOrganize), .value = 1}};
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().armory_organize_served);
  told.rules[0].value = 0;
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK_FALSE(world.session().armory_organize_served);
}

TEST_CASE("Organisation : l'ouverture ne dit savoir lire le style qu'après la règle",
          "[net][armory][organize]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);

  // Sans la règle : 9 octets, comme avant.
  Armory before;
  const std::uint32_t first_serial = before.NextOpenSerial();
  REQUIRE(ro::net::RequestArmory(link, Served(false), before, ArmoryCommand::kOpen, 0, kNowMs));
  std::vector<std::uint8_t> nine = {0x7A, 0x0F, 9, 0, 0};
  ro::test_support::PutU32(nine, first_serial);
  CHECK(server.Receive(kCommandHead) == nine);

  // Avec : 13 octets, le bit du style posé — l'ouverture de la capture.
  Armory after;
  const std::uint32_t serial = after.NextOpenSerial();
  REQUIRE(ro::net::RequestArmory(link, Served(true), after, ArmoryCommand::kOpen, 0, kNowMs));
  std::vector<std::uint8_t> thirteen = {0x7A, 0x0F, 13, 0, 0};
  ro::test_support::PutU32(thirteen, serial);
  ro::test_support::PutU32(thirteen, ro::net::kArmoryFeatureSetStyle);
  CHECK(server.Receive(kCommandHead + kFeaturesSize) == thirteen);
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Organisation : aucune commande 17 à 21 ne part avant la règle",
          "[net][armory][organize]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = Opened();
  const std::vector<ArmoryRequest> requests = {
      {.command = ArmoryCommand::kWithdrawMany, .arg = 1, .entries = {1}},
      {.command = ArmoryCommand::kDepositMany, .arg = 1, .entries = {1}},
      {.command = ArmoryCommand::kSetStyle, .arg = ro::sim::ArmorySetStyleArg(kGuard, 1, false)},
      {.command = ArmoryCommand::kSetMove, .arg = ro::sim::ArmorySetMoveArg(kThree, kGuard)},
      {.command = ArmoryCommand::kLog, .arg = kLogLines}};
  for (const ArmoryRequest& request : requests) {
    INFO("commande " << static_cast<int>(request.command));
    const auto refused = ro::net::RequestArmory(link, Served(false), armory, request, kNowMs);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error().code == ro::core::ErrorCode::kUnsupportedVersion);
  }
  CHECK(armory.orders().empty());
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE(
    "Organisation : la marque, le déplacement, le geste groupé et le journal "
    "s'écrivent comme dans la capture",
    "[net][armory][organize]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = Opened();

  // « marquer Garde 5 et la verrouiller ».
  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kSetStyle,
                                 ro::sim::ArmorySetStyleArg(kGuard, kMark, true), kNowMs));
  CHECK(server.Receive(kCommandHead) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 0x09, 0x00, 0x13, 0x01, 0x00, 0x05, 0x01});
  CHECK(armory.SetPending(kGuard));

  // « déplacer Trois devant Garde ».
  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, ArmoryCommand::kSetMove,
                                 ro::sim::ArmorySetMoveArg(kThree, kGuard), kNowMs));
  CHECK(server.Receive(kCommandHead) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 0x09, 0x00, 0x14, 0x03, 0x00, 0x01, 0x00});
  CHECK(armory.SetPending(kThree));
  CHECK_FALSE(armory.SetPending(kGuardCopy));

  // « prendre x3 dont un numéro inconnu en 2e ».
  const ArmoryRequest many = {.command = ArmoryCommand::kWithdrawMany,
                              .arg = kManyRequest,
                              .entries = {2, kUnknownPiece, 3}};
  REQUIRE(ro::net::RequestArmory(link, Served(true), armory, many, kNowMs));
  CHECK(server.Receive(kCommandHead + many.entries.size() * 4) ==
        std::vector<std::uint8_t>{0x7A, 0x0F, 0x15, 0x00, 0x11, 0x02, 0x21, 0x00, 0x00, 0x02, 0x00,
                                  0x00, 0x00, 0x3F, 0x42, 0x0F, 0x00, 0x03, 0x00, 0x00, 0x00});
  CHECK(armory.InFlight(ArmoryCommand::kWithdrawMany, kManyRequest));

  // « lire les 10 dernières lignes », puis la page d'avant un curseur.
  REQUIRE(ro::net::RequestArmory(link, Served(true), armory,
                                 ArmoryRequest{.command = ArmoryCommand::kLog, .arg = kLogLines},
                                 kNowMs));
  std::vector<std::uint8_t> latest = {0x7A, 0x0F, 0x11, 0x00, 0x15, 0x0A, 0x00, 0x00, 0x00};
  latest.resize(kCommandHead + kCursorSize, 0);
  CHECK(server.Receive(kCommandHead + kCursorSize) == latest);
  REQUIRE(ro::net::RequestArmory(
      link, Served(true), armory,
      ArmoryRequest{.command = ArmoryCommand::kLog, .arg = 1, .log_before = kLogCursor}, kNowMs));
  const std::vector<std::uint8_t> older = {0x7A, 0x0F, 0x11, 0x00, 0x15, 0x01, 0x00, 0x00, 0x00,
                                           0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01};
  CHECK(server.Receive(kCommandHead + kCursorSize) == older);
}

TEST_CASE("Organisation : une commande mal formée ne part pas", "[net][armory][organize]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = Opened();
  std::vector<std::uint32_t> seventeen(ro::sim::kArmoryManyMost + 1, 1);
  const std::vector<ArmoryRequest> requests = {
      {.command = ArmoryCommand::kWithdrawMany, .arg = 1},
      {.command = ArmoryCommand::kDepositMany, .arg = 1, .entries = seventeen},
      {.command = ArmoryCommand::kDepositMany, .arg = 1, .entries = {4, 0, 5}},
      {.command = ArmoryCommand::kSetStyle,
       .arg = kGuard | (std::uint32_t{kUnknownStyleFlag} << ro::sim::kArmorySetFlagsShift)},
      {.command = ArmoryCommand::kLog, .arg = 0},
      {.command = ArmoryCommand::kLog,
       .arg = static_cast<std::uint32_t>(ro::sim::kArmoryLogPage) + 1}};
  for (const ArmoryRequest& request : requests) {
    INFO("commande " << static_cast<int>(request.command) << ", arg " << request.arg);
    const auto refused = ro::net::RequestArmory(link, Served(true), armory, request, kNowMs);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error().code == ro::core::ErrorCode::kInvalidArgument);
  }
  CHECK(armory.orders().empty());
  CHECK(server.Receive(1, kSilenceMs).empty());

  // Les bornes mêmes partent : seize entrées, cinquante lignes.
  std::vector<std::uint32_t> sixteen(ro::sim::kArmoryManyMost, 1);
  REQUIRE(ro::net::RequestArmory(
      link, Served(true), armory,
      ArmoryRequest{.command = ArmoryCommand::kDepositMany, .arg = 2, .entries = sixteen}, kNowMs));
  CHECK(server.Receive(kCommandHead + sixteen.size() * 4).size() ==
        kCommandHead + sixteen.size() * 4);
  REQUIRE(ro::net::RequestArmory(
      link, Served(true), armory,
      ArmoryRequest{.command = ArmoryCommand::kLog,
                    .arg = static_cast<std::uint32_t>(ro::sim::kArmoryLogPage)},
      kNowMs));
  CHECK(server.Receive(kCommandHead + kCursorSize).size() == kCommandHead + kCursorSize);
}

TEST_CASE("Organisation : la marque et le verrou se lisent, et une trame qui ment non",
          "[net][armory][organize]") {
  const std::vector<ArmorySetStyleSpec> two = {
      {.set_no = kGuard, .color = kMark, .flags = kArmorySetLockedWire},
      {.set_no = kThree, .color = 0, .flags = 0}};
  // La trame de la capture : un set, la marque 5, verrouillé.
  const std::vector<ArmorySetStyleSpec> one = {two[0]};
  CHECK(ArmorySetStyleFrame(one) ==
        std::vector<std::uint8_t>{0x86, 0x0F, 0x0A, 0x00, 0x01, 0x00, 0x01, 0x00, 0x05, 0x01});

  const auto styles = ro::net::DecodeArmorySetStyles(ArmorySetStyleFrame(two));
  REQUIRE(styles.has_value());
  REQUIRE(styles->size() == 2);
  CHECK((*styles)[0].set_no == kGuard);
  CHECK((*styles)[0].color == kMark);
  CHECK((*styles)[0].locked);
  CHECK((*styles)[1].set_no == kThree);
  CHECK((*styles)[1].color == 0);
  CHECK_FALSE((*styles)[1].locked);
  // Aucun style : une trame valide.
  CHECK(ro::net::DecodeArmorySetStyles(ArmorySetStyleFrame({})).has_value());

  // UN DRAPEAU INCONNU s'ignore, et le verrou qu'il accompagne se lit.
  const auto unknown =
      ro::net::DecodeArmorySetStyles(ArmorySetStyleFrame(std::vector<ArmorySetStyleSpec>{
          {.set_no = kGuard,
           .color = kMark,
           .flags = static_cast<std::uint8_t>(kUnknownStyleFlag | kArmorySetLockedWire)}}));
  REQUIRE(unknown.has_value());
  REQUIRE(unknown->size() == 1);
  CHECK((*unknown)[0].color == kMark);
  CHECK((*unknown)[0].locked);

  // Un compte qui ment, un set sans numéro : rien ne se lit, et rien ne
  // s'applique.
  const std::vector<std::vector<std::uint8_t>> lies = {
      ArmorySetStyleFrame(two, std::uint16_t{3}), ArmorySetStyleFrame(two, std::uint16_t{1}),
      ArmorySetStyleFrame(std::vector<ArmorySetStyleSpec>{{.set_no = 0, .color = kMark}})};
  Armory armory = Opened();
  const std::uint32_t revision = armory.revision();
  for (const std::vector<std::uint8_t>& lie : lies) {
    CHECK_FALSE(ro::net::DecodeArmorySetStyles(lie).has_value());
    CHECK(Apply(lie, armory) == FrameOutcome::kUndecodable);
  }
  CHECK(armory.revision() == revision);
  CHECK(armory.FindSet(kGuard)->color == 0);

  // La trame au drapeau inconnu, elle, s'applique.
  CHECK(Apply(ArmorySetStyleFrame(std::vector<ArmorySetStyleSpec>{
                  {.set_no = kGuard,
                   .color = kMark,
                   .flags = static_cast<std::uint8_t>(kUnknownStyleFlag | kArmorySetLockedWire)}}),
              armory) == FrameOutcome::kApplied);
  CHECK(armory.FindSet(kGuard)->color == kMark);
  CHECK(armory.FindSet(kGuard)->locked);
}

TEST_CASE("Organisation : la marque s'applique aux seuls sets connus, et survit à leur trame",
          "[net][armory][organize]") {
  // Armurerie fermée : la trame est lue, puis ignorée.
  Armory closed;
  CHECK(Apply(ArmorySetStyleFrame(std::vector<ArmorySetStyleSpec>{{.set_no = kGuard}}), closed) ==
        FrameOutcome::kIgnored);

  Armory armory = Opened();
  const std::vector<ArmorySetStyleSpec> styles = {
      {.set_no = kGuard, .color = kMark, .flags = kArmorySetLockedWire},
      {.set_no = kUnknownSet, .color = kMark, .flags = kArmorySetLockedWire}};
  std::uint32_t revision = armory.revision();
  REQUIRE(Apply(ArmorySetStyleFrame(styles), armory) == FrameOutcome::kApplied);
  CHECK(armory.revision() != revision);
  CHECK(armory.FindSet(kGuard)->color == kMark);
  CHECK(armory.FindSet(kGuard)->locked);
  CHECK(armory.FindSet(kUnknownSet) == nullptr);
  CHECK(armory.FindSet(kThree)->color == 0);
  CHECK_FALSE(armory.FindSet(kThree)->locked);

  // LA MÊME MARQUE ENCORE : rien ne change, la révision non plus.
  revision = armory.revision();
  REQUIRE(Apply(ArmorySetStyleFrame(styles), armory) == FrameOutcome::kApplied);
  CHECK(armory.revision() == revision);

  // LA TRAME DU SET, qui ne porte pas le style, le laisse tel quel ; un set
  // neuf naît sans marque.
  REQUIRE(Apply(ArmorySetFrame({.set_no = kGuard, .order = 2, .name = "Garde"}), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.FindSet(kGuard)->order == 2);
  CHECK(armory.FindSet(kGuard)->color == kMark);
  CHECK(armory.FindSet(kGuard)->locked);
  REQUIRE(Apply(ArmorySetFrame({.set_no = kUnknownSet, .order = 4, .name = "Neuf"}), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.FindSet(kUnknownSet)->color == 0);
  CHECK_FALSE(armory.FindSet(kUnknownSet)->locked);

  // LE SERVEUR A REPRIS L'ARMURERIE : ses sets restent affichés, mais une
  // marque tardive ne s'y pose plus.
  armory.ReceiveVerdict(ro::sim::ArmoryVerdict{.command = ArmoryCommand::kSetStyle,
                                               .result = ro::sim::ArmoryResult::kNotOpen});
  REQUIRE(armory.FindSet(kThree) != nullptr);
  REQUIRE(Apply(ArmorySetStyleFrame(std::vector<ArmorySetStyleSpec>{
                    {.set_no = kThree, .color = kMark, .flags = kArmorySetLockedWire}}),
                armory) == FrameOutcome::kIgnored);
  const std::vector<ro::sim::ArmorySetStyle> late = {
      {.set_no = kThree, .color = kMark, .locked = true}};
  armory.ReceiveSetStyles(late);
  CHECK(armory.FindSet(kThree)->color == 0);
  CHECK_FALSE(armory.FindSet(kThree)->locked);
}

TEST_CASE("Organisation : les arguments de la marque et du déplacement se composent",
          "[sim][armory][organize]") {
  CHECK(ro::sim::ArmorySetStyleArg(kGuard, kMark, true) == 0x0105'0001U);
  CHECK(ro::sim::ArmorySetStyleArg(kGuard, kMark, false) == 0x0005'0001U);
  CHECK(ro::sim::ArmorySetMoveArg(kThree, kGuard) == 0x0001'0003U);
  // Zéro : à la fin.
  CHECK(ro::sim::ArmorySetMoveArg(kThree, 0) == kThree);
  CHECK(ro::sim::ArmoryIsSetCommand(ArmoryCommand::kSetStyle));
  CHECK(ro::sim::ArmoryIsSetCommand(ArmoryCommand::kSetMove));
  CHECK_FALSE(ro::sim::ArmoryIsSetCommand(ArmoryCommand::kWithdrawMany));
  CHECK_FALSE(ro::sim::ArmoryIsSetCommand(ArmoryCommand::kLog));
}
