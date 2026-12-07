// LE REJEU D'UNE CAPTURE RÉELLE de l'organisation de l'armurerie (étage 3).
//
// Le robot du serveur a ouvert l'armurerie à 13 octets, rangé puis pris des
// dagues par gestes groupés — chacun avec un refus au milieu —, vu un
// rangement groupé arrêté par la base après un premier refus, marqué et
// verrouillé un set, essuyé les deux refus du verrou, copié ce set, déplacé
// un troisième devant lui, l'a déverrouillé, et lu dix lignes du journal.
// Elle se rejoue ici dans `sim::Armory`, sans fenêtre ni socket : chaque
// commande trouve son verdict, et l'état d'arrivée est celui de la base,
// rang, marque et verrou compris. Chacune de ces commandes, le client la rend
// aussi octet pour octet quand on la lui demande : ce que le serveur a lu.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_batch.h"
#include "ro/sim/session_settings.h"

#include "support/armory_capture.h"
#include "support/armory_text_capture.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"

#ifndef MOONCLIENT_CAPTURE_DIR
#define MOONCLIENT_CAPTURE_DIR "tests/net/captures"
#endif

using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryWhere;
using ro::test_support::ArmoryReplay;
using ro::test_support::CaptureGesture;

namespace {

constexpr std::string_view kCaptureFile = "armory_lot21abis.txt";
// Ce que la capture contient : ses gestes, préambule compris, ses paquets,
// ceux que le client a émis, et ses commandes d'armurerie.
constexpr std::size_t kGestureCount = 18;
constexpr std::size_t kPacketCount = 293;
constexpr std::size_t kClientPackets = 24;
constexpr int kClientCommands = 16;
// Les trois sets, dans l'ordre où ils naissent.
constexpr std::uint16_t kGuard = 1;
constexpr std::uint16_t kGuardCopy = 2;
constexpr std::uint16_t kThree = 3;
constexpr std::uint8_t kMark = 5;
// Les numéros de requête des deux gestes groupés.
constexpr std::uint32_t kDepositRequest = 0x2101;
constexpr std::uint32_t kWithdrawRequest = 0x2102;
// Le rang de l'entrée refusée, ce qui est fait, ce qui ne l'est pas.
constexpr std::uint32_t kRentalRank = 3;
constexpr std::uint16_t kDaggersStored = 4;
constexpr std::uint32_t kUnknownRank = 2;
constexpr std::uint16_t kDaggersTaken = 2;
// Les deux dagues reprises.
constexpr std::uint32_t kFirstDagger = 2;
constexpr std::uint32_t kSecondDagger = 3;
// LE RANGEMENT ARRÊTÉ : la location, la capuche, une dague, par leurs places
// du sac ; la location refusée en 1re, le lot arrêté par la base en 2e.
constexpr std::uint32_t kStoppedRequest = 0x2103;
constexpr std::uint32_t kRentalFirstRank = 1;
constexpr std::uint32_t kStoppedRank = 2;
constexpr std::uint16_t kStoppedEntries = 3;
// La page du journal.
constexpr std::uint32_t kLogLines = 10;

[[nodiscard]] std::string ReadCapture() {
  const std::filesystem::path path = std::filesystem::path(MOONCLIENT_CAPTURE_DIR) / kCaptureFile;
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Joue le geste suivant, dont le libellé doit commencer par `label`.
void PlayNext(ArmoryReplay& replay, std::span<const CaptureGesture> gestures, std::size_t& next,
              std::string_view label) {
  REQUIRE(next < gestures.size());
  INFO(gestures[next].label);
  REQUIRE(gestures[next].label.starts_with(label));
  REQUIRE(replay.Play(gestures[next].segments).has_value());
  ++next;
}

// Le dernier verdict est celui de `command`, jugé `result`, et plus rien
// n'attend.
void CheckVerdict(const Armory& armory, ArmoryCommand command, ArmoryResult result) {
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->command == command);
  CHECK(armory.last_verdict()->result == result);
  CHECK(armory.orders().empty());
}

// Une commande d'armurerie : [op:2][len:2][cmd:1][arg:4], puis sa queue.
constexpr std::size_t kCommandAt = 4;
constexpr std::size_t kArgAt = 5;
constexpr std::size_t kCommandHead = 9;
constexpr std::size_t kEntrySize = 4;
constexpr std::size_t kCursorSize = 8;
// L'instant de l'envoi, sans effet sur les octets.
constexpr std::uint32_t kSentAtMs = 1'000;
constexpr int kSilenceMs = 150;

[[nodiscard]] std::uint64_t LittleEndian(std::span<const std::uint8_t> bytes) {
  std::uint64_t value = 0;
  for (std::size_t rank = bytes.size(); rank > 0; --rank) {
    value = (value << 8U) | bytes[rank - 1];
  }
  return value;
}

// LA COMMANDE CAPTURÉE, relue en requête : ce que le joueur demande pour que
// le client émette ces octets.
[[nodiscard]] ro::net::ArmoryRequest RequestOf(std::span<const std::uint8_t> frame) {
  REQUIRE(frame.size() >= kCommandHead);
  ro::net::ArmoryRequest request{
      .command = static_cast<ArmoryCommand>(frame[kCommandAt]),
      .arg = static_cast<std::uint32_t>(LittleEndian(frame.subspan(kArgAt, kEntrySize)))};
  const std::span<const std::uint8_t> tail = frame.subspan(kCommandHead);
  switch (request.command) {
    case ArmoryCommand::kSetCreate:
    case ArmoryCommand::kSetRename:
    case ArmoryCommand::kSetCopy:
      for (const std::uint8_t letter : tail) {
        if (letter == 0) {
          break;
        }
        request.set_name.push_back(static_cast<char>(letter));
      }
      break;
    case ArmoryCommand::kSetPlace:
    case ArmoryCommand::kFavorite:
      REQUIRE(tail.size() == kEntrySize);
      request.piece_no = static_cast<std::uint32_t>(LittleEndian(tail));
      break;
    case ArmoryCommand::kWithdrawMany:
    case ArmoryCommand::kDepositMany:
      REQUIRE(tail.size() % kEntrySize == 0);
      for (std::size_t at = 0; at < tail.size(); at += kEntrySize) {
        request.entries.push_back(
            static_cast<std::uint32_t>(LittleEndian(tail.subspan(at, kEntrySize))));
      }
      break;
    case ArmoryCommand::kLog:
      REQUIRE(tail.size() == kCursorSize);
      request.log_before = LittleEndian(tail);
      break;
    default:
      break;
  }
  return request;
}

[[nodiscard]] const ro::sim::ArmorySet& SetOf(const Armory& armory, std::uint16_t set_no) {
  const ro::sim::ArmorySet* const set = armory.FindSet(set_no);
  REQUIRE(set != nullptr);
  return *set;
}

}  // namespace

TEST_CASE("Armurerie, rejeu : l'organisation rend l'état de la base",
          "[net][armory][replay][organize]") {
  const auto capture = ro::test_support::ParseTextCapture(ReadCapture());
  REQUIRE(capture.has_value());
  const std::span<const CaptureGesture> gestures = capture->gestures;
  REQUIRE(gestures.size() == kGestureCount);
  std::size_t packets = 0;
  std::size_t sent = 0;
  for (const CaptureGesture& gesture : gestures) {
    packets += gesture.segments.size();
    sent += static_cast<std::size_t>(
        std::ranges::count(gesture.segments, ro::test_support::CaptureDirection::kToServer,
                           &ro::test_support::CaptureSegment::direction));
  }
  CHECK(packets == kPacketCount);
  CHECK(sent == kClientPackets);
  REQUIRE(capture->expected_pieces.size() == 3);
  REQUIRE(capture->expected_sets.size() == 3);

  Armory armory;
  ArmoryReplay replay(armory);
  std::size_t next = 0;
  REQUIRE(replay.Play(gestures[next].segments).has_value());
  ++next;
  PlayNext(replay, gestures, next, "annoncer");
  PlayNext(replay, gestures, next, "ouvrir en 13 octets");
  CHECK(armory.open());
  CheckVerdict(armory, ArmoryCommand::kOpen, ArmoryResult::kOk);
  PlayNext(replay, gestures, next, "ranger l'épée");

  // RANGER QUATRE DAGUES ET UNE LOCATION : la location, troisième, est
  // refusée, et les dagues d'après passent quand même.
  PlayNext(replay, gestures, next, "ranger x4");
  CheckVerdict(armory, ArmoryCommand::kDepositMany, ArmoryResult::kRental);
  CHECK(armory.last_verdict()->arg == kDepositRequest);
  CHECK(armory.last_verdict()->piece_no == kRentalRank);
  CHECK(armory.last_verdict()->count == kDaggersStored);
  CHECK(armory.last_verdict()->remaining == 1);
  CHECK(armory.pieces().size() == 1 + kDaggersStored);

  // PRENDRE TROIS PIÈCES DONT UNE INCONNUE : la deuxième est refusée, la
  // troisième sort quand même.
  PlayNext(replay, gestures, next, "prendre x3");
  CheckVerdict(armory, ArmoryCommand::kWithdrawMany, ArmoryResult::kNoPiece);
  CHECK(armory.last_verdict()->arg == kWithdrawRequest);
  CHECK(armory.last_verdict()->piece_no == kUnknownRank);
  CHECK(armory.last_verdict()->count == kDaggersTaken);
  CHECK(armory.last_verdict()->remaining == 1);
  CHECK(armory.Find(kFirstDagger) == nullptr);
  CHECK(armory.Find(kSecondDagger) == nullptr);

  // RANGER TROIS OBJETS DONT LA BASE ARRÊTE LE DEUXIÈME : le premier refus,
  // la location, précède l'arrêt, que le verdict dit à part. Rien n'entre.
  const std::size_t pieces_before = armory.pieces().size();
  PlayNext(replay, gestures, next, "ranger la location");
  CheckVerdict(armory, ArmoryCommand::kDepositMany, ArmoryResult::kRental);
  const ro::sim::ArmoryVerdict stopped = *armory.last_verdict();
  CHECK(stopped.arg == kStoppedRequest);
  CHECK(stopped.count == 0);
  CHECK(stopped.remaining == kStoppedEntries);
  CHECK(armory.pieces().size() == pieces_before);
  // LE LOT DU CLIENT EN LIT L'ARRÊT : il s'arrête sur l'échec de la base, et
  // garde la location pour premier refus. Ses places sont celles de la
  // commande capturée.
  const auto asked =
      std::ranges::find(gestures[next - 1].segments, ro::test_support::CaptureDirection::kToServer,
                        &ro::test_support::CaptureSegment::direction);
  REQUIRE(asked != gestures[next - 1].segments.end());
  const std::vector<std::uint32_t> places = RequestOf(asked->bytes).entries;
  REQUIRE(places.size() == kStoppedEntries);
  ro::sim::ArmoryBatch batch;
  REQUIRE(batch.Start(ArmoryCommand::kDepositMany, places));
  batch.NoteSent(kStoppedRequest, 0);
  REQUIRE(batch.ReceiveVerdict(stopped));
  CHECK(batch.tally().stopped);
  CHECK(batch.tally().not_done == kStoppedEntries);
  CHECK(batch.tally().first_refusal == ArmoryResult::kRental);
  CHECK(batch.tally().first_refused_entry == places[kRentalFirstRank - 1]);
  CHECK(batch.tally().stop_refusal == ArmoryResult::kFail);
  CHECK(((stopped.piece_no >> ro::sim::kArmoryManyStopShift) & ro::sim::kArmoryManyByteMask) ==
        kStoppedRank);

  // LE SET NAÎT SANS MARQUE : le serveur l'écrit après sa trame.
  PlayNext(replay, gestures, next, "créer le set");
  CHECK(SetOf(armory, kGuard).color == 0);
  CHECK_FALSE(SetOf(armory, kGuard).locked);
  PlayNext(replay, gestures, next, "poser l'épée");

  // LA MARQUE ET LE VERROU, puis les deux refus du verrou.
  PlayNext(replay, gestures, next, "marquer");
  CheckVerdict(armory, ArmoryCommand::kSetStyle, ArmoryResult::kOk);
  CHECK(SetOf(armory, kGuard).color == kMark);
  CHECK(SetOf(armory, kGuard).locked);
  PlayNext(replay, gestures, next, "un refus : renommer");
  CheckVerdict(armory, ArmoryCommand::kSetRename, ArmoryResult::kSetLocked);
  CHECK(SetOf(armory, kGuard).name == "Garde");
  PlayNext(replay, gestures, next, "un refus : ôter");
  CheckVerdict(armory, ArmoryCommand::kSetClear, ArmoryResult::kSetLocked);
  CHECK(SetOf(armory, kGuard).places.size() == 1);
  // LE SET VERROUILLÉ N'ATTEND PLUS RIEN : ses deux refus l'ont levé.
  CHECK_FALSE(armory.SetPending(kGuard));

  // LA COPIE GARDE LA MARQUE, et naît déverrouillée.
  PlayNext(replay, gestures, next, "copier");
  CheckVerdict(armory, ArmoryCommand::kSetCopy, ArmoryResult::kOk);
  CHECK(SetOf(armory, kGuardCopy).color == kMark);
  CHECK_FALSE(SetOf(armory, kGuardCopy).locked);
  CHECK(SetOf(armory, kGuard).locked);
  PlayNext(replay, gestures, next, "créer le set");

  // LE DÉPLACEMENT renumérote les trois sets, chacun par sa trame, et le
  // verdict les compte. La marque de chacun survit à sa trame.
  PlayNext(replay, gestures, next, "déplacer");
  CheckVerdict(armory, ArmoryCommand::kSetMove, ArmoryResult::kOk);
  CHECK(armory.last_verdict()->count == 3);
  CHECK(SetOf(armory, kThree).order < SetOf(armory, kGuard).order);
  CHECK(SetOf(armory, kGuard).order < SetOf(armory, kGuardCopy).order);
  CHECK(SetOf(armory, kGuard).locked);
  CHECK(SetOf(armory, kGuardCopy).color == kMark);

  PlayNext(replay, gestures, next, "déverrouiller");
  CheckVerdict(armory, ArmoryCommand::kSetStyle, ArmoryResult::kOk);
  CHECK_FALSE(SetOf(armory, kGuard).locked);
  CHECK(SetOf(armory, kGuard).color == kMark);

  // LE JOURNAL : dix lignes, et d'autres plus anciennes.
  PlayNext(replay, gestures, next, "lire");
  CheckVerdict(armory, ArmoryCommand::kLog, ArmoryResult::kOk);
  CHECK(armory.last_verdict()->arg == kLogLines);
  CHECK(armory.last_verdict()->count == kLogLines);
  CHECK(armory.last_verdict()->remaining == 1);
  const ro::sim::ArmoryJournal& journal = armory.journal();
  CHECK(journal.lines().size() == kLogLines);
  CHECK(journal.read());
  CHECK(journal.more());
  CHECK_FALSE(journal.asking());
  // LES PLUS RÉCENTES D'ABORD, et chaque curseur sous le précédent.
  for (std::size_t rank = 1; rank < journal.lines().size(); ++rank) {
    CHECK(journal.lines()[rank].cursor < journal.lines()[rank - 1].cursor);
  }

  // L'ÉTAT FINAL, tel que la base le donnait.
  REQUIRE(next + 1 == gestures.size());
  CHECK(armory.pieces().size() == capture->expected_pieces.size());
  for (const ro::test_support::CapturedPiece& expected : capture->expected_pieces) {
    INFO("pièce " << expected.piece_no);
    const ro::sim::ArmoryPiece* const piece = armory.Find(expected.piece_no);
    REQUIRE(piece != nullptr);
    CHECK((piece->where == ArmoryWhere::kStored) == expected.stored);
    CHECK(piece->item.item_id == expected.item_id);
    CHECK(piece->item.refine_level == expected.refine);
    CHECK(piece->item.favorite == expected.favorite);
  }
  CHECK(armory.sets().size() == capture->expected_sets.size());
  for (const ro::test_support::CapturedSet& expected : capture->expected_sets) {
    INFO("set " << expected.set_no);
    const ro::sim::ArmorySet& set = SetOf(armory, expected.set_no);
    CHECK(set.name == expected.name);
    CHECK(static_cast<int>(set.kind) == expected.kind);
    CHECK(static_cast<int>(set.job) == expected.job);
    CHECK(set.places.size() == expected.places.size());
    REQUIRE(expected.order.has_value());
    REQUIRE(expected.color.has_value());
    REQUIRE(expected.locked.has_value());
    CHECK(static_cast<int>(set.order) == *expected.order);
    CHECK(static_cast<int>(set.color) == *expected.color);
    CHECK(set.locked == *expected.locked);
  }

  PlayNext(replay, gestures, next, "fermer");
  CHECK_FALSE(armory.open());
  CHECK(replay.tally().commands == kClientCommands);
  CHECK(replay.tally().ignored == 0);
}

TEST_CASE("Armurerie, rejeu : le client émet chaque commande capturée, octet pour octet",
          "[net][armory][replay][organize]") {
  // LE ROBOT DU SERVEUR A ÉMIS CES COMMANDES, et le serveur les a lues : le
  // client qui les demande doit produire les mêmes octets. Chacune part d'une
  // armurerie neuve, sans commande en vol, et l'ouverture y prend son premier
  // numéro, celui de la capture.
  const auto capture = ro::test_support::ParseTextCapture(ReadCapture());
  REQUIRE(capture.has_value());
  ro::test::LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = ro::test::Connect(server);
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  session.armory_organize_served = true;
  int compared = 0;
  for (const CaptureGesture& gesture : capture->gestures) {
    for (const ro::test_support::CaptureSegment& segment : gesture.segments) {
      if (segment.direction != ro::test_support::CaptureDirection::kToServer ||
          segment.bytes.size() < kCommandHead ||
          LittleEndian(std::span(segment.bytes).first(2)) !=
              ro::proto::CzMoonlightArmoryCmd::kOpcode) {
        continue;
      }
      INFO(gesture.label);
      Armory armory;
      REQUIRE(ro::net::RequestArmory(link, session, armory, RequestOf(segment.bytes), kSentAtMs));
      CHECK(server.Receive(segment.bytes.size()) == segment.bytes);
      ++compared;
    }
  }
  CHECK(compared == kClientCommands);
  CHECK(server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Armurerie, rejeu : un set attendu dit son rang, sa marque et son verrou",
          "[net][armory][replay][organize]") {
  const auto parsed = ro::test_support::ParseTextCapture(
      "#   set 1 : 'Garde', genre 0, job 65535, places {1: 1}, rang 2, marque 5, verrouillé\n"
      "#   set 3 : 'Trois', genre 0, job 65535, places {}, rang 1, marque 0, ouvert\n"
      "#   set 4 : 'Vieux', genre 0, job 65535, places {}\n");
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->expected_sets.size() == 3);
  const ro::test_support::CapturedSet& guard = parsed->expected_sets[0];
  CHECK(guard.order == 2);
  CHECK(guard.color == 5);
  CHECK(guard.locked == true);
  const ro::test_support::CapturedSet& three = parsed->expected_sets[1];
  CHECK(three.order == 1);
  CHECK(three.color == 0);
  CHECK(three.locked == false);
  CHECK(three.places.empty());
  // Une capture d'avant l'organisation ne dit rien de tout cela.
  const ro::test_support::CapturedSet& old = parsed->expected_sets[2];
  CHECK_FALSE(old.order.has_value());
  CHECK_FALSE(old.color.has_value());
  CHECK_FALSE(old.locked.has_value());
}
