// LA COLLECTION DE LOOKS, VUE DE L'ÉTAT SEUL : sa liste en morceaux, les
// looks qu'un geste ouvre, la demande en vol, et l'oubli quand la session
// cesse de tenir l'armurerie.

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"

using ro::sim::Armory;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLook;
using ro::sim::ArmoryLookChunk;
using ro::sim::ArmoryLookNews;
using ro::sim::ArmoryLooks;
using ro::sim::ArmoryLooksOpened;
using ro::sim::ArmoryPiece;
using ro::sim::ArmoryResult;
using ro::sim::ArmoryVerdict;
using ro::sim::ArmoryWhere;

namespace {

constexpr std::uint32_t kNowMs = 50'000;
// Cinq looks : deux coiffes, une cape, une coiffe sans sprite, une cape acquise.
constexpr std::uint16_t kTotal = 5;
constexpr std::uint16_t kAcquired = 2;
constexpr std::uint32_t kPenguinCap = 5909;
constexpr std::uint32_t kSlurpHat = 19617;
constexpr std::uint32_t kBearBag = 20530;
constexpr std::uint32_t kAura = 20585;
constexpr std::uint32_t kGabrielWings = 31519;
constexpr std::uint32_t kUnknownItem = 99'999;

const std::vector<ArmoryLook> kFirstHalf = {
    {.item_id = kPenguinCap, .sprite = 1001, .acquired = true},
    {.item_id = kSlurpHat, .sprite = 1002},
    {.item_id = kBearBag, .sprite = 41, .garment = true},
};
const std::vector<ArmoryLook> kSecondHalf = {
    {.item_id = kAura, .sprite = 0},
    {.item_id = kGabrielWings, .sprite = 12, .acquired = true, .garment = true},
};

[[nodiscard]] ArmoryLookChunk Chunk(std::uint16_t first, const std::vector<ArmoryLook>& looks,
                                    std::uint16_t total = kTotal,
                                    std::uint16_t acquired = kAcquired) {
  return ArmoryLookChunk{.total = total, .acquired = acquired, .first = first, .looks = looks};
}

void ReceiveWhole(ArmoryLooks& looks) {
  looks.ReceiveChunk(Chunk(0, kFirstHalf));
  looks.ReceiveChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf));
}

// Une armurerie que la session tient, liste des pièces reçue.
void Hold(Armory& armory) {
  armory.NoteSent(ArmoryCommand::kOpen, 0, kNowMs);
  armory.BeginList(0, 1, 1, {});
  armory.EndList(0);
  armory.ReceiveVerdict(ArmoryVerdict{.command = ArmoryCommand::kOpen});
  REQUIRE(armory.open());
}

[[nodiscard]] ArmoryVerdict LooksVerdict(ArmoryResult result = ArmoryResult::kOk) {
  return ArmoryVerdict{.command = ArmoryCommand::kLooks, .result = result, .count = kAcquired};
}

}  // namespace

TEST_CASE("Looks : la liste arrive en morceaux, puis elle est entière", "[sim][armory]") {
  ArmoryLooks looks;
  CHECK_FALSE(looks.receiving());
  CHECK_FALSE(looks.complete());

  const std::uint32_t before = looks.revision();
  looks.ReceiveChunk(Chunk(0, kFirstHalf));
  CHECK(looks.receiving());
  CHECK_FALSE(looks.complete());
  CHECK(looks.looks().size() == kFirstHalf.size());
  CHECK(looks.revision() != before);

  const std::uint32_t half = looks.revision();
  looks.ReceiveChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf));
  CHECK_FALSE(looks.receiving());
  CHECK(looks.complete());
  CHECK_FALSE(looks.broken());
  CHECK(looks.revision() != half);
  CHECK(looks.looks().size() == kTotal);
  CHECK(looks.total() == kTotal);
  CHECK(looks.acquired() == kAcquired);

  const ArmoryLook* const bag = looks.Find(kBearBag);
  REQUIRE(bag != nullptr);
  CHECK(bag->garment);
  CHECK(bag->sprite == 41);
  CHECK_FALSE(bag->acquired);
  const ArmoryLook* const aura = looks.Find(kAura);
  REQUIRE(aura != nullptr);
  CHECK(aura->sprite == 0);
  CHECK(looks.Find(kUnknownItem) == nullptr);
}

TEST_CASE("Looks : un catalogue vide est entier dès son premier morceau", "[sim][armory]") {
  ArmoryLooks looks;
  looks.ReceiveChunk(Chunk(0, {}, 0, 0));
  CHECK(looks.complete());
  CHECK(looks.looks().empty());
}

TEST_CASE("Looks : une nouvelle liste remplace celle d'avant", "[sim][armory]") {
  ArmoryLooks looks;
  ReceiveWhole(looks);
  looks.ReceiveChunk(Chunk(0, kSecondHalf, 2, 1));
  CHECK(looks.complete());
  CHECK(looks.looks().size() == kSecondHalf.size());
  CHECK(looks.Find(kPenguinCap) == nullptr);
  CHECK(looks.total() == 2);
}

TEST_CASE("Looks : un morceau qui ne suit pas rompt la liste, qu'une nouvelle répare",
          "[sim][armory]") {
  ArmoryLooks looks;
  SECTION("un rang sauté") {
    looks.ReceiveChunk(Chunk(0, kFirstHalf));
    looks.ReceiveChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size() + 1), kSecondHalf));
  }
  SECTION("un total qui change") {
    looks.ReceiveChunk(Chunk(0, kFirstHalf));
    looks.ReceiveChunk(
        Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf, kTotal + 1));
  }
  SECTION("un représentant qui ne croît pas") {
    looks.ReceiveChunk(Chunk(0, kSecondHalf));
    looks.ReceiveChunk(Chunk(static_cast<std::uint16_t>(kSecondHalf.size()), kFirstHalf));
  }
  SECTION("un morceau au-delà du total") { looks.ReceiveChunk(Chunk(0, kFirstHalf, 2)); }
  SECTION("un morceau sans début") {
    looks.ReceiveChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf));
  }
  CHECK(looks.broken());
  CHECK_FALSE(looks.receiving());
  CHECK_FALSE(looks.complete());
  CHECK(looks.looks().empty());

  ReceiveWhole(looks);
  CHECK(looks.complete());
  CHECK_FALSE(looks.broken());
  CHECK(looks.looks().size() == kTotal);
}

TEST_CASE("Looks : un look qui s'ouvre devient acquis, et le compte suit le serveur",
          "[sim][armory]") {
  ArmoryLooks looks;
  SECTION("sans liste, rien n'est suivi") {
    looks.ReceiveOpened(ArmoryLooksOpened{.acquired = 3, .item_ids = {kSlurpHat}});
    CHECK(looks.looks().empty());
    CHECK(looks.acquired() == 0);
  }
  SECTION("liste entière") {
    ReceiveWhole(looks);
    const std::uint32_t before = looks.revision();
    looks.ReceiveOpened(ArmoryLooksOpened{.acquired = kAcquired + 2,
                                          .item_ids = {kSlurpHat, kBearBag, kUnknownItem}});
    CHECK(looks.revision() != before);
    CHECK(looks.Find(kSlurpHat)->acquired);
    CHECK(looks.Find(kBearBag)->acquired);
    CHECK_FALSE(looks.Find(kAura)->acquired);
    CHECK(looks.acquired() == kAcquired + 2);
    CHECK(looks.looks().size() == kTotal);
  }
}

TEST_CASE("Looks : le verdict d'une liste inachevée la rompt", "[sim][armory]") {
  ArmoryLooks looks;
  looks.ReceiveChunk(Chunk(0, kFirstHalf));
  SECTION("réussi") {
    looks.ReceiveVerdict(true);
    CHECK(looks.broken());
    CHECK(looks.looks().empty());
  }
  SECTION("refusé : rien ne change") {
    looks.ReceiveVerdict(false);
    CHECK(looks.receiving());
  }
}

TEST_CASE("Looks : l'armurerie ne les suit que tenue, et les oublie en la rendant",
          "[sim][armory]") {
  Armory armory;
  armory.ReceiveLookChunk(Chunk(0, kFirstHalf));
  CHECK(armory.looks().looks().empty());

  Hold(armory);
  armory.NoteSent(ArmoryCommand::kLooks, 0, kNowMs);
  CHECK(armory.InFlight(ArmoryCommand::kLooks, 0));
  armory.ReceiveLookChunk(Chunk(0, kFirstHalf));
  armory.ReceiveLookChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf));
  armory.ReceiveVerdict(LooksVerdict());
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kLooks, 0));
  CHECK(armory.looks().complete());
  armory.ReceiveLooksOpened(ArmoryLooksOpened{.acquired = kAcquired + 1, .item_ids = {kAura}});
  CHECK(armory.looks().Find(kAura)->acquired);

  const std::uint32_t held_revision = armory.looks().revision();
  SECTION("rendue") { armory.Close(); }
  SECTION("la session finie") { armory.Forget(); }
  SECTION("le serveur dit qu'elle n'est plus tenue") {
    armory.ReceiveVerdict(LooksVerdict(ArmoryResult::kNotOpen));
  }
  SECTION("un autre compte de jeu la tient") {
    armory.ReceiveVerdict(ArmoryVerdict{
        .command = ArmoryCommand::kWithdraw, .result = ArmoryResult::kInUse, .arg = 1});
  }
  SECTION("une ouverture refusée") {
    armory.NoteSent(ArmoryCommand::kOpen, 0, kNowMs);
    armory.ReceiveVerdict(
        ArmoryVerdict{.command = ArmoryCommand::kOpen, .result = ArmoryResult::kFail});
  }
  CHECK(armory.looks().looks().empty());
  CHECK_FALSE(armory.looks().complete());
  CHECK(armory.looks().revision() != held_revision);
  armory.ReceiveLooksOpened(ArmoryLooksOpened{.acquired = 1, .item_ids = {kSlurpHat}});
  CHECK(armory.looks().looks().empty());
}

TEST_CASE("Looks : un refus de la demande la lève sans rien toucher", "[sim][armory]") {
  Armory armory;
  Hold(armory);
  armory.NoteSent(ArmoryCommand::kLooks, 0, kNowMs);
  armory.ReceiveVerdict(LooksVerdict(ArmoryResult::kTooFast));
  CHECK_FALSE(armory.InFlight(ArmoryCommand::kLooks, 0));
  CHECK(armory.open());
  CHECK_FALSE(armory.looks().complete());
  CHECK_FALSE(armory.looks().broken());
}

TEST_CASE("Looks : la demande n'expire pas pendant que sa liste arrive", "[sim][armory]") {
  Armory armory;
  Hold(armory);
  armory.NoteSent(ArmoryCommand::kLooks, 0, kNowMs);
  const std::uint32_t late_ms = kNowMs + ro::sim::kArmoryOrderGraceMs + 1;
  SECTION("la liste arrive") {
    armory.ReceiveLookChunk(Chunk(0, kFirstHalf));
    CHECK(armory.ExpireOrders(late_ms).empty());
    CHECK(armory.InFlight(ArmoryCommand::kLooks, 0));
  }
  SECTION("rien n'arrive") {
    const std::vector<ro::sim::ArmoryOrder> expired = armory.ExpireOrders(late_ms);
    REQUIRE(expired.size() == 1);
    CHECK(expired.front().command == ArmoryCommand::kLooks);
  }
}

TEST_CASE("Looks : une trame attend le verdict qui la suit, et emporte ce que son geste a rangé",
          "[sim][armory]") {
  constexpr std::uint16_t kSetNo = 3;
  constexpr std::uint32_t kStoreReplaced = 0x10000;
  constexpr std::uint32_t kPieceNo = 77;
  const ArmoryPiece slurp{
      .piece_no = kPieceNo, .where = ArmoryWhere::kStored, .item = {.item_id = kSlurpHat}};
  const ArmoryLooksOpened opened{.acquired = kAcquired + 1, .item_ids = {kSlurpHat}};
  Armory armory;
  Hold(armory);
  armory.ReceiveLookChunk(Chunk(0, kFirstHalf));
  armory.ReceiveLookChunk(Chunk(static_cast<std::uint16_t>(kFirstHalf.size()), kSecondHalf));

  SECTION("un set enfilé sans ranger : rien de rangé") {
    armory.NoteSent(ArmoryCommand::kSetWear, kSetNo, kNowMs);
    armory.ReceiveLooksOpened(opened);
    CHECK(armory.TakeLookNews().empty());
    armory.ReceiveVerdict(ArmoryVerdict{.command = ArmoryCommand::kSetWear, .arg = kSetNo});
    const std::vector<ArmoryLookNews> news = armory.TakeLookNews();
    REQUIRE(news.size() == 1);
    CHECK(news[0].item_ids == std::vector<std::uint32_t>{kSlurpHat});
    CHECK(news[0].stored.empty());
  }
  SECTION("un set enfilé qui range les pièces remplacées") {
    armory.NoteSent(ArmoryCommand::kSetWear, kSetNo | kStoreReplaced, kNowMs);
    armory.ReceivePiece(slurp);
    armory.ReceiveLooksOpened(opened);
    CHECK(armory.TakeLookNews().empty());
    armory.ReceiveVerdict(
        ArmoryVerdict{.command = ArmoryCommand::kSetWear, .arg = kSetNo | kStoreReplaced});
    const std::vector<ArmoryLookNews> news = armory.TakeLookNews();
    REQUIRE(news.size() == 1);
    REQUIRE(news[0].stored.size() == 1);
    CHECK(news[0].stored[0].item_id == kSlurpHat);
    // Le verdict suivant ne porte plus les objets de celui-ci.
    armory.NoteSent(ArmoryCommand::kDeposit, 1, kNowMs);
    armory.ReceiveLooksOpened(ArmoryLooksOpened{.acquired = kAcquired + 2, .item_ids = {kAura}});
    armory.ReceiveVerdict(ArmoryVerdict{.command = ArmoryCommand::kDeposit, .arg = 1});
    const std::vector<ArmoryLookNews> next = armory.TakeLookNews();
    REQUIRE(next.size() == 1);
    CHECK(next[0].stored.empty());
  }
  SECTION("une pièce déjà rangée qui change ne compte pas") {
    armory.ReceivePiece(slurp);
    armory.NoteSent(ArmoryCommand::kDeposit, 1, kNowMs);
    armory.ReceivePiece(slurp);
    armory.ReceiveLooksOpened(opened);
    armory.ReceiveVerdict(ArmoryVerdict{.command = ArmoryCommand::kDeposit, .arg = 1});
    const std::vector<ArmoryLookNews> news = armory.TakeLookNews();
    REQUIRE(news.size() == 1);
    CHECK(news[0].stored.empty());
  }
  SECTION("sans commande en vol, elle se dit aussitôt, sans objet") {
    armory.ReceivePiece(slurp);
    armory.ReceiveLooksOpened(opened);
    const std::vector<ArmoryLookNews> news = armory.TakeLookNews();
    REQUIRE(news.size() == 1);
    CHECK(news[0].stored.empty());
  }
  SECTION("la commande expirée la rend, sans objet") {
    armory.NoteSent(ArmoryCommand::kDeposit, 1, kNowMs);
    armory.ReceivePiece(slurp);
    armory.ReceiveLooksOpened(opened);
    CHECK(armory.ExpireOrders(kNowMs + ro::sim::kArmoryOrderGraceMs).size() == 1);
    const std::vector<ArmoryLookNews> news = armory.TakeLookNews();
    REQUIRE(news.size() == 1);
    CHECK(news[0].stored.empty());
  }
  SECTION("rendue, l'armurerie l'oublie") {
    armory.NoteSent(ArmoryCommand::kDeposit, 1, kNowMs);
    armory.ReceiveLooksOpened(opened);
    armory.Close();
    CHECK(armory.TakeLookNews().empty());
  }
}
