// LE REJEU SANS FENÊTRE D'UNE SESSION D'ARMURERIE.
//
// Une session complète — ouverture, liste de 3 000 pièces en sept morceaux,
// dépôt par place, retrait, pièce sortie puis rangée par son numéro, lot
// « Ranger l'équipement non porté » en deux passes, refus pour la vitesse —
// rejouée dans `sim::Armory` sans socket, et l'état final vérifié.
//
// 🔴 LA CAPTURE EST CONSTRUITE, ET ELLE EST FAITE POUR CÉDER LA PLACE À UNE
// VRAIE. Les trames sont posées dans des segments au format d'une capture sur
// disque (`support/armory_capture.h`), découpés en tranches qui ignorent les
// limites des trames, sérialisés, relus, puis rejoués : une capture du banc au
// même format se rejoue par le même chemin, en remplaçant `SessionCapture()`.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"

#include "support/armory_capture.h"
#include "support/armory_frames.h"

using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryWhere;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryReplay;
using ro::test_support::CaptureDirection;
using ro::test_support::CaptureSegment;

namespace {

constexpr std::uint16_t kPieceCount = 3000;
constexpr std::uint16_t kMaxPieces = 3100;
// Ce qu'une trame de liste porte au plus : 32 767 octets.
constexpr std::size_t kEntriesPerChunk = 436;
// La taille d'un segment de la capture : des tranches de flux qui coupent les
// trames n'importe où, comme le réseau.
constexpr std::size_t kSegmentBytes = 1400;
constexpr std::uint32_t kFirstItemId = 2101;
constexpr std::uint32_t kItemVariety = 5;
constexpr std::uint8_t kArmorType = 4;

// Les pièces qui ne sont pas rangées dans la liste d'ouverture.
constexpr std::uint32_t kOnMePiece = 10;
constexpr std::uint16_t kOnMeBagSlot = 30;
constexpr std::uint32_t kLyraPiece = 20;
constexpr std::uint32_t kAldricPiece = 30;
constexpr std::uint32_t kOrphanPiece = 40;
// Les gestes.
constexpr std::uint16_t kDepositBagSlot = 12;
constexpr std::uint32_t kDepositedPiece = kPieceCount + 1;
constexpr std::uint32_t kWithdrawnPiece = 100;
constexpr std::uint32_t kTooFastPiece = 200;
constexpr std::uint16_t kFirstBatch = 24;
constexpr std::uint16_t kSecondBatch = 3;
constexpr std::uint32_t kFirstUnwornPiece = kDepositedPiece + 1;

constexpr std::uint32_t kOpenMs = 0;
constexpr std::uint32_t kDepositMs = 1000;
constexpr std::uint32_t kWithdrawMs = 2000;
constexpr std::uint32_t kStorePieceMs = 3000;
constexpr std::uint32_t kUnwornMs = 5000;
constexpr std::uint32_t kTooFastMs = kUnwornMs + ro::sim::kArmoryUnwornCadenceMs + 100;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryWhere where) {
  return static_cast<std::uint8_t>(where);
}

[[nodiscard]] ArmoryEntrySpec Stored(std::uint32_t piece_no) {
  return ArmoryEntrySpec{
      .piece_no = piece_no,
      .flags = static_cast<std::uint8_t>(piece_no % 2 == 0 ? ro::net::kArmoryWearableFlag : 0),
      .item_id = kFirstItemId + piece_no % kItemVariety,
      .type = kArmorType,
      .location = ro::sim::kEquipShield};
}

[[nodiscard]] ArmoryEntrySpec Opening(std::uint32_t piece_no) {
  ArmoryEntrySpec entry = Stored(piece_no);
  if (piece_no == kOnMePiece) {
    entry.where = Wire(ArmoryWhere::kOnMe);
    entry.bag_slot = kOnMeBagSlot;
    entry.worn = ro::sim::kEquipShield;
  } else if (piece_no == kLyraPiece || piece_no == kAldricPiece || piece_no == kOrphanPiece) {
    entry.where = Wire(ArmoryWhere::kAway);
    entry.holder = piece_no == kLyraPiece ? 1 : piece_no == kAldricPiece ? 2 : 0;
  }
  return entry;
}

void Append(std::vector<std::uint8_t>& stream, const std::vector<std::uint8_t>& frame) {
  stream.insert(stream.end(), frame.begin(), frame.end());
}

// Le flux du serveur, coupé en segments comme le réseau le porterait.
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

std::vector<std::uint8_t> Verdict(ArmoryCommand command, ArmoryResult result, std::uint32_t arg,
                                  std::uint32_t piece_no, std::uint16_t count,
                                  std::uint16_t remaining = 0) {
  return ro::test_support::ArmoryVerdictFrame({.cmd = Wire(command),
                                               .result = Wire(result),
                                               .arg = arg,
                                               .piece_no = piece_no,
                                               .count = count,
                                               .remaining = remaining});
}

// Un objet quitte le sac : une trame qu'un autre traducteur sert, et que le
// rejeu doit laisser passer comme une vraie capture en porterait.
std::vector<std::uint8_t> LeavesBag(std::uint16_t bag_slot) {
  ro::proto::ZcDeleteItemFromBody removed;
  removed.index = bag_slot;
  removed.count = 1;
  return ro::proto::Encode(removed);
}

// LA SESSION, phase par phase : chacune est une suite de segments.
struct SessionCapture {
  std::vector<CaptureSegment> list_head;
  std::vector<CaptureSegment> list_tail;
  std::vector<CaptureSegment> deposit_sent;
  std::vector<CaptureSegment> deposit_done;
  std::vector<CaptureSegment> withdraw;
  std::vector<CaptureSegment> store_piece_sent;
  std::vector<CaptureSegment> store_piece_done;
  std::vector<CaptureSegment> first_batch;
  std::vector<CaptureSegment> rest;
};

// La moitié des morceaux part dans la tête, pour voir la liste en réception.
constexpr std::size_t kHeadChunks = 3;

[[nodiscard]] SessionCapture BuildSession() {
  SessionCapture session;

  ClientSends(session.list_head, kOpenMs, ArmoryCommand::kOpen, 0);
  std::vector<std::uint8_t> head =
      ro::test_support::ArmoryListStartFrame(kPieceCount, kMaxPieces, {"Lyra", "Aldric"});
  std::vector<std::uint8_t> tail;
  std::vector<ArmoryEntrySpec> chunk;
  std::size_t chunks = 0;
  for (std::uint32_t piece_no = 1; piece_no <= kPieceCount; ++piece_no) {
    chunk.push_back(Opening(piece_no));
    if (chunk.size() == kEntriesPerChunk || piece_no == kPieceCount) {
      Append(chunks < kHeadChunks ? head : tail, ro::test_support::ArmoryListFrame(chunk));
      chunk.clear();
      ++chunks;
    }
  }
  REQUIRE(chunks == 7);
  Append(tail, ro::test_support::ArmoryListEndFrame(kPieceCount));
  Append(tail, Verdict(ArmoryCommand::kOpen, ArmoryResult::kOk, 0, 0, kPieceCount));
  ServerSays(session.list_head, kOpenMs, head);
  ServerSays(session.list_tail, kOpenMs, tail);

  // Le dépôt par place : la pièce quitte le sac, entre dans l'armurerie.
  ClientSends(session.deposit_sent, kDepositMs, ArmoryCommand::kDeposit, kDepositBagSlot);
  std::vector<std::uint8_t> deposit = LeavesBag(kDepositBagSlot);
  Append(deposit, ro::test_support::ArmoryPieceFrame(Stored(kDepositedPiece)));
  Append(deposit,
         Verdict(ArmoryCommand::kDeposit, ArmoryResult::kOk, kDepositBagSlot, kDepositedPiece, 1));
  ServerSays(session.deposit_done, kDepositMs, deposit);

  // Le retrait : hors set, la pièce perd sa ligne.
  ClientSends(session.withdraw, kWithdrawMs, ArmoryCommand::kWithdraw, kWithdrawnPiece);
  std::vector<std::uint8_t> withdraw = ro::test_support::ArmoryPieceGoneFrame(kWithdrawnPiece);
  Append(withdraw,
         Verdict(ArmoryCommand::kWithdraw, ArmoryResult::kOk, kWithdrawnPiece, kWithdrawnPiece, 1));
  ServerSays(session.withdraw, kWithdrawMs, withdraw);

  // La pièce sortie, rangée par son numéro.
  ClientSends(session.store_piece_sent, kStorePieceMs, ArmoryCommand::kDepositPiece, kOnMePiece);
  std::vector<std::uint8_t> store = LeavesBag(kOnMeBagSlot);
  Append(store, ro::test_support::ArmoryPieceFrame(Stored(kOnMePiece)));
  Append(store,
         Verdict(ArmoryCommand::kDepositPiece, ArmoryResult::kOk, kOnMePiece, kOnMePiece, 1));
  ServerSays(session.store_piece_done, kStorePieceMs, store);

  // Le lot, première passe : 24 pièces, 3 restent.
  ClientSends(session.first_batch, kUnwornMs, ArmoryCommand::kDepositUnworn, 0);
  std::vector<std::uint8_t> first;
  for (std::uint32_t rank = 0; rank < kFirstBatch; ++rank) {
    Append(first, ro::test_support::ArmoryPieceFrame(Stored(kFirstUnwornPiece + rank)));
  }
  Append(first, Verdict(ArmoryCommand::kDepositUnworn, ArmoryResult::kOk, 0, 0, kFirstBatch,
                        kSecondBatch));
  ServerSays(session.first_batch, kUnwornMs, first);

  // Seconde passe, à la cadence ; puis un retrait refusé pour la vitesse.
  const std::uint32_t second_ms = kUnwornMs + ro::sim::kArmoryUnwornCadenceMs;
  ClientSends(session.rest, second_ms, ArmoryCommand::kDepositUnworn, 0);
  std::vector<std::uint8_t> second;
  for (std::uint32_t rank = kFirstBatch; rank < kFirstBatch + kSecondBatch; ++rank) {
    Append(second, ro::test_support::ArmoryPieceFrame(Stored(kFirstUnwornPiece + rank)));
  }
  Append(second, Verdict(ArmoryCommand::kDepositUnworn, ArmoryResult::kOk, 0, 0, kSecondBatch));
  ServerSays(session.rest, second_ms, second);
  ClientSends(session.rest, kTooFastMs, ArmoryCommand::kWithdraw, kTooFastPiece);
  ServerSays(session.rest, kTooFastMs,
             Verdict(ArmoryCommand::kWithdraw, ArmoryResult::kTooFast, kTooFastPiece, 0, 0));
  return session;
}

// Par le disque : sérialisée, relue. Ce que la capture du banc emprunterait.
[[nodiscard]] std::vector<CaptureSegment> ThroughFile(const std::vector<CaptureSegment>& phase) {
  auto parsed = ro::test_support::ParseCapture(ro::test_support::SerializeCapture(phase));
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == phase.size());
  return *parsed;
}

void Play(ArmoryReplay& replay, const std::vector<CaptureSegment>& phase) {
  const auto played = replay.Play(ThroughFile(phase));
  INFO((played ? std::string() : played.error().detail));
  REQUIRE(played.has_value());
}

}  // namespace

TEST_CASE("Armurerie, rejeu : une session complète rend l'état attendu", "[net][armory][replay]") {
  const SessionCapture session = BuildSession();
  Armory armory;
  ArmoryReplay replay(armory);

  // L'ouverture, la liste à moitié reçue.
  Play(replay, session.list_head);
  CHECK(armory.open());
  CHECK(armory.receiving());
  CHECK(armory.pieces().size() == kHeadChunks * kEntriesPerChunk);
  CHECK(armory.InFlight(ArmoryCommand::kOpen, 0));

  Play(replay, session.list_tail);
  CHECK_FALSE(armory.receiving());
  CHECK_FALSE(armory.list_incomplete());
  CHECK(armory.pieces().size() == kPieceCount);
  CHECK(armory.max_pieces() == kMaxPieces);
  CHECK(armory.orders().empty());
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->count == kPieceCount);
  const std::uint32_t listed = armory.revision();

  // Le dépôt : la place du sac est marquée jusqu'au verdict.
  Play(replay, session.deposit_sent);
  CHECK(armory.BagSlotPending(kDepositBagSlot));
  CHECK(armory.revision() == listed);
  Play(replay, session.deposit_done);
  CHECK_FALSE(armory.BagSlotPending(kDepositBagSlot));
  CHECK(armory.revision() != listed);

  Play(replay, session.withdraw);

  // La pièce sortie : marquée par son numéro jusqu'au verdict.
  Play(replay, session.store_piece_sent);
  CHECK(armory.PiecePending(kOnMePiece));
  REQUIRE(armory.Find(kOnMePiece) != nullptr);
  CHECK(armory.Find(kOnMePiece)->where == ArmoryWhere::kOnMe);
  CHECK(armory.Find(kOnMePiece)->item.client_slot == kOnMeBagSlot);
  Play(replay, session.store_piece_done);
  CHECK_FALSE(armory.PiecePending(kOnMePiece));

  // Le lot : la seconde passe n'est due qu'à la cadence.
  Play(replay, session.first_batch);
  CHECK(armory.unworn_running());
  CHECK_FALSE(armory.UnwornBatchDue(kUnwornMs + ro::sim::kArmoryUnwornCadenceMs - 1));
  CHECK(armory.UnwornBatchDue(kUnwornMs + ro::sim::kArmoryUnwornCadenceMs));

  Play(replay, session.rest);

  // ── L'état final ─────────────────────────────────────────────────────────
  CHECK(armory.open());
  CHECK_FALSE(armory.blocked());
  CHECK(armory.orders().empty());
  CHECK(armory.pieces().size() == kPieceCount + 1 - 1 + kFirstBatch + kSecondBatch);

  // Une pièce n'est jamais à deux endroits : un numéro, une entrée, en ordre.
  std::uint32_t previous = 0;
  for (const ro::sim::ArmoryPiece& piece : armory.pieces()) {
    CHECK(piece.piece_no > previous);
    previous = piece.piece_no;
  }

  CHECK(armory.Find(kWithdrawnPiece) == nullptr);
  REQUIRE(armory.Find(kDepositedPiece) != nullptr);
  CHECK(armory.Find(kDepositedPiece)->where == ArmoryWhere::kStored);
  REQUIRE(armory.Find(kFirstUnwornPiece + kFirstBatch + kSecondBatch - 1) != nullptr);

  const ro::sim::ArmoryPiece* stored_back = armory.Find(kOnMePiece);
  REQUIRE(stored_back != nullptr);
  CHECK(stored_back->where == ArmoryWhere::kStored);
  CHECK(stored_back->item.client_slot == 0);
  CHECK(stored_back->item.worn_at == 0);

  // Le refus pour la vitesse n'a rien changé, et sa pièce n'est plus marquée.
  const ro::sim::ArmoryPiece* refused = armory.Find(kTooFastPiece);
  REQUIRE(refused != nullptr);
  CHECK(refused->where == ArmoryWhere::kStored);
  CHECK_FALSE(armory.PiecePending(kTooFastPiece));
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->result == ArmoryResult::kTooFast);

  CHECK_FALSE(armory.unworn_running());
  CHECK(armory.unworn_stored() == kFirstBatch + kSecondBatch);

  CHECK(armory.HolderName(*armory.Find(kLyraPiece)) == "Lyra");
  CHECK(armory.HolderName(*armory.Find(kAldricPiece)) == "Aldric");
  CHECK(armory.HolderName(*armory.Find(kOrphanPiece)).empty());
  CHECK(armory.Find(2)->wearable_here);
  CHECK_FALSE(armory.Find(3)->wearable_here);

  // Ce que le rejeu a vu : chaque commande, et la trame étrangère passée deux
  // fois sans être prise pour une trame d'armurerie.
  constexpr int kCommands = 7;
  constexpr int kForeignFrames = 2;
  CHECK(replay.tally().commands == kCommands);
  CHECK(replay.tally().foreign == kForeignFrames);
  CHECK(replay.tally().ignored == 0);
}

TEST_CASE("Armurerie, rejeu : une capture abîmée est refusée", "[net][armory][replay]") {
  const SessionCapture session = BuildSession();
  std::vector<std::uint8_t> file = ro::test_support::SerializeCapture(session.withdraw);

  SECTION("un fichier coupé au milieu d'un segment") {
    file.pop_back();
    CHECK_FALSE(ro::test_support::ParseCapture(file).has_value());
  }
  SECTION("un sens inconnu") {
    constexpr std::uint8_t kNoDirection = 7;
    file[0] = kNoDirection;
    CHECK_FALSE(ro::test_support::ParseCapture(file).has_value());
  }
  SECTION("une trame d'armurerie mal formée arrête le rejeu") {
    std::vector<std::uint8_t> bad = ro::test_support::ArmoryPieceGoneFrame(0);
    Armory armory;
    ArmoryReplay replay(armory);
    const std::vector<CaptureSegment> segments = {
        CaptureSegment{.direction = CaptureDirection::kToClient, .at_ms = 0, .bytes = bad}};
    CHECK_FALSE(replay.Play(segments).has_value());
  }
}
