// LE REJEU SANS FENÊTRE D'UNE SÉANCE D'ARMURERIE AVEC SA COLLECTION DE LOOKS.
//
// Ouverture, demande de la collection — 2 826 looks en deux morceaux, dont
// 2 724 à sprite —, un rangement qui ouvre deux looks, puis une seconde
// demande qui remplace la liste, et la fermeture : rejoués dans `sim::Armory`
// sans socket, par le chemin d'une capture sur disque, et l'état vérifié à
// chaque étape.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/equip_location.h"

#include "support/armory_capture.h"
#include "support/armory_frames.h"

using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryLookSpec;
using ro::test_support::ArmoryReplay;
using ro::test_support::CaptureDirection;
using ro::test_support::CaptureSegment;

namespace {

// Le catalogue du serveur : un look par sprite, et les costumes sans sprite.
constexpr std::uint16_t kLookCount = 2826;
constexpr std::uint16_t kSpriteLooks = 2724;
constexpr std::uint16_t kGarmentLooks = 271;
// Le premier morceau ; le second porte le reste.
constexpr std::uint16_t kFirstChunk = 2000;
// Un look sur sept est acquis à l'ouverture.
constexpr std::uint16_t kAcquiredEvery = 7;
constexpr std::uint32_t kFirstLookItem = 19000;
constexpr std::size_t kSegmentBytes = 1400;
constexpr std::uint16_t kMaxPieces = 3000;

// La pièce rangée, et les deux looks qu'elle ouvre.
constexpr std::uint32_t kStoredPiece = 1;
constexpr std::uint32_t kDepositedPiece = 2;
constexpr std::uint16_t kDepositBagSlot = 12;
constexpr std::uint16_t kOpenedRankA = 1;
constexpr std::uint16_t kOpenedRankB = kSpriteLooks + 1;

constexpr std::uint32_t kOpenMs = 0;
constexpr std::uint32_t kLooksMs = 500;
constexpr std::uint32_t kDepositMs = 1000;
constexpr std::uint32_t kAgainMs = kLooksMs + ro::sim::kArmoryLooksCadenceMs;
constexpr std::uint32_t kCloseMs = kAgainMs + 1000;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

[[nodiscard]] constexpr std::uint32_t ItemOf(std::uint16_t rank) { return kFirstLookItem + rank; }

// Les looks à sprite d'abord, les capes à leur fin, puis les costumes sans
// sprite : par objet croissant, comme le serveur.
[[nodiscard]] ArmoryLookSpec LookAt(std::uint16_t rank, bool opened) {
  ArmoryLookSpec look{.item_id = ItemOf(rank)};
  if (rank < kSpriteLooks) {
    look.sprite = static_cast<std::uint16_t>(rank + 1);
    if (rank >= kSpriteLooks - kGarmentLooks) {
      look.flags = ro::test_support::kArmoryLookGarmentWire;
    }
  }
  if (rank % kAcquiredEvery == 0 || (opened && (rank == kOpenedRankA || rank == kOpenedRankB))) {
    look.flags = static_cast<std::uint8_t>(look.flags | ro::test_support::kArmoryLookAcquiredWire);
  }
  return look;
}

[[nodiscard]] constexpr std::uint16_t AcquiredAtOpen() {
  return static_cast<std::uint16_t>((kLookCount + kAcquiredEvery - 1) / kAcquiredEvery);
}

void Append(std::vector<std::uint8_t>& stream, const std::vector<std::uint8_t>& frame) {
  stream.insert(stream.end(), frame.begin(), frame.end());
}

void ServerSays(std::vector<CaptureSegment>& into, std::uint32_t at_ms,
                const std::vector<std::uint8_t>& stream) {
  for (std::size_t from = 0; from < stream.size(); from += kSegmentBytes) {
    const std::size_t to = std::min(stream.size(), from + kSegmentBytes);
    into.push_back(CaptureSegment{.direction = CaptureDirection::kToClient,
                                  .at_ms = at_ms,
                                  .bytes = {stream.begin() + static_cast<std::ptrdiff_t>(from),
                                            stream.begin() + static_cast<std::ptrdiff_t>(to)}});
  }
}

void ClientSends(std::vector<CaptureSegment>& into, std::uint32_t at_ms, ArmoryCommand command,
                 std::uint32_t arg) {
  into.push_back(CaptureSegment{.direction = CaptureDirection::kToServer,
                                .at_ms = at_ms,
                                .bytes = ArmoryCommandFrame(Wire(command), arg)});
}

std::vector<std::uint8_t> Verdict(ArmoryCommand command, std::uint32_t arg, std::uint32_t piece_no,
                                  std::uint16_t count) {
  return ro::test_support::ArmoryVerdictFrame({.cmd = Wire(command),
                                               .result = Wire(ArmoryResult::kOk),
                                               .arg = arg,
                                               .piece_no = piece_no,
                                               .count = count});
}

// La liste entière, en deux morceaux : le premier seul, puis le reste.
void LookList(std::vector<std::uint8_t>& head, std::vector<std::uint8_t>& tail,
              std::uint16_t acquired, bool opened) {
  std::vector<ArmoryLookSpec> first;
  std::vector<ArmoryLookSpec> rest;
  for (std::uint16_t rank = 0; rank < kLookCount; ++rank) {
    (rank < kFirstChunk ? first : rest).push_back(LookAt(rank, opened));
  }
  Append(head, ro::test_support::ArmoryLookListFrame(kLookCount, acquired, 0, first));
  Append(tail, ro::test_support::ArmoryLookListFrame(kLookCount, acquired, kFirstChunk, rest));
}

struct SessionCapture {
  std::vector<CaptureSegment> open;
  std::vector<CaptureSegment> looks_head;
  std::vector<CaptureSegment> looks_tail;
  std::vector<CaptureSegment> deposit;
  std::vector<CaptureSegment> again;
  std::vector<CaptureSegment> close;
};

[[nodiscard]] SessionCapture BuildSession() {
  SessionCapture session;
  const std::vector<ArmoryEntrySpec> stored = {
      {.piece_no = kStoredPiece, .item_id = ItemOf(0), .location = ro::sim::kEquipCostumeHeadTop}};

  ClientSends(session.open, kOpenMs, ArmoryCommand::kOpen, 0);
  std::vector<std::uint8_t> open = ro::test_support::ArmoryListStartFrame(1, kMaxPieces, {});
  Append(open, ro::test_support::ArmoryListFrame(stored));
  Append(open, ro::test_support::ArmoryListEndFrame(1));
  Append(open, Verdict(ArmoryCommand::kOpen, 0, 0, 1));
  ServerSays(session.open, kOpenMs, open);

  ClientSends(session.looks_head, kLooksMs, ArmoryCommand::kLooks, 0);
  std::vector<std::uint8_t> head;
  std::vector<std::uint8_t> tail;
  LookList(head, tail, AcquiredAtOpen(), false);
  Append(tail, Verdict(ArmoryCommand::kLooks, 0, 0, AcquiredAtOpen()));
  ServerSays(session.looks_head, kLooksMs, head);
  ServerSays(session.looks_tail, kLooksMs, tail);

  // Un rangement qui ouvre deux looks : la pièce, les looks, le verdict.
  ClientSends(session.deposit, kDepositMs, ArmoryCommand::kDeposit, kDepositBagSlot);
  std::vector<std::uint8_t> deposit = ro::test_support::ArmoryPieceFrame(
      {.piece_no = kDepositedPiece, .item_id = ItemOf(kOpenedRankA)});
  const auto acquired_after = static_cast<std::uint16_t>(AcquiredAtOpen() + 2);
  const std::array<std::uint32_t, 2> opened = {ItemOf(kOpenedRankA), ItemOf(kOpenedRankB)};
  Append(deposit, ro::test_support::ArmoryLookOpenedFrame(acquired_after, opened));
  Append(deposit, Verdict(ArmoryCommand::kDeposit, kDepositBagSlot, kDepositedPiece, 1));
  ServerSays(session.deposit, kDepositMs, deposit);

  // Une seconde demande, à la cadence : la liste repart du rang zéro.
  ClientSends(session.again, kAgainMs, ArmoryCommand::kLooks, 0);
  std::vector<std::uint8_t> again;
  LookList(again, again, acquired_after, true);
  Append(again, Verdict(ArmoryCommand::kLooks, 0, 0, acquired_after));
  ServerSays(session.again, kAgainMs, again);

  ClientSends(session.close, kCloseMs, ArmoryCommand::kClose, 0);
  return session;
}

void Play(ArmoryReplay& replay, const std::vector<CaptureSegment>& phase) {
  auto parsed = ro::test_support::ParseCapture(ro::test_support::SerializeCapture(phase));
  REQUIRE(parsed.has_value());
  const auto played = replay.Play(*parsed);
  INFO((played ? std::string() : played.error().detail));
  REQUIRE(played.has_value());
}

// La collection telle que la liste la donne : chaque look à sa place.
void CheckWhole(const ro::sim::ArmoryLooks& looks, bool opened) {
  REQUIRE(looks.complete());
  REQUIRE(looks.looks().size() == kLookCount);
  int sprites = 0;
  int garments = 0;
  int acquired = 0;
  for (std::uint16_t rank = 0; rank < kLookCount; ++rank) {
    const ro::sim::ArmoryLook& look = looks.looks()[rank];
    const ArmoryLookSpec expected = LookAt(rank, opened);
    CHECK(look.item_id == expected.item_id);
    CHECK(look.sprite == expected.sprite);
    sprites += look.sprite != 0 ? 1 : 0;
    garments += look.garment ? 1 : 0;
    acquired += look.acquired ? 1 : 0;
  }
  CHECK(sprites == kSpriteLooks);
  CHECK(garments == kGarmentLooks);
  CHECK(acquired == looks.acquired());
}

}  // namespace

TEST_CASE("Armurerie, rejeu : une séance avec sa collection de looks rend l'état attendu",
          "[net][armory][looks][replay]") {
  const SessionCapture session = BuildSession();
  Armory armory;
  ArmoryReplay replay(armory);

  Play(replay, session.open);
  REQUIRE(armory.open());
  CHECK(armory.looks().looks().empty());

  // Le premier morceau : la collection arrive, la demande reste en vol, et son
  // délai de grâce ne la lève pas.
  Play(replay, session.looks_head);
  CHECK(armory.looks().receiving());
  CHECK(armory.looks().looks().size() == kFirstChunk);
  CHECK(armory.InFlight(ArmoryCommand::kLooks, 0));
  CHECK(armory.ExpireOrders(kLooksMs + ro::sim::kArmoryOrderGraceMs + 1).empty());

  Play(replay, session.looks_tail);
  CHECK_FALSE(armory.looks().receiving());
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kLooks, 0));
  CHECK(armory.looks().acquired() == AcquiredAtOpen());
  CheckWhole(armory.looks(), false);
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->count == AcquiredAtOpen());

  // Le rangement ouvre deux looks, avant son verdict.
  const std::uint32_t before = armory.looks().revision();
  Play(replay, session.deposit);
  CHECK(armory.looks().revision() != before);
  CHECK(armory.looks().acquired() == AcquiredAtOpen() + 2);
  for (const std::uint16_t rank : {kOpenedRankA, kOpenedRankB}) {
    const ro::sim::ArmoryLook* const look = armory.looks().Find(ItemOf(rank));
    REQUIRE(look != nullptr);
    CHECK(look->acquired);
  }
  CheckWhole(armory.looks(), true);
  CHECK(armory.Find(kDepositedPiece) != nullptr);

  // La seconde demande remplace la liste par la même, à jour.
  Play(replay, session.again);
  CheckWhole(armory.looks(), true);
  CHECK(armory.looks().acquired() == AcquiredAtOpen() + 2);

  // La fermeture oublie la collection.
  Play(replay, session.close);
  CHECK_FALSE(armory.open());
  CHECK(armory.looks().looks().empty());
  CHECK_FALSE(armory.looks().complete());

  constexpr int kCommands = 5;
  CHECK(replay.tally().commands == kCommands);
  CHECK(replay.tally().ignored == 0);
  CHECK(replay.tally().foreign == 0);
}
