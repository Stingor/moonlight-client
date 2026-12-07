// L'ARMURERIE SUR LE FIL — `CZ 0x0F7A`, `ZC 0x0F7B` à `0x0F80` — et son état.
//
// Les trames sont bâties octet par octet d'après les dispositions du plan, pas
// par l'encodeur engendré. Une trame mal formée n'applique RIEN : la révision
// de l'armurerie le prouve, elle ne bouge pas.

#include "ro/net/armory.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/connection.h"
#include "ro/net/server_rules.h"
#include "ro/net/world_update.h"
#include "ro/proto/map_packets.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/session_settings.h"
#include "ro/sim/world.h"

#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using ro::net::ApplyArmoryFrame;
using ro::net::FrameOutcome;
using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryPiece;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryWhere;
using ro::test::Connect;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryPieceFrame;
using ro::test_support::ArmoryPieceGoneFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::ArmoryVerdictSpec;
using ro::test_support::FrameOf;

namespace {

constexpr std::uint32_t kSword = 1116;
constexpr std::uint32_t kGuard = 2101;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint8_t kArmorType = 4;
constexpr std::uint32_t kPoringCard = 4001;
constexpr std::uint8_t kRefine = 7;
constexpr std::uint16_t kBagSlot = 14;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint8_t kUnknownWhere = 3;
constexpr std::uint32_t kNowMs = 10'000;
// Un « à » en cp1252, page de codes du jeu.
constexpr char kCp1252AGrave = static_cast<char>(0xE0);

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
  return ArmoryEntrySpec{.piece_no = piece_no,
                         .item_id = kGuard,
                         .type = kArmorType,
                         .location = ro::sim::kEquipShield};
}

// Une armurerie ouverte, ses pièces données en un morceau.
[[nodiscard]] Armory OpenedWith(const std::vector<ArmoryEntrySpec>& entries,
                                const std::vector<std::string>& names = {}) {
  Armory armory;
  const auto count = static_cast<std::uint16_t>(entries.size());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(count, kMaxPieces, names)), armory) ==
          FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(entries)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(count)), armory) == FrameOutcome::kApplied);
  return armory;
}

[[nodiscard]] ro::sim::SessionSettings Served() {
  ro::sim::SessionSettings session;
  session.armory_protocol = ro::net::kArmoryProtocolPieces;
  return session;
}

}  // namespace

TEST_CASE("Armurerie : une entrée se lit champ pour champ", "[net][armory]") {
  const ArmoryEntrySpec spec{.piece_no = 42,
                             .where = Wire(ArmoryWhere::kOnMe),
                             .flags = ro::net::kArmoryWearableFlag,
                             .bag_slot = kBagSlot,
                             .item_id = kSword,
                             .type = kWeaponType,
                             .location = ro::sim::kEquipWeapon | ro::sim::kEquipShield,
                             .worn = ro::sim::kEquipWeapon,
                             .first_card = kPoringCard,
                             .refine = kRefine};
  const auto piece = ro::net::DecodeArmoryPiece(ArmoryPieceFrame(spec), 0);
  REQUIRE(piece.has_value());
  CHECK(piece->piece_no == 42);
  CHECK(piece->where == ArmoryWhere::kOnMe);
  CHECK(piece->holder_rank == 0);
  CHECK(piece->wearable_here);
  CHECK(piece->item.item_id == kSword);
  CHECK(piece->item.type == kWeaponType);
  CHECK(piece->item.client_slot == kBagSlot);
  CHECK(piece->item.worn_at == ro::sim::kEquipWeapon);
  CHECK(piece->item.cards[0] == kPoringCard);
  CHECK(piece->item.refine_level == kRefine);
  CHECK(piece->item.identified);
  CHECK(piece->item.amount == 1);
}

TEST_CASE("Armurerie : le début de liste donne le plafond et les noms en UTF-8", "[net][armory]") {
  const std::string lyra = std::string("Lyr") + kCp1252AGrave;
  const auto start =
      ro::net::DecodeArmoryListStart(ArmoryListStartFrame(3, kMaxPieces, {lyra, "Aldric"}));
  REQUIRE(start.has_value());
  CHECK(start->total == 3);
  CHECK(start->max_pieces == kMaxPieces);
  REQUIRE(start->holder_names.size() == 2);
  CHECK(start->holder_names[0] == "Lyr\xC3\xA0");
  CHECK(start->holder_names[1] == "Aldric");

  // Un nombre de noms qui ment.
  CHECK_FALSE(ro::net::DecodeArmoryListStart(ArmoryListStartFrame(3, kMaxPieces, {"A"}, 2)));
}

TEST_CASE("Armurerie : un morceau mal formé est refusé en entier", "[net][armory]") {
  const std::vector<ArmoryEntrySpec> two = {Stored(1), Stored(2)};
  REQUIRE(ro::net::DecodeArmoryList(ArmoryListFrame(two), 0).has_value());

  SECTION("un compte qui ment") {
    const auto decoded = ro::net::DecodeArmoryList(ArmoryListFrame(two, 3), 0);
    REQUIRE_FALSE(decoded.has_value());
    CHECK(decoded.error().code == ro::core::ErrorCode::kCorruptData);
  }
  SECTION("une entrée amputée") {
    std::vector<std::uint8_t> bytes = ArmoryListFrame(two);
    bytes.pop_back();
    CHECK_FALSE(ro::net::DecodeArmoryList(ro::test_support::Sealed(bytes), 0));
  }
  SECTION("une longueur écrite qui contredit la trame") {
    std::vector<std::uint8_t> bytes = ArmoryListFrame(two);
    bytes.pop_back();
    CHECK_FALSE(ro::net::DecodeArmoryList(bytes, 0));
  }
  SECTION("un endroit inconnu") {
    std::vector<ArmoryEntrySpec> odd = two;
    odd[1].where = kUnknownWhere;
    CHECK_FALSE(ro::net::DecodeArmoryList(ArmoryListFrame(odd), 0));
  }
  SECTION("un porteur hors de la table des noms") {
    std::vector<ArmoryEntrySpec> odd = two;
    odd[1].where = Wire(ArmoryWhere::kAway);
    odd[1].holder = 2;
    CHECK_FALSE(ro::net::DecodeArmoryList(ArmoryListFrame(odd), 1));
    CHECK(ro::net::DecodeArmoryList(ArmoryListFrame(odd), 2).has_value());
  }
  SECTION("une pièce sans numéro") {
    std::vector<ArmoryEntrySpec> odd = two;
    odd[0].piece_no = 0;
    CHECK_FALSE(ro::net::DecodeArmoryList(ArmoryListFrame(odd), 0));
  }
  SECTION("un en-tête tronqué") {
    const std::vector<std::uint8_t> cut = {0x7C, 0x0F, 0x06};
    CHECK_FALSE(ro::net::DecodeArmoryList(cut, 0));
  }
}

TEST_CASE("Armurerie : le verdict, la fin et la pièce partie", "[net][armory]") {
  const auto verdict =
      ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDepositUnworn),
                                                       .result = Wire(ArmoryResult::kOk),
                                                       .count = 24,
                                                       .remaining = 3}));
  REQUIRE(verdict.has_value());
  CHECK(verdict->command == ArmoryCommand::kDepositUnworn);
  CHECK(verdict->result == ArmoryResult::kOk);
  CHECK(verdict->count == 24);
  CHECK(verdict->remaining == 3);

  // Une valeur d'un serveur plus neuf se garde telle quelle.
  constexpr std::uint8_t kNewerResult = 40;
  const auto newer = ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame({.result = kNewerResult}));
  REQUIRE(newer.has_value());
  CHECK(static_cast<std::uint8_t>(newer->result) == kNewerResult);

  const auto end = ro::net::DecodeArmoryListEnd(ArmoryListEndFrame(kMaxPieces));
  REQUIRE(end.has_value());
  CHECK(*end == kMaxPieces);

  CHECK(ro::net::DecodeArmoryPieceGone(ArmoryPieceGoneFrame(9)).value_or(0) == 9);
  CHECK_FALSE(ro::net::DecodeArmoryPieceGone(ArmoryPieceGoneFrame(0)));

  std::vector<std::uint8_t> short_verdict = ArmoryVerdictFrame({});
  short_verdict.resize(short_verdict.size() - 2);
  CHECK_FALSE(ro::net::DecodeArmoryVerdict(ro::test_support::Sealed(short_verdict)));
}

TEST_CASE("Armurerie : porter un set dit, au-dessus de son numéro, ce qu'il n'a pas rangé",
          "[net][armory]") {
  constexpr std::uint32_t kSetNo = 5;
  constexpr std::uint32_t kKept = 3;
  constexpr std::uint32_t kKeptResult = 28;
  const std::uint32_t packed = kSetNo | (kKept << ro::sim::kArmoryWearKeptShift) |
                               (kKeptResult << ro::sim::kArmoryWearKeptResultShift);
  SECTION("la trame telle que le serveur l'emballe, octet par octet") {
    // Set 5 dans l'octet bas, 3 pièces gardées dans le troisième, la raison 28
    // (COSTUMES_FULL) dans le dernier : écrit à la main, sans les constantes
    // du décodeur.
    constexpr std::uint32_t kWirePieceNo = 0x1C030005;
    const auto verdict =
        ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetWear),
                                                         .arg = kSetNo,
                                                         .piece_no = kWirePieceNo,
                                                         .count = 2}));
    REQUIRE(verdict.has_value());
    CHECK(verdict->piece_no == kSetNo);
    CHECK(verdict->wear_kept == kKept);
    CHECK(verdict->wear_kept_result == ArmoryResult::kCostumesFull);
  }
  SECTION("tout est rangé : les deux octets sont nuls") {
    const auto verdict = ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kSetWear), .arg = kSetNo, .piece_no = kSetNo, .count = 2}));
    REQUIRE(verdict.has_value());
    CHECK(verdict->piece_no == kSetNo);
    CHECK(verdict->wear_kept == 0);
    CHECK(verdict->wear_kept_result == ArmoryResult::kOk);
  }
  SECTION("trois pièces remplacées retenues par l'étagère des costumes") {
    const auto verdict = ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kSetWear), .arg = kSetNo, .piece_no = packed, .count = 2}));
    REQUIRE(verdict.has_value());
    CHECK(verdict->piece_no == kSetNo);
    CHECK(verdict->wear_kept == kKept);
    CHECK(verdict->wear_kept_result == ArmoryResult::kCostumesFull);
  }
  SECTION("une pièce liée retenue, et un code que le client ne connaît pas") {
    constexpr std::uint32_t kUnknownResult = 200;
    for (const std::uint32_t result : {std::uint32_t{Wire(ArmoryResult::kBound)}, kUnknownResult}) {
      const std::uint32_t one_kept = kSetNo | (1U << ro::sim::kArmoryWearKeptShift) |
                                     (result << ro::sim::kArmoryWearKeptResultShift);
      const auto verdict = ro::net::DecodeArmoryVerdict(ArmoryVerdictFrame(
          {.cmd = Wire(ArmoryCommand::kSetWear), .arg = kSetNo, .piece_no = one_kept, .count = 2}));
      REQUIRE(verdict.has_value());
      CHECK(verdict->piece_no == kSetNo);
      CHECK(verdict->wear_kept == 1);
      CHECK(static_cast<std::uint32_t>(verdict->wear_kept_result) == result);
    }
  }
  SECTION("une autre commande garde son numéro entier") {
    const auto verdict = ro::net::DecodeArmoryVerdict(
        ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kSetTake), .piece_no = packed}));
    REQUIRE(verdict.has_value());
    CHECK(verdict->piece_no == packed);
    CHECK(verdict->wear_kept == 0);
  }
}

TEST_CASE("Armurerie : une trame refusée ne touche à rien", "[net][armory]") {
  Armory armory = OpenedWith({Stored(1), Stored(2)});
  const std::uint32_t revision = armory.revision();

  std::vector<ArmoryEntrySpec> odd = {Stored(3)};
  odd[0].where = kUnknownWhere;
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(odd[0])), armory) == FrameOutcome::kUndecodable);
  CHECK(armory.revision() == revision);
  CHECK(armory.pieces().size() == 2);

  const ro::net::Frame foreign{.opcode = ro::proto::ZcMoonlightCardAlbum::kOpcode, .bytes = {}};
  CHECK(ApplyArmoryFrame(foreign, armory) == FrameOutcome::kUnhandled);
}

TEST_CASE("Armurerie : la liste arrive en morceaux, la fin vérifie le compte", "[net][armory]") {
  Armory armory;
  CHECK_FALSE(armory.open());
  const std::uint32_t before = armory.revision();
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(3, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.open());
  CHECK(armory.receiving());
  CHECK(armory.max_pieces() == kMaxPieces);
  CHECK(armory.revision() != before);

  const std::vector<ArmoryEntrySpec> first = {Stored(1), Stored(3)};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(first)), armory) == FrameOutcome::kApplied);
  const std::uint32_t mid = armory.revision();
  const std::vector<ArmoryEntrySpec> second = {Stored(2)};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(second)), armory) == FrameOutcome::kApplied);
  CHECK(armory.revision() != mid);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(3)), armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.receiving());
  CHECK_FALSE(armory.list_incomplete());
  // Par numéro croissant, quel que soit l'ordre d'arrivée.
  REQUIRE(armory.pieces().size() == 3);
  CHECK(armory.pieces()[1].piece_no == 2);

  // Une seconde liste REMPLACE la première, et un compte faux se signale.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(2, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  CHECK(armory.pieces().empty());
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(second)), armory) == FrameOutcome::kApplied);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(2)), armory) == FrameOutcome::kApplied);
  CHECK(armory.list_incomplete());

  // Un morceau hors d'une liste en cours ne pose rien.
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryListFrame(first)), armory) == FrameOutcome::kIgnored);
  CHECK(armory.pieces().size() == 1);
}

TEST_CASE("Armurerie : une fin de liste illisible laisse une liste incomplète, pas un chargement",
          "[net][armory]") {
  Armory armory;
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(1, kMaxPieces, {})), armory) ==
          FrameOutcome::kApplied);
  const std::vector<ArmoryEntrySpec> only = {Stored(1)};
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListFrame(only)), armory) == FrameOutcome::kApplied);
  std::vector<std::uint8_t> end = ArmoryListEndFrame(1);
  end.resize(end.size() - 1);
  REQUIRE(ApplyArmoryFrame(FrameOf(ro::test_support::Sealed(end)), armory) ==
          FrameOutcome::kUndecodable);
  CHECK(armory.receiving());
  // LE VERDICT DE L'OUVERTURE suit la fin : il clôt la réception.
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen),
                                                       .result = Wire(ArmoryResult::kOk)})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.open());
  CHECK_FALSE(armory.receiving());
  CHECK(armory.list_incomplete());
}

TEST_CASE("Armurerie : qui tient une pièce sortie se lit par son rang", "[net][armory]") {
  std::vector<ArmoryEntrySpec> entries = {Stored(1), Stored(2), Stored(3)};
  entries[1].where = Wire(ArmoryWhere::kAway);
  entries[1].holder = 2;
  entries[2].where = Wire(ArmoryWhere::kAway);
  entries[2].holder = 0;
  const Armory armory = OpenedWith(entries, {"Lyra", "Aldric"});
  CHECK(armory.HolderName(*armory.Find(2)) == "Aldric");
  // Le personnage qui la tenait a été supprimé.
  CHECK(armory.HolderName(*armory.Find(3)).empty());
  CHECK(armory.HolderName(*armory.Find(1)).empty());
}

TEST_CASE("Armurerie : une liste écartée ne se lit pas, même sortie chez un autre",
          "[net][armory]") {
  constexpr std::uint32_t kAbandonedSerial = 7;
  Armory armory;
  armory.NoteSent(ArmoryCommand::kOpen, kAbandonedSerial, kNowMs);
  armory.Close();
  // Le serveur sert l'ouverture abandonnée : une pièce chez Lyra, rang un,
  // quand l'armurerie fermée ne connaît aucun nom.
  std::vector<ArmoryEntrySpec> lent = {Stored(1)};
  lent[0].where = Wire(ArmoryWhere::kAway);
  lent[0].holder = 1;
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryListStartFrame(1, kMaxPieces, {"Lyra"})), armory) ==
          FrameOutcome::kApplied);
  CHECK_FALSE(armory.receiving());
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryListFrame(lent)), armory) == FrameOutcome::kIgnored);
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryListEndFrame(1)), armory) == FrameOutcome::kApplied);
  // Une différence tardive de la même pièce, armurerie fermée.
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(lent[0])), armory) == FrameOutcome::kIgnored);
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame(
                             {.cmd = Wire(ArmoryCommand::kOpen), .arg = kAbandonedSerial})),
                         armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.open());
  CHECK(armory.pieces().empty());
}

TEST_CASE("Armurerie : un verdict ne change aucune pièce", "[net][armory]") {
  Armory armory = OpenedWith({Stored(1), Stored(2)});
  armory.NoteSent(ArmoryCommand::kWithdraw, 2, kNowMs);
  CHECK(armory.PiecePending(2));
  CHECK_FALSE(armory.PiecePending(1));
  const std::uint32_t revision = armory.revision();
  const std::uint32_t orders = armory.orders_revision();

  // Le retrait est fait, mais seule la différence retire la pièce.
  REQUIRE(ApplyArmoryFrame(
              FrameOf(ArmoryVerdictFrame(
                  {.cmd = Wire(ArmoryCommand::kWithdraw), .arg = 2, .piece_no = 2, .count = 1})),
              armory) == FrameOutcome::kApplied);
  CHECK_FALSE(armory.PiecePending(2));
  CHECK(armory.orders_revision() != orders);
  CHECK(armory.revision() == revision);
  CHECK(armory.Find(2) != nullptr);
  REQUIRE(armory.last_verdict().has_value());
  CHECK(armory.last_verdict()->piece_no == 2);
  CHECK(armory.verdict_arrival() == 1);

  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryPieceGoneFrame(2)), armory) == FrameOutcome::kApplied);
  CHECK(armory.Find(2) == nullptr);
  CHECK(armory.revision() != revision);
}

TEST_CASE("Armurerie : tenue par un autre compte de jeu, puis fermée", "[net][armory]") {
  Armory armory;
  armory.NoteSent(ArmoryCommand::kOpen, 0, kNowMs);
  REQUIRE(ApplyArmoryFrame(FrameOf(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen),
                                                       .result = Wire(ArmoryResult::kInUse)})),
                           armory) == FrameOutcome::kApplied);
  CHECK(armory.blocked());
  CHECK_FALSE(armory.open());
  CHECK(armory.orders().empty());
  // Fermée, une différence n'a plus de liste où se poser.
  CHECK(ApplyArmoryFrame(FrameOf(ArmoryPieceFrame(Stored(5))), armory) == FrameOutcome::kIgnored);
  CHECK(armory.pieces().empty());

  armory = OpenedWith({Stored(1)});
  CHECK_FALSE(armory.blocked());
  const std::uint32_t revision = armory.revision();
  armory.Close();
  CHECK_FALSE(armory.open());
  CHECK(armory.pieces().empty());
  CHECK(armory.revision() > revision);
}

TEST_CASE("Armurerie : la règle du serveur ouvre l'émission", "[net][armory]") {
  ro::sim::World world;
  CHECK(world.session().armory_protocol == 0);
  ro::proto::ZcMoonlightServerRules told;
  told.rules = {{.key = static_cast<std::uint16_t>(ro::net::ServerRuleKey::kArmory), .value = 1}};
  REQUIRE(ro::net::ApplyFrame(FrameOf(Encode(told)), world, kNowMs) == FrameOutcome::kApplied);
  CHECK(world.session().armory_protocol == ro::net::kArmoryProtocolPieces);
}

TEST_CASE("Armurerie : la commande, octet pour octet, et ses refus", "[net][armory]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  Armory armory = OpenedWith({Stored(1), Stored(42)});

  // Avant la règle du serveur, rien ne part.
  const ro::sim::SessionSettings unserved;
  const auto refused =
      ro::net::RequestArmory(link, unserved, armory, ArmoryCommand::kWithdraw, 42, kNowMs);
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error().code == ro::core::ErrorCode::kUnsupportedVersion);
  CHECK(armory.orders().empty());

  const ro::sim::SessionSettings session = Served();
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kWithdraw, 42, kNowMs));
  // [op:2][len:2][cmd:1][arg:4] — et c'est la PREMIÈRE trame reçue : le refus
  // n'a rien envoyé.
  const std::vector<std::uint8_t> expected = {0x7A, 0x0F, 9, 0, 4, 42, 0, 0, 0};
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == expected);
  CHECK(armory.PiecePending(42));

  // Un second clic ne la redemande pas.
  CHECK_FALSE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kWithdraw, 42, kNowMs));
  // Une commande inconnue non plus.
  constexpr auto kUnknownCommand =
      static_cast<ArmoryCommand>(static_cast<std::uint8_t>(ArmoryCommand::kLooks) + 1);
  CHECK_FALSE(ro::net::RequestArmory(link, session, armory, kUnknownCommand, 0, kNowMs));

  // Le dépôt par place, et l'ouverture, qui porte son numéro et non
  // l'argument de l'appelant.
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kDeposit, kBagSlot, kNowMs));
  CHECK(armory.BagSlotPending(kBagSlot));
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kOpen, 77, kNowMs));
  CHECK(armory.InFlight(ArmoryCommand::kOpen, 0));
  const std::vector<std::uint8_t> deposit = {0x7A, 0x0F, 9, 0, 2, kBagSlot, 0, 0, 0};
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == deposit);
  CHECK(armory.NextOpenSerial() == 2);
  const std::vector<std::uint8_t> open = {0x7A, 0x0F, 9, 0, 0, 1, 0, 0, 0};
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == open);

  // La demande des looks part elle aussi sans argument, sa règle annoncée.
  ro::sim::SessionSettings looks_session = session;
  looks_session.armory_looks_served = true;
  REQUIRE(ro::net::RequestArmory(link, looks_session, armory, ArmoryCommand::kLooks, 5, kNowMs));
  CHECK(armory.InFlight(ArmoryCommand::kLooks, 0));
  const std::vector<std::uint8_t> looks = {0x7A, 0x0F, 9, 0, 14, 0, 0, 0, 0};
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == looks);

  // La fermeture part et fait tout oublier.
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kClose, 0, kNowMs));
  const std::vector<std::uint8_t> close = {0x7A, 0x0F, 9, 0, 1, 0, 0, 0, 0};
  CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == close);
  CHECK(armory.pieces().empty());
  CHECK(armory.orders().empty());
}

TEST_CASE("Armurerie : le lot s'enchaîne à la cadence tant qu'il en reste", "[net][armory]") {
  LoopbackServer server;
  REQUIRE(server.listening());
  ro::net::Connection link = Connect(server);
  const ro::sim::SessionSettings session = Served();
  Armory armory = OpenedWith({Stored(1)});
  const std::uint8_t unworn = Wire(ArmoryCommand::kDepositUnworn);
  const auto verdict = [&armory, unworn](ArmoryResult result, std::uint16_t count,
                                         std::uint16_t remaining) {
    REQUIRE(
        ApplyArmoryFrame(
            FrameOf(ArmoryVerdictFrame(
                {.cmd = unworn, .result = Wire(result), .count = count, .remaining = remaining})),
            armory) == FrameOutcome::kApplied);
  };

  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kDepositUnworn, 0, kNowMs));
  CHECK(armory.unworn_running());
  // Une seconde demande pendant l'enchaînement est refusée.
  CHECK_FALSE(
      ro::net::RequestArmory(link, session, armory, ArmoryCommand::kDepositUnworn, 0, kNowMs));
  // En vol : rien n'est dû.
  CHECK_FALSE(ro::net::PumpArmoryUnworn(link, session, armory, kNowMs + 5000).value());

  verdict(ArmoryResult::kOk, 24, 3);
  CHECK(armory.unworn_stored() == 24);
  CHECK_FALSE(
      ro::net::PumpArmoryUnworn(link, session, armory, kNowMs + ro::sim::kArmoryUnwornCadenceMs - 1)
          .value());
  CHECK(ro::net::PumpArmoryUnworn(link, session, armory, kNowMs + ro::sim::kArmoryUnwornCadenceMs)
            .value());

  // Refusé pour la vitesse : il se rejoue au pas suivant.
  verdict(ArmoryResult::kTooFast, 0, 0);
  CHECK(armory.unworn_running());
  const std::uint32_t second_ms = kNowMs + ro::sim::kArmoryUnwornCadenceMs;
  CHECK(
      ro::net::PumpArmoryUnworn(link, session, armory, second_ms + ro::sim::kArmoryUnwornCadenceMs)
          .value());

  verdict(ArmoryResult::kOk, 3, 0);
  CHECK_FALSE(armory.unworn_running());
  CHECK(armory.unworn_stored() == 27);
  CHECK_FALSE(ro::net::PumpArmoryUnworn(link, session, armory, kNowMs * 2).value());

  // Trois lots sont partis, et pas un de plus.
  const std::vector<std::uint8_t> batch = {0x7A, 0x0F, 9, 0, unworn, 0, 0, 0, 0};
  for (int sent = 0; sent < 3; ++sent) {
    CHECK(server.Receive(ro::proto::CzMoonlightArmoryCmd::kWireSize) == batch);
  }

  // Un lot qui ne range rien s'arrête, même s'il en reste.
  REQUIRE(ro::net::RequestArmory(link, session, armory, ArmoryCommand::kDepositUnworn, 0, kNowMs));
  CHECK(armory.unworn_stored() == 0);
  verdict(ArmoryResult::kOk, 0, 5);
  CHECK_FALSE(armory.unworn_running());
}
