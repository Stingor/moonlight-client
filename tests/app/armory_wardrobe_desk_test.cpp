// LA GARDE-ROBE, VUE DE LA PARTIE : ce que les vues des looks en composent, et
// ce que le bureau envoie pour porter, retirer et débloquer, contre un serveur
// en boucle locale.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/world.h"

#include "items/armory_desk.h"
#include "items/armory_look_views.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"
#include "support/wire_bytes.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryLookViews;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryLookPlace;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryLookWearBar;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWardrobePlace;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kNowMs = 10'000;
constexpr int kSilenceMs = 150;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kHat = 19500;
constexpr std::uint32_t kAura = 19600;
constexpr std::uint32_t kCape = 20500;
constexpr std::uint16_t kHatSprite = 300;
constexpr std::uint16_t kCapeSprite = 60;
constexpr std::uint32_t kTransmog = 5013;
constexpr std::uint32_t kAuraNo = 7;
// [op:2][len:2][cmd:1][arg:4], et le représentant d'un port.
constexpr std::size_t kCommandHead = 9;
constexpr std::size_t kItemIdSize = 4;

[[nodiscard]] std::size_t RankOf(ArmoryWardrobePlace place) {
  return static_cast<std::size_t>(place);
}

// Une coiffe acquise portable en haut et au milieu, une aura sans sprite qui
// manque, une cape acquise hors du job.
[[nodiscard]] ro::sim::ArmoryLooks Collection() {
  ro::sim::ArmoryLooks collection;
  collection.ReceiveChunk(ro::sim::ArmoryLookChunk{
      .total = 3,
      .acquired = 2,
      .first = 0,
      .looks = {
          {.item_id = kHat,
           .sprite = kHatSprite,
           .acquired = true,
           .wearable = true,
           .at_top = true,
           .at_mid = true},
          {.item_id = kAura, .sprite = 0, .acquired = false, .wearable = true, .at_top = true},
          {.item_id = kCape,
           .sprite = kCapeSprite,
           .acquired = true,
           .garment = true,
           .wearable = false}}});
  REQUIRE(collection.complete());
  return collection;
}

[[nodiscard]] ro::ui::ArmoryPieceView StoredAura(bool bound) {
  return ro::ui::ArmoryPieceView{.piece_no = kAuraNo,
                                 .item_id = kAura,
                                 .name = "Aura",
                                 .place = ro::ui::ArmoryPlace::kStored,
                                 .costume_places = 1U << ro::ui::kArmoryHeadTopPlace,
                                 .bound = bound,
                                 .costume = true};
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;

  explicit Bench(bool wardrobe) : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
    world.session().armory_looks_served = true;
    world.session().armory_wardrobe_served = wardrobe;
  }
  void Feed(std::vector<std::uint8_t> bytes) {
    const ro::net::FrameOutcome outcome = desk.ApplyFrame(FrameOf(std::move(bytes)), kNowMs);
    REQUIRE(
        (outcome == ro::net::FrameOutcome::kApplied || outcome == ro::net::FrameOutcome::kIgnored));
  }
  // Ouvre la fenêtre, et le serveur donne une armurerie vide.
  void OpenHeld() {
    desk.Toggle(state, link, world, kNowMs);
    REQUIRE_FALSE(server.Receive(kCommandHead).empty());
    Feed(ro::test_support::ArmoryListStartFrame(0, kMaxPieces, {}));
    Feed(ro::test_support::ArmoryListEndFrame(0));
    Feed(ArmoryVerdictFrame({.cmd = static_cast<std::uint8_t>(ArmoryCommand::kOpen)}));
    REQUIRE(desk.armory().open());
  }
  void Do(ArmoryWindowAction action) { desk.Apply(action, state, link, world, kNowMs); }
  [[nodiscard]] const ro::ui::ArmoryLooksView& Looks() {
    desk.Compose(ArmoryTables{}, world);
    REQUIRE(desk.view().looks != nullptr);
    return *desk.view().looks;
  }
};

[[nodiscard]] std::vector<std::uint8_t> Head(std::uint8_t size, ArmoryCommand command,
                                             std::uint32_t arg) {
  std::vector<std::uint8_t> bytes = {0x7A, 0x0F, size, 0, static_cast<std::uint8_t>(command)};
  ro::test_support::PutU32(bytes, arg);
  return bytes;
}

}  // namespace

TEST_CASE("Garde-robe : les vues disent où un look se porte, et pourquoi non",
          "[app][armory][wardrobe]") {
  ArmoryLookViews views;
  views.Refresh(Collection(), ArmoryTables{});
  REQUIRE(views.looks().size() == 3);
  const ro::ui::ArmoryLookView& hat = views.looks()[0];
  CHECK(hat.fits[RankOf(ArmoryWardrobePlace::kTop)]);
  CHECK(hat.fits[RankOf(ArmoryWardrobePlace::kMid)]);
  CHECK_FALSE(hat.fits[RankOf(ArmoryWardrobePlace::kLow)]);
  CHECK_FALSE(hat.fits[RankOf(ArmoryWardrobePlace::kGarment)]);
  CHECK(hat.wear_bar == ArmoryLookWearBar::kNone);
  CHECK(views.looks()[1].wear_bar == ArmoryLookWearBar::kNoSprite);
  const ro::ui::ArmoryLookView& cape = views.looks()[2];
  CHECK(cape.fits[RankOf(ArmoryWardrobePlace::kGarment)]);
  CHECK(cape.wear_bar == ArmoryLookWearBar::kJob);
}

TEST_CASE("Garde-robe : l'état porté se compose sur les vues et par place",
          "[app][armory][wardrobe]") {
  ro::sim::ArmoryLooks collection = Collection();
  collection.ReceiveWorn(
      {{.place = ArmoryLookPlace::kLow, .transmog = kTransmog},
       {.place = ArmoryLookPlace::kTop, .look_item_id = kHat},
       {.place = ArmoryLookPlace::kMid, .look_item_id = kHat, .hidden_job = true}});
  ArmoryLookViews views;
  views.Refresh(collection, ArmoryTables{});
  const ro::ui::ArmoryLookView& hat = views.looks()[0];
  CHECK(hat.worn_at[RankOf(ArmoryWardrobePlace::kTop)]);
  CHECK(hat.worn_at[RankOf(ArmoryWardrobePlace::kMid)]);
  CHECK_FALSE(hat.worn_at[RankOf(ArmoryWardrobePlace::kLow)]);
  const auto& worn = views.worn();
  CHECK(worn[RankOf(ArmoryWardrobePlace::kTop)].look_item_id == kHat);
  CHECK(worn[RankOf(ArmoryWardrobePlace::kTop)].look_name == "#" + std::to_string(kHat));
  CHECK(worn[RankOf(ArmoryWardrobePlace::kMid)].hidden_job);
  CHECK(worn[RankOf(ArmoryWardrobePlace::kLow)].look_item_id == 0);
  CHECK(worn[RankOf(ArmoryWardrobePlace::kLow)].transmog_name == "#" + std::to_string(kTransmog));
  CHECK(worn[RankOf(ArmoryWardrobePlace::kGarment)].look_item_id == 0);
  CHECK(worn[RankOf(ArmoryWardrobePlace::kGarment)].transmog_name.empty());

  // L'état suivant, vide, ne garde rien.
  collection.ReceiveWorn({});
  views.Refresh(collection, ArmoryTables{});
  CHECK_FALSE(views.looks()[0].worn_at[RankOf(ArmoryWardrobePlace::kTop)]);
  CHECK(views.worn()[RankOf(ArmoryWardrobePlace::kTop)].look_item_id == 0);
}

TEST_CASE("Garde-robe : seul un costume rangé et libre propose le déblocage",
          "[app][armory][wardrobe]") {
  const ro::sim::ArmoryLooks collection = Collection();
  const moonclient::ArmoryItemSprite no_sprite = [](std::uint32_t) { return 0U; };
  ArmoryLookViews views;
  views.Refresh(collection, ArmoryTables{});
  const std::vector<ro::ui::ArmoryPieceView> free = {StoredAura(false)};
  views.JoinPieces(collection, free, 1, no_sprite);
  CHECK(views.looks()[1].unlock_piece_no == kAuraNo);
  CHECK(views.looks()[1].unlock_piece_name == "Aura");

  // Liée, elle n'en débloque plus.
  const std::vector<ro::ui::ArmoryPieceView> bound = {StoredAura(true)};
  views.JoinPieces(collection, bound, 2, no_sprite);
  CHECK(views.looks()[1].unlock_piece_no == 0);
}

TEST_CASE("Garde-robe : porter, retirer et débloquer partent par le bureau",
          "[app][armory][wardrobe]") {
  Bench bench(true);
  bench.OpenHeld();
  CHECK(bench.Looks().wardrobe);
  CHECK_FALSE(bench.Looks().wardrobe_pending);

  bench.Do({.verb = ArmoryVerb::kWearLook,
            .look_id = kHat,
            .wardrobe_place = ArmoryWardrobePlace::kTop});
  std::vector<std::uint8_t> wear = Head(13, ArmoryCommand::kLookWear, 8);
  ro::test_support::PutU32(wear, kHat);
  CHECK(bench.server.Receive(kCommandHead + kItemIdSize) == wear);
  // LA COLLECTION SE DEMANDE À LA MÊME IMAGE, le drapeau de la garde-robe posé.
  CHECK(bench.server.Receive(kCommandHead) ==
        Head(9, ArmoryCommand::kLooks, ro::net::kArmoryLooksWardrobe));
  CHECK(bench.Looks().wardrobe_pending);
  // Le verdict dit le port, et rouvre les gestes.
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = static_cast<std::uint8_t>(ArmoryCommand::kLookWear), .arg = 8, .count = 1}));
  CHECK_FALSE(bench.Looks().wardrobe_pending);
  CHECK(bench.desk.view().notice == "« #19500 » est porté : Haut de tête.");

  bench.Do({.verb = ArmoryVerb::kRemoveLook,
            .look_id = kCape,
            .wardrobe_place = ArmoryWardrobePlace::kGarment});
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLookRemove, 2));

  bench.Do({.verb = ArmoryVerb::kUnlockLook, .piece_no = kAuraNo});
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLookUnlock, kAuraNo));
}

TEST_CASE(
    "Garde-robe : « Débloquer les looks rangés » lie les costumes un par un, puis dit le bilan",
    "[app][armory][wardrobe]") {
  constexpr std::uint32_t kOtherNo = 8;
  const auto unlock_verdict = [](std::uint32_t piece_no, ArmoryResult result) {
    return ArmoryVerdictFrame({.cmd = static_cast<std::uint8_t>(ArmoryCommand::kLookUnlock),
                               .result = static_cast<std::uint8_t>(result),
                               .arg = piece_no,
                               .count = 1});
  };
  Bench bench(true);
  bench.OpenHeld();

  // LE PREMIER PART SEUL, à l'image même ; le second attend son verdict.
  bench.Do({.verb = ArmoryVerb::kUnlockLooks, .entries = {kAuraNo, kOtherNo}});
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLookUnlock, kAuraNo));
  CHECK(bench.server.Receive(kCommandHead) ==
        Head(9, ArmoryCommand::kLooks, ro::net::kArmoryLooksWardrobe));
  CHECK(bench.Looks().unlocks_waiting == 2);
  bench.Do({});
  CHECK(bench.server.Receive(1, kSilenceMs).empty());

  // UN REFUS POUR LA VITESSE fait attendre la file, puis rejoue le même.
  bench.Feed(unlock_verdict(kAuraNo, ArmoryResult::kTooFast));
  CHECK(bench.Looks().unlocks_waiting == 2);
  bench.Do({});
  CHECK(bench.server.Receive(1, kSilenceMs).empty());
  bench.desk.Apply({}, bench.state, bench.link, bench.world, kNowMs + 1000);
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLookUnlock, kAuraNo));

  // FAIT, IL SE TAIT, et le suivant part.
  bench.Feed(unlock_verdict(kAuraNo, ArmoryResult::kOk));
  CHECK(bench.Looks().unlocks_waiting == 1);
  bench.desk.Apply({}, bench.state, bench.link, bench.world, kNowMs + 1000);
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLookUnlock, kOtherNo));

  // LE DERNIER VERDICT DIT LE BILAN.
  bench.Feed(unlock_verdict(kOtherNo, ArmoryResult::kOk));
  CHECK(bench.Looks().unlocks_waiting == 0);
  CHECK(bench.desk.view().notice == "Déblocage terminé : 2 look(s) débloqué(s).");
  bench.desk.Apply({}, bench.state, bench.link, bench.world, kNowMs + 1000);
  CHECK(bench.server.Receive(1, kSilenceMs).empty());
}

TEST_CASE("Garde-robe : sans la règle, rien ne part et l'onglet n'offre rien",
          "[app][armory][wardrobe]") {
  Bench bench(false);
  bench.OpenHeld();
  CHECK_FALSE(bench.Looks().wardrobe);
  bench.Do({.verb = ArmoryVerb::kWearLook,
            .look_id = kHat,
            .wardrobe_place = ArmoryWardrobePlace::kTop});
  // Seule la collection part, sans le drapeau.
  CHECK(bench.server.Receive(kCommandHead) == Head(9, ArmoryCommand::kLooks, 0));
  CHECK(bench.server.Receive(1, kSilenceMs).empty());
  // Le refus se dit.
  CHECK_FALSE(bench.Looks().wardrobe);
  CHECK_FALSE(bench.desk.view().notice.empty());
}
