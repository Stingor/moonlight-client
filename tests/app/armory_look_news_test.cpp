// LE LIEN ENTRE UN LOOK ET SA PIÈCE, vu de la partie.
//
//   · la jointure : quelle pièce de l'armurerie porte chaque look, par la
//     règle du catalogue — le représentant, ou un costume du même genre et du
//     même sprite ;
//   · le compte rendu : un look neuf se dit APRÈS le verdict du geste qui l'a
//     ouvert, nommé, avec où est rangé son costume ; un look déjà acquis ne se
//     dit pas.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "items/armory_look_pieces.h"
#include "items/armory_look_reveals.h"
#include "items/armory_words.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryLookPiecesOf;
using moonclient::ArmoryLooksStoredBy;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLook;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryLookSpec;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryPieceView;
using ro::ui::ArmoryPlace;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

// ── La jointure ──────────────────────────────────────────────────────────────

constexpr std::uint32_t kHatLook = 19500;
constexpr std::uint32_t kHatTwin = 19620;
constexpr std::uint32_t kCapeLook = 20500;
constexpr std::uint32_t kBadgeLook = 31000;
constexpr std::uint32_t kPlainHelm = 5170;
constexpr std::uint16_t kHatSprite = 300;
constexpr std::uint16_t kCapeSprite = 60;
constexpr std::uint16_t kHeadCostume = 1U << ro::ui::kArmoryHeadTopPlace;
constexpr std::uint16_t kGarmentCostume = 1U << ro::ui::kArmoryGarmentPlace;

const std::vector<ArmoryLook> kLooks = {
    {.item_id = kHatLook, .sprite = kHatSprite, .acquired = true},
    {.item_id = kCapeLook, .sprite = kCapeSprite, .acquired = true, .garment = true},
    {.item_id = kBadgeLook, .sprite = 0, .acquired = true}};

// Le sprite de chaque objet, comme la base du serveur le donne : le jumeau du
// chapeau porte le sien ; la cape, un numéro qui est aussi celui d'une coiffe.
[[nodiscard]] std::uint32_t SpriteOf(std::uint32_t item_id) {
  switch (item_id) {
    case kHatLook:
    case kHatTwin:
    case kPlainHelm:
      return kHatSprite;
    case kCapeLook:
      return kCapeSprite;
    default:
      return 0;
  }
}

[[nodiscard]] ArmoryPieceView Piece(std::uint32_t item_id, std::uint16_t costume_places,
                                    ArmoryPlace place = ArmoryPlace::kStored) {
  ArmoryPieceView piece;
  piece.item_id = item_id;
  piece.costume_places = costume_places;
  piece.place = place;
  return piece;
}

}  // namespace

TEST_CASE("Looks : la pièce d'un look est son représentant, ou un costume du même sprite") {
  SECTION("le représentant lui-même") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kBadgeLook, kHeadCostume)};
    const auto found = ArmoryLookPiecesOf(kLooks, pieces, SpriteOf);
    CHECK(found[2] == std::optional<std::size_t>(0));
    CHECK_FALSE(found[0].has_value());
  }
  SECTION("un autre costume du même sprite") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kHatTwin, kHeadCostume)};
    CHECK(ArmoryLookPiecesOf(kLooks, pieces, SpriteOf)[0] == std::optional<std::size_t>(0));
  }
  SECTION("le sprite d'une coiffe ne fait pas une cape") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kHatTwin, kGarmentCostume)};
    const auto found = ArmoryLookPiecesOf(kLooks, pieces, SpriteOf);
    CHECK_FALSE(found[0].has_value());
    CHECK_FALSE(found[1].has_value());
  }
  SECTION("un équipement qui n'est pas un costume n'en porte aucun") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kPlainHelm, 0)};
    CHECK_FALSE(ArmoryLookPiecesOf(kLooks, pieces, SpriteOf)[0].has_value());
  }
  SECTION("un look sans sprite ne se joint que par son représentant") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kHatTwin + 1, kHeadCostume)};
    CHECK_FALSE(ArmoryLookPiecesOf(kLooks, pieces, SpriteOf)[2].has_value());
  }
  SECTION("une pièce perdue ne compte pas") {
    std::vector<ArmoryPieceView> pieces = {Piece(kHatLook, kHeadCostume, ArmoryPlace::kOnMe)};
    pieces[0].lost = true;
    CHECK_FALSE(ArmoryLookPiecesOf(kLooks, pieces, SpriteOf)[0].has_value());
  }
  SECTION("la mieux placée : rangée, puis sur moi, puis sur un autre perso") {
    const std::vector<ArmoryPieceView> pieces = {
        Piece(kHatTwin, kHeadCostume, ArmoryPlace::kElsewhere),
        Piece(kHatLook, kHeadCostume, ArmoryPlace::kOnMe),
        Piece(kHatTwin, kHeadCostume, ArmoryPlace::kStored)};
    CHECK(ArmoryLookPiecesOf(kLooks, pieces, SpriteOf)[0] == std::optional<std::size_t>(2));
    const std::vector<ArmoryPieceView> away = {pieces[0], pieces[1]};
    CHECK(ArmoryLookPiecesOf(kLooks, away, SpriteOf)[0] == std::optional<std::size_t>(1));
  }
  SECTION("sans table des sprites, seul le représentant se joint") {
    const std::vector<ArmoryPieceView> pieces = {Piece(kHatTwin, kHeadCostume),
                                                 Piece(kCapeLook, kGarmentCostume)};
    const auto found = ArmoryLookPiecesOf(kLooks, pieces, {});
    CHECK_FALSE(found[0].has_value());
    CHECK(found[1] == std::optional<std::size_t>(1));
  }
}

TEST_CASE("Looks : le geste a ouvert les looks de sa trame qu'un objet rangé porte") {
  ro::sim::ArmoryLooks looks;
  looks.ReceiveChunk(ro::sim::ArmoryLookChunk{
      .total = static_cast<std::uint16_t>(kLooks.size()), .first = 0, .looks = kLooks});
  ro::sim::ArmoryLookNews news;
  news.item_ids = {kHatLook, kCapeLook, kBadgeLook};
  const auto stored = [&news](std::uint32_t item_id, std::uint32_t location) {
    ro::sim::InventoryItem item;
    item.item_id = item_id;
    item.wearable_at = location;
    news.stored.push_back(item);
  };
  using Ids = std::vector<std::uint32_t>;
  SECTION("rien de rangé : aucun") { CHECK(ArmoryLooksStoredBy(news, looks, SpriteOf).empty()); }
  SECTION("le représentant, même sans table des sprites") {
    stored(kCapeLook, ro::sim::kEquipCostumeGarment);
    CHECK(ArmoryLooksStoredBy(news, looks, {}) == Ids{kCapeLook});
  }
  SECTION("un costume du même sprite et du même genre") {
    stored(kHatTwin, ro::sim::kEquipCostumeHeadTop);
    CHECK(ArmoryLooksStoredBy(news, looks, SpriteOf) == Ids{kHatLook});
  }
  SECTION("le sprite d'une coiffe ne fait pas une cape") {
    stored(kHatTwin, ro::sim::kEquipCostumeGarment);
    CHECK(ArmoryLooksStoredBy(news, looks, SpriteOf).empty());
  }
  SECTION("un équipement qui n'est pas un costume n'en porte aucun") {
    stored(kPlainHelm, ro::sim::kEquipHeadTop);
    CHECK(ArmoryLooksStoredBy(news, looks, SpriteOf).empty());
  }
  SECTION("dans l'ordre de la trame") {
    stored(kBadgeLook, ro::sim::kEquipCostumeHeadTop);
    stored(kHatLook, ro::sim::kEquipCostumeHeadTop);
    CHECK(ArmoryLooksStoredBy(news, looks, SpriteOf) == Ids{kHatLook, kBadgeLook});
  }
}

namespace {

// ── Le compte rendu ─────────────────────────────────────────────────────────

constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kBagSlot = 40;
constexpr std::uint32_t kNewPieceNo = 207;
// Le type d'objet d'une coiffe, au fil.
constexpr std::uint8_t kArmorType = 4;

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

// Le nom d'un look sans table des objets : son numéro.
[[nodiscard]] std::string Named(std::uint32_t item_id) { return "#" + std::to_string(item_id); }

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;
  // L'onglet Looks se dessine-t-il à chaque image ?
  bool looks_tab_drawn = true;

  Bench() : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
    world.session().armory_looks_served = true;
  }

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }
  void Feed(std::vector<std::uint8_t> bytes) {
    const ro::net::FrameOutcome outcome = desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms);
    REQUIRE(
        (outcome == ro::net::FrameOutcome::kApplied || outcome == ro::net::FrameOutcome::kIgnored));
  }
  void Frame() {
    state.looks.tab_drawn = looks_tab_drawn;
    desk.Apply(ArmoryWindowAction{}, state, link, world, now_ms);
  }

  // L'armurerie tenue, vide, et sa collection reçue : `looks`, dont
  // `acquired` sont déjà acquis.
  void OpenWithLooks(const std::vector<ArmoryLookSpec>& looks, std::uint16_t acquired) {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kOpen), 0));
    Feed(ArmoryListStartFrame(0, kMaxPieces, {}));
    Feed(ArmoryListEndFrame(0));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen)}));
    REQUIRE(desk.armory().open());
    Frame();
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kLooks), 0));
    const auto total = static_cast<std::uint16_t>(looks.size());
    Feed(ro::test_support::ArmoryLookListFrame(total, acquired, 0, looks));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kLooks), .count = acquired}));
    REQUIRE(desk.armory().looks().complete());
  }

  // Le joueur range l'objet de la place `bag_slot`.
  void Deposit(std::uint16_t bag_slot = kBagSlot) {
    REQUIRE(desk.Deposit(bag_slot, link, world, now_ms));
    REQUIRE(Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kDeposit), bag_slot));
  }
  // Le serveur range la pièce de la place `kBagSlot`, puis dit son verdict.
  void DepositDone(std::uint32_t item_id = kHatLook,
                   std::uint32_t location = ro::sim::kEquipCostumeHeadTop,
                   std::uint32_t piece_no = kNewPieceNo) {
    Feed(ro::test_support::ArmoryPieceFrame(ArmoryEntrySpec{
        .piece_no = piece_no, .item_id = item_id, .type = kArmorType, .location = location}));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kDeposit),
                             .result = Wire(ArmoryResult::kOk),
                             .arg = kBagSlot,
                             .piece_no = piece_no}));
    Frame();
  }
};

const std::vector<ArmoryLookSpec> kCatalogue = {
    {.item_id = kHatLook, .sprite = kHatSprite},
    {.item_id = kCapeLook,
     .sprite = kCapeSprite,
     .flags = ro::test_support::kArmoryLookGarmentWire},
    {.item_id = kBadgeLook, .flags = ro::test_support::kArmoryLookAcquiredWire}};

}  // namespace

TEST_CASE("Looks : un look ouvert par un dépôt se dit après son verdict, avec son costume rangé") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.Frame();
  // Le verdict n'est pas encore là : rien ne se dit d'avance.
  CHECK(bench.desk.notice().empty());

  bench.DepositDone();
  const std::vector<std::string> names = {Named(kHatLook)};
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
  CHECK(bench.desk.notice() ==
        "Nouveau dans la collection : #19500. Le costume est rangé dans l'armurerie "
        "(onglet Pièces).");
}

TEST_CASE("Looks : plusieurs looks ouverts se disent en une ligne, les premiers nommés") {
  SECTION("deux") {
    const std::vector<std::string> names = {"Chapeau", "Cape"};
    CHECK(moonclient::ArmoryLooksOpenedNotice(names).text ==
          "Nouveaux dans la collection : Chapeau, Cape. Les costumes sont rangés dans "
          "l'armurerie (onglet Pièces).");
  }
  SECTION("au-delà du plafond, les suivants se comptent") {
    const std::vector<std::string> names = {"A", "B", "C", "D", "E"};
    REQUIRE(moonclient::kArmoryLookNamesShown == 3);
    CHECK(moonclient::ArmoryLooksOpenedNotice(names).text ==
          "Nouveaux dans la collection : A, B, C et 2 autres. Les costumes sont rangés dans "
          "l'armurerie (onglet Pièces).");
  }
}

TEST_CASE("Looks : deux looks ouverts par le même geste se disent ensemble") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 2> both = {kHatLook, kCapeLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(3, both));
  bench.DepositDone();
  const std::vector<std::string> names = {Named(kHatLook), Named(kCapeLook)};
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
}

TEST_CASE("Looks : un look déjà acquis ne se dit pas") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> badge = {kBadgeLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(1, badge));
  bench.DepositDone();
  CHECK(bench.desk.notice().find("Look") == std::string::npos);
}

TEST_CASE("Looks : un look ouvert sans geste en vol se dit aussitôt") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  const std::array<std::uint32_t, 1> cape = {kCapeLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
  const std::vector<std::string> names = {Named(kCapeLook)};
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
}

TEST_CASE("Looks : la pièce d'un look se compose dans sa vue, et le suit") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  const auto hat_view = [&bench]() -> const ro::ui::ArmoryLookView& {
    bench.desk.Compose(ArmoryTables{}, bench.world);
    REQUIRE(bench.desk.view().looks != nullptr);
    return bench.desk.view().looks->looks[0];
  };
  CHECK(hat_view().piece_where == ro::ui::ArmoryLookPieceWhere::kNone);

  bench.Deposit();
  bench.DepositDone();
  // Le costume même qui représente le look : sans table des sprites, c'est le
  // seul que la jointure reconnaît.
  CHECK(hat_view().piece_where == ro::ui::ArmoryLookPieceWhere::kStored);

  // Il sort : la vue le suit.
  bench.Feed(ro::test_support::ArmoryPieceGoneFrame(kNewPieceNo));
  CHECK(hat_view().piece_where == ro::ui::ArmoryLookPieceWhere::kNone);
}

// ── La révélation ───────────────────────────────────────────────────────────

namespace {

// Le panneau de révélation tel que la fenêtre le recevrait.
[[nodiscard]] const ro::ui::ArmoryRevealView& RevealOf(Bench& bench) {
  bench.desk.Compose(ArmoryTables{}, bench.world);
  return bench.desk.view().reveal;
}

}  // namespace

TEST_CASE("Révélation : le dépôt qui ouvre un look le montre, avec son rang, puis en couleur") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.DepositDone();
  {
    const ro::ui::ArmoryRevealView& reveal = RevealOf(bench);
    REQUIRE(reveal.looks.size() == 1);
    CHECK(reveal.looks[0].look.item_id == kHatLook);
    CHECK(reveal.looks[0].rank == 2);
    CHECK(reveal.total == static_cast<int>(kCatalogue.size()));
    CHECK(reveal.more == 0);
    CHECK(reveal.notice == bench.desk.notice());
    CHECK(reveal.looks[0].colour == 0.0F);
  }
  // Le fondu avance avec l'heure de l'image.
  bench.now_ms += moonclient::kArmoryRevealFadeMs;
  bench.Frame();
  CHECK(RevealOf(bench).looks[0].colour == 1.0F);

  // UN CLIC le ferme.
  ArmoryWindowAction closed;
  closed.reveal_closed = true;
  bench.desk.Apply(closed, bench.state, bench.link, bench.world, bench.now_ms);
  CHECK(RevealOf(bench).looks.empty());
}

TEST_CASE("Révélation : la phrase du panneau suit la file, et seulement elle") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.DepositDone();
  const std::vector<std::string> first = {Named(kHatLook)};
  CHECK(RevealOf(bench).notice == moonclient::ArmoryLooksOpenedNotice(first).text);
  // Un second dépôt ouvre la cape : la phrase se refait sur les deux.
  bench.Deposit();
  const std::array<std::uint32_t, 1> cape = {kCapeLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(3, cape));
  bench.DepositDone(kCapeLook, ro::sim::kEquipCostumeGarment, kNewPieceNo + 1);
  const std::vector<std::string> both = {Named(kHatLook), Named(kCapeLook)};
  CHECK(RevealOf(bench).notice == moonclient::ArmoryLooksOpenedNotice(both).text);
  REQUIRE(RevealOf(bench).looks.size() == 2);
}

TEST_CASE(
    "Révélation : l'onglet Looks jamais affiché, un dépôt qui ouvre un look se dit et se montre") {
  Bench bench;
  bench.looks_tab_drawn = false;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.DepositDone();
  const std::vector<std::string> names = {Named(kHatLook)};
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
  const ro::ui::ArmoryRevealView& reveal = RevealOf(bench);
  REQUIRE(reveal.looks.size() == 1);
  CHECK(reveal.looks[0].look.item_id == kHatLook);
  CHECK(reveal.looks[0].rank == 2);
}

TEST_CASE("Révélation : un look que le joueur n'a pas ouvert se dit sans se montrer") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  SECTION("ouvert sans geste en vol : un autre compte, ou le staff") {
    const std::array<std::uint32_t, 1> cape = {kCapeLook};
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
    CHECK_FALSE(bench.desk.notice().empty());
  }
  SECTION("déjà acquis") {
    bench.Deposit();
    const std::array<std::uint32_t, 1> badge = {kBadgeLook};
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(1, badge));
    bench.DepositDone();
  }
  CHECK(RevealOf(bench).looks.empty());
}

TEST_CASE("Révélation : une annonce qui attendait son verdict ne survit pas à la fermeture") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  // Le dépôt est en vol : l'annonce du look attend son verdict.
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  REQUIRE(bench.desk.notice().empty());

  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  bench.OpenWithLooks(kCatalogue, 2);
  CHECK(RevealOf(bench).looks.empty());
  CHECK(bench.desk.notice().empty());
}

TEST_CASE("Révélation : la fenêtre refermée la ferme, et la reprise ne la rend pas") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.DepositDone();
  REQUIRE(RevealOf(bench).looks.size() == 1);

  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kClose), 0));
  bench.OpenWithLooks(kCatalogue, 2);
  CHECK(RevealOf(bench).looks.empty());
}

TEST_CASE("Révélation : la trame du geste ne montre que ce qu'il a rangé") {
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  std::vector<std::string> names;
  SECTION("une relecture du serveur y a joint un look appris d'ailleurs") {
    const std::array<std::uint32_t, 2> both = {kHatLook, kCapeLook};
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(3, both));
    names = {Named(kHatLook), Named(kCapeLook)};
  }
  SECTION("le staff en envoie un pendant que le dépôt attend son verdict") {
    const std::array<std::uint32_t, 1> cape = {kCapeLook};
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
    const std::array<std::uint32_t, 1> hat = {kHatLook};
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(3, hat));
    names = {Named(kCapeLook), Named(kHatLook)};
  }
  bench.DepositDone();
  // Tous se disent ; seul le chapeau rangé se montre.
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
  const ro::ui::ArmoryRevealView& reveal = RevealOf(bench);
  REQUIRE(reveal.looks.size() == 1);
  CHECK(reveal.looks[0].look.item_id == kHatLook);
}

TEST_CASE("Révélation : un geste qui ne range rien ne montre rien") {
  // Un set enfilé sans ranger les pièces remplacées, ou un objet qui n'est
  // pas un costume : aucun objet du geste ne porte le look annoncé.
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit();
  const std::array<std::uint32_t, 1> cape = {kCapeLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
  bench.DepositDone(kPlainHelm, ro::sim::kEquipHeadTop);
  CHECK(bench.desk.notice() ==
        moonclient::ArmoryLooksOpenedNotice(std::vector<std::string>{Named(kCapeLook)}).text);
  CHECK(RevealOf(bench).looks.empty());
}

TEST_CASE("Révélation : une commande plus ancienne restée sans réponse ne la retarde pas") {
  constexpr std::uint16_t kUnansweredSlot = 41;
  Bench bench;
  bench.OpenWithLooks(kCatalogue, 1);
  bench.Deposit(kUnansweredSlot);
  bench.Deposit();
  const std::array<std::uint32_t, 1> hat = {kHatLook};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, hat));
  bench.DepositDone();
  CHECK(bench.desk.armory().InFlight(ArmoryCommand::kDeposit, kUnansweredSlot));
  const std::vector<std::string> names = {Named(kHatLook)};
  CHECK(bench.desk.notice() == moonclient::ArmoryLooksOpenedNotice(names).text);
  REQUIRE(RevealOf(bench).looks.size() == 1);
}
