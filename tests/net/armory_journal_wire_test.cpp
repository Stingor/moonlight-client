// LE JOURNAL DE L'ARMURERIE SUR LE FIL — la trame `ZC 0x0F87`, écrite octet
// par octet, et ce que `sim::Armory` en garde : la page la plus récente
// remplace le journal, une plus ancienne s'y ajoute, le verdict dit s'il en
// reste ; une trame qui ment sur son compte ou sur son ordre est refusée.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_journal.h"

#include "support/armory_frames.h"
#include "support/net_frames.h"

using ro::net::ApplyArmoryFrame;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLogAction;
using ro::sim::ArmoryResult;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryLogFrame;
using ro::test_support::ArmoryLogLineSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kNowMs = 10'000;
constexpr std::uint32_t kPage = 50;
// Le compte d'une trame qui n'en porte qu'une ligne.
constexpr std::uint16_t kLiedCount = 2;
// [op:2][len:2][count:2].
constexpr std::size_t kLogHeadBytes = 6;
// Une heure du journal, en secondes UNIX.
constexpr std::uint32_t kWhen = 1'790'000'000;
constexpr std::uint32_t kPiece = 4242;
constexpr std::uint32_t kItem = 2301;
constexpr std::uint8_t kRefine = 7;
constexpr std::uint8_t kGrade = 2;
constexpr std::uint32_t kCard = 4001;
constexpr std::uint16_t kOption = 25;
constexpr std::int16_t kOptionValue = -3;
constexpr std::uint16_t kSet = 3;
constexpr std::uint8_t kSlot = 12;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryLogAction action) {
  return static_cast<std::uint8_t>(action);
}

[[nodiscard]] Armory Opened() {
  Armory armory;
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(0, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(0)), armory) == FrameOutcome::kApplied);
  REQUIRE(armory.open());
  return armory;
}

[[nodiscard]] FrameOutcome Apply(const std::vector<std::uint8_t>& frame, Armory& armory) {
  return ApplyArmoryFrame(FrameOf(frame), armory);
}

// LA DEMANDE D'UNE PAGE, de la taille que le journal donne, telle que
// `RequestArmory` l'inscrit.
void Ask(Armory& armory, std::uint64_t before, std::uint32_t now_ms = kNowMs) {
  const std::uint32_t limit = armory.journal().next_limit();
  armory.NoteSent(ArmoryCommand::kLog, limit, now_ms);
  armory.NoteLogAsked(before, limit);
}

// Le verdict d'une demande de `limit` lignes : `count` lignes, et `more`
// s'il en reste.
[[nodiscard]] FrameOutcome Verdict(Armory& armory, std::uint16_t count, bool more,
                                   ArmoryResult result = ArmoryResult::kOk,
                                   std::uint32_t limit = kPage) {
  return Apply(ArmoryVerdictFrame({.cmd = static_cast<std::uint8_t>(ArmoryCommand::kLog),
                                   .result = static_cast<std::uint8_t>(result),
                                   .arg = limit,
                                   .count = count,
                                   .remaining = static_cast<std::uint16_t>(more ? 1 : 0)}),
               armory);
}

[[nodiscard]] ArmoryLogLineSpec Line(std::uint64_t cursor, ArmoryLogAction action,
                                     ArmoryLogAction cause = {}) {
  return ArmoryLogLineSpec{.cursor = cursor,
                           .time = kWhen,
                           .action = Wire(action),
                           .cause = Wire(cause),
                           .piece_no = kPiece,
                           .item_id = kItem,
                           .char_name = "Lyra"};
}

}  // namespace

TEST_CASE("Journal : une ligne se lit champ par champ", "[net][armory][organize][log]") {
  const std::vector<ArmoryLogLineSpec> lines = {
      ArmoryLogLineSpec{.cursor = 0x0102030405060708,
                        .time = kWhen,
                        .action = Wire(ArmoryLogAction::kSetPlace),
                        .cause = Wire(ArmoryLogAction::kSetWear),
                        .piece_no = kPiece,
                        .set_no = kSet,
                        .slot = kSlot,
                        .detail = -1,
                        .amount = 3,
                        .amount_left = 4,
                        .item_id = kItem,
                        .refine = kRefine,
                        .grade = kGrade,
                        .first_card = kCard,
                        .option_id = kOption,
                        .option_value = kOptionValue,
                        .char_name = "Lyra",
                        .set_name = "Garde",
                        .set_name_was = "Ancien nom qui remplit 24"}};
  const std::vector<std::uint8_t> frame = ArmoryLogFrame(lines);
  REQUIRE(frame.size() == kLogHeadBytes + ro::test_support::kArmoryLogLineBytes);
  const auto decoded = ro::net::DecodeArmoryLog(frame);
  REQUIRE(decoded.has_value());
  REQUIRE(decoded->size() == 1);
  const ro::sim::ArmoryLogLine& line = decoded->front();
  CHECK(line.cursor == 0x0102030405060708);
  CHECK(line.time_unix_s == kWhen);
  CHECK(line.action == Wire(ArmoryLogAction::kSetPlace));
  CHECK(line.cause == Wire(ArmoryLogAction::kSetWear));
  CHECK(line.piece_no == kPiece);
  CHECK(line.set_no == kSet);
  CHECK(line.slot == kSlot);
  CHECK(line.detail == -1);
  CHECK(line.amount == 3);
  CHECK(line.amount_left == 4);
  CHECK(line.item.item_id == kItem);
  CHECK(line.item.refine_level == kRefine);
  CHECK(line.item.grade == kGrade);
  CHECK(line.item.cards[0] == kCard);
  CHECK(line.item.options[0].id == kOption);
  CHECK(line.item.options[0].value == kOptionValue);
  CHECK(line.char_name == "Lyra");
  CHECK(line.set_name == "Garde");
  // UN NOM QUI REMPLIT SON CHAMP n'a pas de terminateur.
  CHECK(line.set_name_was == "Ancien nom qui remplit 2");
}

TEST_CASE("Journal : un nom accentué se lit en UTF-8", "[net][armory][organize][log]") {
  // Le personnage est écrit par le jeu, en 1252 ; un set, par notre saisie en
  // UTF-8, ou par un autre client en 1252.
  const std::vector<ArmoryLogLineSpec> lines = {
      ArmoryLogLineSpec{.cursor = 1,
                        .action = Wire(ArmoryLogAction::kSetRename),
                        .char_name = "\xC9lise",
                        .set_name = "Pe\xC3\xB1"
                                    "a",
                        .set_name_was = "Pe\xF1"
                                        "a"}};
  const auto decoded = ro::net::DecodeArmoryLog(ArmoryLogFrame(lines));
  REQUIRE(decoded.has_value());
  REQUIRE(decoded->size() == 1);
  CHECK(decoded->front().char_name == "\xC3\x89lise");
  CHECK(decoded->front().set_name ==
        "Pe\xC3\xB1"
        "a");
  CHECK(decoded->front().set_name_was ==
        "Pe\xC3\xB1"
        "a");
}

TEST_CASE("Journal : une trame qui ment est refusée", "[net][armory][organize][log]") {
  SECTION("sur son compte") {
    const std::vector<ArmoryLogLineSpec> lines = {Line(2, ArmoryLogAction::kDeposit)};
    CHECK_FALSE(ro::net::DecodeArmoryLog(ArmoryLogFrame(lines, kLiedCount)).has_value());
  }
  SECTION("sur son ordre") {
    const std::vector<ArmoryLogLineSpec> lines = {Line(2, ArmoryLogAction::kDeposit),
                                                  Line(2, ArmoryLogAction::kWithdraw)};
    CHECK_FALSE(ro::net::DecodeArmoryLog(ArmoryLogFrame(lines)).has_value());
  }
  SECTION("par un curseur nul") {
    const std::vector<ArmoryLogLineSpec> lines = {Line(0, ArmoryLogAction::kDeposit)};
    CHECK_FALSE(ro::net::DecodeArmoryLog(ArmoryLogFrame(lines)).has_value());
  }
  SECTION("par une queue qui n'est pas faite de lignes entières") {
    const std::vector<ArmoryLogLineSpec> lines = {Line(2, ArmoryLogAction::kDeposit),
                                                  Line(1, ArmoryLogAction::kWithdraw)};
    // Un octet de trop après la première ligne, puis une ligne amputée d'un
    // octet : le compte des lignes entières dit vrai dans les deux cas.
    const std::vector<std::uint8_t> one = ArmoryLogFrame(std::span(lines).first(1));
    std::vector<std::uint8_t> longer = one;
    longer.push_back(0);
    CHECK_FALSE(ro::net::DecodeArmoryLog(ro::test_support::Sealed(longer)).has_value());
    std::vector<std::uint8_t> shorter = ArmoryLogFrame(lines, std::uint16_t{1});
    shorter.pop_back();
    CHECK_FALSE(ro::net::DecodeArmoryLog(ro::test_support::Sealed(shorter)).has_value());
  }
  SECTION("une page vide se lit") {
    CHECK(ro::net::DecodeArmoryLog(ArmoryLogFrame({})).has_value());
  }
}

TEST_CASE("Journal : la page récente remplace, l'ancienne s'ajoute",
          "[net][armory][organize][log]") {
  Armory armory = Opened();
  CHECK_FALSE(armory.journal().read());

  Ask(armory, 0);
  const std::vector<ArmoryLogLineSpec> newest = {Line(9, ArmoryLogAction::kDeposit),
                                                 Line(8, ArmoryLogAction::kWithdraw)};
  REQUIRE(Apply(ArmoryLogFrame(newest), armory) == FrameOutcome::kApplied);
  CHECK(armory.journal().asking());
  REQUIRE(Verdict(armory, 2, true) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.journal().asking());
  CHECK(armory.journal().read());
  CHECK(armory.journal().more());
  REQUIRE(armory.journal().lines().size() == 2);
  CHECK(armory.journal().oldest_cursor() == 8);

  // LA PAGE D'AVANT s'ajoute ; une ligne qui ne la précède pas est écartée.
  Ask(armory, armory.journal().oldest_cursor());
  const std::vector<ArmoryLogLineSpec> older = {Line(8, ArmoryLogAction::kWithdraw),
                                                Line(5, ArmoryLogAction::kSetCreate)};
  REQUIRE(Apply(ArmoryLogFrame(older), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 2, false) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.journal().more());
  REQUIRE(armory.journal().lines().size() == 3);
  CHECK(armory.journal().lines()[2].cursor == 5);

  // RELUE SANS CURSEUR, elle remplace tout.
  Ask(armory, 0);
  const std::vector<ArmoryLogLineSpec> again = {Line(10, ArmoryLogAction::kFavorite)};
  REQUIRE(Apply(ArmoryLogFrame(again), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 1, false) == FrameOutcome::kApplied);
  REQUIRE(armory.journal().lines().size() == 1);
  CHECK(armory.journal().lines()[0].cursor == 10);
}

TEST_CASE("Journal : refusé, il reste tel qu'il était", "[net][armory][organize][log]") {
  Armory armory = Opened();
  Ask(armory, 0);
  const std::vector<ArmoryLogLineSpec> newest = {Line(9, ArmoryLogAction::kDeposit)};
  REQUIRE(Apply(ArmoryLogFrame(newest), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 1, true) == FrameOutcome::kApplied);
  const std::uint32_t revision = armory.journal().revision();

  Ask(armory, armory.journal().oldest_cursor());
  REQUIRE(Verdict(armory, 0, false, ArmoryResult::kTooFast) == FrameOutcome::kApplied);
  CHECK(armory.journal().revision() != revision);
  CHECK_FALSE(armory.journal().asking());
  CHECK(armory.journal().more());
  CHECK(armory.journal().lines().size() == 1);
}

TEST_CASE("Journal : une page arrivée sans ses lignes ne passe pas pour fraîche",
          "[net][armory][organize][log]") {
  Armory armory = Opened();
  Ask(armory, 0);
  const std::vector<ArmoryLogLineSpec> first = {Line(9, ArmoryLogAction::kDeposit),
                                                Line(8, ArmoryLogAction::kWithdraw)};
  REQUIRE(Apply(ArmoryLogFrame(first), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 2, true) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.journal().unreadable());

  const std::vector<ArmoryLogLineSpec> fresh = {Line(10, ArmoryLogAction::kFavorite)};
  SECTION("illisible") {
    Ask(armory, 0);
    CHECK(Apply(ArmoryLogFrame(fresh, kLiedCount), armory) == FrameOutcome::kUndecodable);
    REQUIRE(Verdict(armory, 1, false) == FrameOutcome::kApplied);
  }
  SECTION("perdue") {
    Ask(armory, 0);
    REQUIRE(Verdict(armory, 1, false) == FrameOutcome::kApplied);
  }
  SECTION("moins de lignes que son verdict n'en compte") {
    Ask(armory, 0);
    REQUIRE(Apply(ArmoryLogFrame(fresh), armory) == FrameOutcome::kApplied);
    REQUIRE(Verdict(armory, 2, false) == FrameOutcome::kApplied);
  }
  CHECK_FALSE(armory.journal().asking());
  CHECK(armory.journal().unreadable());
  // CE QUI ÉTAIT LU RESTE, sans se croire relu.
  REQUIRE(armory.journal().lines().size() == 2);
  CHECK(armory.journal().lines()[0].cursor == 9);
  CHECK(armory.journal().more());
  // LA DEMANDE SUIVANTE repart sans la marque.
  Ask(armory, 0);
  CHECK_FALSE(armory.journal().unreadable());
}

TEST_CASE("Journal : sans demande ni armurerie tenue, une page ne compte pas",
          "[net][armory][organize][log]") {
  const std::vector<ArmoryLogLineSpec> newest = {Line(9, ArmoryLogAction::kDeposit)};
  SECTION("sans demande") {
    Armory armory = Opened();
    REQUIRE(Apply(ArmoryLogFrame(newest), armory) == FrameOutcome::kApplied);
    CHECK(armory.journal().lines().empty());
  }
  SECTION("armurerie non tenue") {
    Armory armory;
    CHECK(Apply(ArmoryLogFrame(newest), armory) == FrameOutcome::kIgnored);
  }
  SECTION("rendue, elle oublie le journal") {
    Armory armory = Opened();
    Ask(armory, 0);
    REQUIRE(Apply(ArmoryLogFrame(newest), armory) == FrameOutcome::kApplied);
    REQUIRE(Verdict(armory, 1, false) == FrameOutcome::kApplied);
    armory.Close();
    CHECK(armory.journal().lines().empty());
    CHECK_FALSE(armory.journal().read());
  }
}

TEST_CASE("Journal : une page restée sans verdict n'attend plus", "[net][armory][organize][log]") {
  Armory armory = Opened();
  Ask(armory, 0);
  REQUIRE(armory.journal().asking());
  const std::vector<ro::sim::ArmoryOrder> expired =
      armory.ExpireOrders(kNowMs + ro::sim::kArmoryOrderGraceMs + 1);
  REQUIRE(expired.size() == 1);
  CHECK_FALSE(armory.journal().asking());
  CHECK_FALSE(armory.journal().read());
}

TEST_CASE("Journal : la réponse en retard d'une demande expirée ne passe pas pour la suivante",
          "[net][armory][organize][log]") {
  constexpr std::uint32_t kLaterMs = kNowMs + ro::sim::kArmoryOrderGraceMs + 1;
  Armory armory = Opened();
  Ask(armory, 0);
  REQUIRE(armory.ExpireOrders(kLaterMs).size() == 1);
  // LA DEMANDE SUIVANTE PREND UNE AUTRE TAILLE.
  CHECK(armory.journal().next_limit() == kPage - 1);
  Ask(armory, 0, kLaterMs);
  CHECK(armory.journal().asked_limit() == kPage - 1);

  // LA RÉPONSE DE LA PREMIÈRE arrive : ni sa page ni son verdict ne comptent.
  const std::vector<ArmoryLogLineSpec> late = {Line(5, ArmoryLogAction::kDeposit)};
  REQUIRE(Apply(ArmoryLogFrame(late), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 1, true) == FrameOutcome::kApplied);
  CHECK(armory.journal().asking());
  CHECK_FALSE(armory.journal().read());
  CHECK(armory.journal().lines().empty());
  CHECK(armory.InFlight(ArmoryCommand::kLog, kPage - 1));

  // LA SIENNE se lit.
  const std::vector<ArmoryLogLineSpec> own = {Line(9, ArmoryLogAction::kWithdraw),
                                              Line(8, ArmoryLogAction::kDeposit)};
  REQUIRE(Apply(ArmoryLogFrame(own), armory) == FrameOutcome::kApplied);
  REQUIRE(Verdict(armory, 2, false, ArmoryResult::kOk, kPage - 1) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.journal().asking());
  CHECK(armory.journal().read());
  CHECK_FALSE(armory.journal().more());
  REQUIRE(armory.journal().lines().size() == 2);
  CHECK(armory.journal().lines()[0].cursor == 9);
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kLog, kPage - 1));
}

TEST_CASE("Journal : les tailles de page reviennent après un tour",
          "[sim][armory][organize][log]") {
  ro::sim::ArmoryJournal journal;
  CHECK(journal.next_limit() == kPage);
  for (int expired = 1; expired < ro::sim::kArmoryLogPageSizes; ++expired) {
    journal.Expire();
    CHECK(journal.next_limit() == kPage - static_cast<std::uint32_t>(expired));
  }
  journal.Expire();
  CHECK(journal.next_limit() == kPage);
  // UN OUBLI GARDE LE COMPTE : une réponse en retard peut encore venir.
  journal.Expire();
  journal.Forget();
  CHECK(journal.next_limit() == kPage - 1);
}

TEST_CASE("Journal : le staff ne se nomme pas", "[sim][armory][organize][log]") {
  ro::sim::ArmoryLogLine line;
  line.action = Wire(ArmoryLogAction::kDeposit);
  CHECK_FALSE(ro::sim::ArmoryLogByStaff(line));
  line.cause = Wire(ArmoryLogAction::kStaffRestore);
  CHECK(ro::sim::ArmoryLogByStaff(line));
  line.cause = 0;
  line.action = Wire(ArmoryLogAction::kStaffSettle);
  CHECK(ro::sim::ArmoryLogByStaff(line));
  line.action = Wire(ArmoryLogAction::kStaffRestored);
  CHECK(ro::sim::ArmoryLogByStaff(line));
}
