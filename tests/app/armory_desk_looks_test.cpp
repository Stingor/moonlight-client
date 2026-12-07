// LA COLLECTION DE LOOKS, VUE DE LA PARTIE — contre un serveur en boucle locale.
//
// 🔴 CE BANC TIENT CE QUE L'ONGLET NE PEUT PAS FAIRE SEUL :
//
//   · sans la règle du serveur, l'onglet ne se montre pas et rien ne part ;
//   · la collection ne se demande que quand l'onglet s'est dessiné, la session
//     tenant l'armurerie, et pas plus que la cadence du serveur n'en sert ;
//   · une nouvelle prise de l'armurerie la redemande ;
//   · la vue se compose depuis `sim` : noms, emplacements, acquis, révision,
//     paliers ;
//   · un costume qui n'a qu'un effet de chapeau montre le corps et son effet.

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/armory.h"
#include "ro/net/connection.h"
#include "ro/render/title_table.h"
#include "ro/sim/armory.h"
#include "ro/sim/armory_looks.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/hat_effect_items.h"
#include "ro/sim/world.h"
#include "ro/vfs/achievement_catalog.h"
#include "ro/vfs/achievement_database.h"

#include "items/armory_desk.h"
#include "items/armory_look_effects.h"
#include "items/armory_look_studio.h"
#include "items/armory_look_tiers.h"
#include "items/armory_look_views.h"
#include "items/armory_mannequin_canvas.h"
#include "items/armory_words.h"
#include "support/armory_frames.h"
#include "support/loopback_link.h"
#include "support/loopback_server.h"
#include "support/net_frames.h"

using moonclient::ArmoryDesk;
using moonclient::ArmoryLookViews;
using moonclient::ArmoryTables;
using ro::sim::ArmoryCommand;
using ro::sim::ArmoryResult;
using ro::test::LoopbackServer;
using ro::test_support::ArmoryCommandFrame;
using ro::test_support::ArmoryEntrySpec;
using ro::test_support::ArmoryListEndFrame;
using ro::test_support::ArmoryListFrame;
using ro::test_support::ArmoryListStartFrame;
using ro::test_support::ArmoryVerdictFrame;
using ro::test_support::FrameOf;
using ro::ui::ArmoryLookSlot;
using ro::ui::ArmoryLooksView;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWindowAction;
using ro::ui::ArmoryWindowState;

namespace {

constexpr std::uint32_t kNowMs = 10'000;
// Assez court pour qu'un essai qui n'attend RIEN ne traîne pas.
constexpr int kSilenceMs = 150;
constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint32_t kSword = 1116;
constexpr std::uint8_t kWeaponType = 5;
constexpr std::uint32_t kSwordNo = 101;
const std::vector<ArmoryEntrySpec> kOneSword = {{.piece_no = kSwordNo,
                                                 .item_id = kSword,
                                                 .type = kWeaponType,
                                                 .location = ro::sim::kEquipWeapon}};

[[nodiscard]] constexpr std::uint8_t Wire(ArmoryCommand command) {
  return static_cast<std::uint8_t>(command);
}
[[nodiscard]] constexpr std::uint8_t Wire(ArmoryResult result) {
  return static_cast<std::uint8_t>(result);
}

struct Bench {
  LoopbackServer server;
  ro::net::Connection link;
  ro::sim::World world;
  ArmoryWindowState state;
  ArmoryDesk desk;
  std::uint32_t now_ms = kNowMs;

  explicit Bench(bool looks_served) : link(ro::test::Connect(server)) {
    world.session().armory_protocol = ro::net::kArmoryProtocolPieces;
    world.session().server_rules_received = true;
    world.session().armory_looks_served = looks_served;
  }

  [[nodiscard]] std::vector<std::uint8_t> Command(int timeout_ms = 2000) {
    return ro::test_support::WithoutOpenSerial(
        server.Receive(ArmoryCommandFrame(0, 0).size(), timeout_ms));
  }
  [[nodiscard]] bool Silent() { return Command(kSilenceMs).empty(); }
  [[nodiscard]] bool Asked(ArmoryCommand command) {
    return Command() == ArmoryCommandFrame(Wire(command), 0);
  }
  void Feed(std::vector<std::uint8_t> bytes) {
    const ro::net::FrameOutcome outcome = desk.ApplyFrame(FrameOf(std::move(bytes)), now_ms);
    REQUIRE(
        (outcome == ro::net::FrameOutcome::kApplied || outcome == ro::net::FrameOutcome::kIgnored));
  }
  void LooksVerdict(ArmoryResult result) {
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kLooks), .result = Wire(result)}));
  }
  // Ouvre la fenêtre, et le serveur donne l'armurerie : une épée rangée.
  void OpenHeld() {
    desk.Toggle(state, link, world, now_ms);
    REQUIRE(Asked(ArmoryCommand::kOpen));
    const auto total = static_cast<std::uint16_t>(kOneSword.size());
    Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    Feed(ArmoryListFrame(kOneSword));
    Feed(ArmoryListEndFrame(total));
    Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    REQUIRE(desk.armory().open());
  }
  // Une image : l'onglet s'est dessiné ou non, puis le bureau route.
  void Frame(bool tab_drawn) {
    state.looks.tab_drawn = tab_drawn;
    desk.Apply(ArmoryWindowAction{}, state, link, world, now_ms);
  }
  [[nodiscard]] const ArmoryLooksView* Looks() {
    desk.Compose(ArmoryTables{}, world);
    return desk.view().looks;
  }
};

// UN ATELIER QUI SE COMPTE, avec ses toiles : la libération se voit.
struct StudioCounts {
  int studios_alive = 0;
  int canvases_alive = 0;
};

class TallyCanvas final : public moonclient::ArmoryMannequinCanvas {
 public:
  explicit TallyCanvas(StudioCounts& counts) : counts_(counts) { ++counts_.canvases_alive; }
  ~TallyCanvas() override { --counts_.canvases_alive; }
  TallyCanvas(const TallyCanvas&) = delete;
  TallyCanvas& operator=(const TallyCanvas&) = delete;
  TallyCanvas(TallyCanvas&&) = delete;
  TallyCanvas& operator=(TallyCanvas&&) = delete;

  [[nodiscard]] ro::ui::SkinImage Paint(const ro::render::ActorLook& /*look*/) override {
    constexpr float kSide = 64.0F;
    return ro::ui::SkinImage{.id = static_cast<ImTextureID>(1), .width = kSide, .height = kSide};
  }
  [[nodiscard]] ro::render::VignetteFraming framing() const noexcept override {
    return ro::render::VignetteFraming{.scale = 1.0F};
  }

 private:
  StudioCounts& counts_;
};

// UN PEINTRE D'EFFET QUI SE COMPTE, et note ce qu'on lui demande.
struct EffectCounts {
  int painters_alive = 0;
  moonclient::ArmoryLookEffectPose last_pose;
};

void NoPaint(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {}

class TallyEffectPainter final : public moonclient::ArmoryLookEffectPainter {
 public:
  explicit TallyEffectPainter(EffectCounts& counts) : counts_(counts) { ++counts_.painters_alive; }
  ~TallyEffectPainter() override { --counts_.painters_alive; }
  TallyEffectPainter(const TallyEffectPainter&) = delete;
  TallyEffectPainter& operator=(const TallyEffectPainter&) = delete;
  TallyEffectPainter(TallyEffectPainter&&) = delete;
  TallyEffectPainter& operator=(TallyEffectPainter&&) = delete;

  [[nodiscard]] ro::ui::DollOverlay Advance(const moonclient::ArmoryLookEffectPose& pose,
                                            std::uint32_t /*now_ms*/) override {
    counts_.last_pose = pose;
    return ro::ui::DollOverlay{.paint = &NoPaint, .painter = this};
  }
  void Rest() override {}
  void ForgetTextures() override {}

 private:
  EffectCounts& counts_;
};

class TallyStudio final : public moonclient::ArmoryLookStudio {
 public:
  explicit TallyStudio(StudioCounts& counts) : counts_(counts) { ++counts_.studios_alive; }
  ~TallyStudio() override { --counts_.studios_alive; }
  TallyStudio(const TallyStudio&) = delete;
  TallyStudio& operator=(const TallyStudio&) = delete;
  TallyStudio(TallyStudio&&) = delete;
  TallyStudio& operator=(TallyStudio&&) = delete;

  [[nodiscard]] std::unique_ptr<moonclient::ArmoryMannequinCanvas> MakeCanvas(
      std::size_t /*direction*/) override {
    return std::make_unique<TallyCanvas>(counts_);
  }

 private:
  StudioCounts& counts_;
};

}  // namespace

TEST_CASE("sans la règle du serveur, l'onglet Looks ne se montre pas et rien ne part") {
  Bench bench(false);
  bench.OpenHeld();
  bench.Frame(true);
  CHECK(bench.Silent());
  CHECK(bench.Looks() == nullptr);
  CHECK_FALSE(ArmoryDesk::LooksServed(bench.world));
}

TEST_CASE("la collection se demande à la prise, après la liste, onglet Looks fermé") {
  Bench bench(true);
  CHECK(ArmoryDesk::LooksServed(bench.world));

  // Avant que l'armurerie ne soit tenue : rien ne part, même onglet dessiné.
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));
  bench.Frame(true);
  CHECK(bench.Silent());
  {
    const ArmoryLooksView* looks = bench.Looks();
    REQUIRE(looks != nullptr);
    CHECK(looks->unheld);
  }

  // La liste arrive : tant qu'elle n'est pas finie, rien ne part.
  bench.Feed(ArmoryListStartFrame(1, kMaxPieces, {}));
  bench.Frame(false);
  CHECK(bench.Silent());
  bench.Feed(ArmoryListFrame(kOneSword));
  bench.Feed(ArmoryListEndFrame(1));
  // La liste finie, l'ouverture pas encore jugée : rien ne part.
  bench.Frame(false);
  CHECK(bench.Silent());
  bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = 1}));

  // Tenue : la demande part, l'onglet Looks jamais dessiné, et UNE fois.
  bench.Frame(false);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
  bench.Frame(false);
  CHECK(bench.Silent());
  CHECK(bench.desk.armory().InFlight(ArmoryCommand::kLooks, 0));
  const ArmoryLooksView* looks = bench.Looks();
  REQUIRE(looks != nullptr);
  CHECK(looks->loading);
  CHECK_FALSE(looks->failed);
}

TEST_CASE("une collection que le serveur dit fermée ne se redemande pas de la prise") {
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(false);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.LooksVerdict(ArmoryResult::kUnavailable);
  bench.now_ms += ro::sim::kArmoryLooksCadenceMs;
  bench.Frame(true);
  CHECK(bench.Silent());
  const ArmoryLooksView* looks = bench.Looks();
  REQUIRE(looks != nullptr);
  CHECK(looks->failed);

  // UNE NOUVELLE PRISE la redemande.
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.OpenHeld();
  bench.Frame(false);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
}

TEST_CASE("une collection qui ne vient pas se redemande une fois, puis l'onglet le dit") {
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  // Le verdict arrive sans liste : la demande se refait, sans rien dire.
  bench.LooksVerdict(ArmoryResult::kOk);
  CHECK(bench.desk.notice().empty());
  bench.Frame(true);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
  bench.LooksVerdict(ArmoryResult::kOk);
  bench.Frame(true);
  CHECK(bench.Silent());
  const ArmoryLooksView* looks = bench.Looks();
  REQUIRE(looks != nullptr);
  CHECK(looks->failed);
  CHECK_FALSE(looks->loading);

  // UNE NOUVELLE PRISE la redemande.
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  bench.OpenHeld();
  CHECK_FALSE(bench.Looks()->failed);
  bench.Frame(true);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
}

TEST_CASE("un refus pour la vitesse attend son pas, en silence, et rend son essai") {
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.LooksVerdict(ArmoryResult::kTooFast);
  CHECK(bench.desk.notice().empty());

  bench.now_ms += ro::sim::kArmoryLooksCadenceMs - 1;
  bench.Frame(true);
  CHECK(bench.Silent());
  bench.now_ms += 1;
  bench.Frame(true);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
  // L'essai rendu : un verdict sans liste laisse encore une demande.
  bench.LooksVerdict(ArmoryResult::kOk);
  bench.Frame(true);
  CHECK(bench.Asked(ArmoryCommand::kLooks));
}

TEST_CASE("la collection arrivée se montre, ne se redemande pas, et s'oublie à la fermeture") {
  constexpr std::uint32_t kHat = 19500;
  constexpr std::uint32_t kCape = 20500;
  const std::vector<ro::test_support::ArmoryLookSpec> looks = {
      {.item_id = kHat, .sprite = 300, .flags = ro::test_support::kArmoryLookAcquiredWire},
      {.item_id = kCape, .sprite = 60, .flags = ro::test_support::kArmoryLookGarmentWire}};
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.Feed(ro::test_support::ArmoryLookListFrame(2, 1, 0, looks));
  bench.Feed(ArmoryVerdictFrame(
      {.cmd = Wire(ArmoryCommand::kLooks), .result = Wire(ArmoryResult::kOk), .count = 1}));
  CHECK(bench.desk.notice().empty());

  const ArmoryLooksView* view = bench.Looks();
  REQUIRE(view != nullptr);
  CHECK_FALSE(view->loading);
  CHECK_FALSE(view->failed);
  REQUIRE(view->looks.size() == 2);
  CHECK(view->looks[0].item_id == kHat);
  CHECK(view->looks[0].acquired);
  CHECK(view->looks[1].slot == ArmoryLookSlot::kGarment);
  CHECK_FALSE(view->looks[1].acquired);
  const std::uint32_t revision = view->revision;

  // Entière, elle ne se redemande pas à chaque image de l'onglet.
  bench.Frame(true);
  CHECK(bench.Silent());

  // Un geste ouvre la cape : la vue se recompose.
  const std::array<std::uint32_t, 1> cape = {kCape};
  bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
  view = bench.Looks();
  CHECK(view->revision != revision);
  CHECK(view->looks[1].acquired);

  // Refermer l'oublie.
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kClose));
  CHECK(bench.desk.armory().looks().looks().empty());
}

TEST_CASE("une nouvelle prise ne garde pas une collection périmée") {
  constexpr std::uint32_t kHat = 19500;
  constexpr std::uint32_t kCape = 20500;
  constexpr std::uint16_t kHatSprite = 300;
  constexpr std::uint16_t kCapeSprite = 60;
  const std::array<std::uint32_t, 1> cape = {kCape};
  const auto total = static_cast<std::uint16_t>(kOneSword.size());
  const std::vector<ro::test_support::ArmoryLookSpec> before = {
      {.item_id = kHat, .sprite = kHatSprite, .flags = ro::test_support::kArmoryLookAcquiredWire},
      {.item_id = kCape, .sprite = kCapeSprite, .flags = ro::test_support::kArmoryLookGarmentWire}};
  // Un autre compte de jeu a ouvert la cape pendant que celui-ci la rendait.
  const std::vector<ro::test_support::ArmoryLookSpec> after = {
      before[0],
      {.item_id = kCape,
       .sprite = kCapeSprite,
       .flags = static_cast<std::uint8_t>(ro::test_support::kArmoryLookAcquiredWire |
                                          ro::test_support::kArmoryLookGarmentWire)}};

  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.Feed(ro::test_support::ArmoryLookListFrame(2, 1, 0, before));
  bench.LooksVerdict(ArmoryResult::kOk);
  REQUIRE(bench.desk.armory().looks().complete());
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kClose));

  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));

  SECTION("la prise aboutit : la collection se redemande, et arrive à jour") {
    // L'ORDRE DU SERVEUR : les looks relus en prenant le verrou, juste avant
    // le verdict de l'ouverture — avant la liste des pièces, ou après.
    SECTION("annoncés avant la liste des pièces") {
      bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
      bench.Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
      bench.Feed(ArmoryListFrame(kOneSword));
      bench.Feed(ArmoryListEndFrame(total));
    }
    SECTION("annoncés après la liste des pièces") {
      bench.Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
      bench.Feed(ArmoryListFrame(kOneSword));
      bench.Feed(ArmoryListEndFrame(total));
      bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
    }
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    REQUIRE(bench.desk.armory().open());
    // Aucune liste de la prise d'avant ne survit pour rester périmée.
    CHECK(bench.desk.armory().looks().looks().empty());
    CHECK(bench.desk.armory().looks().acquired() == 0);

    bench.Frame(true);
    REQUIRE(bench.Asked(ArmoryCommand::kLooks));
    bench.Feed(ro::test_support::ArmoryLookListFrame(2, 2, 0, after));
    bench.LooksVerdict(ArmoryResult::kOk);
    const ArmoryLooksView* view = bench.Looks();
    REQUIRE(view != nullptr);
    REQUIRE(view->looks.size() == 2);
    CHECK(view->looks[1].acquired);
    CHECK(bench.desk.armory().looks().acquired() == 2);
  }

  SECTION("la prise abandonnée en vol n'applique rien") {
    bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
    REQUIRE(bench.Asked(ArmoryCommand::kClose));
    bench.Feed(ro::test_support::ArmoryLookOpenedFrame(2, cape));
    bench.Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    bench.Feed(ArmoryListFrame(kOneSword));
    bench.Feed(ArmoryListEndFrame(total));
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    CHECK_FALSE(bench.desk.armory().open());
    CHECK(bench.desk.armory().looks().looks().empty());
    CHECK(bench.desk.armory().looks().acquired() == 0);
  }
}

TEST_CASE("non tenue, la collection ne se dit pas en réception") {
  Bench bench(true);
  bench.desk.Toggle(bench.state, bench.link, bench.world, bench.now_ms);
  REQUIRE(bench.Asked(ArmoryCommand::kOpen));

  SECTION("un autre compte de jeu la tient") {
    bench.Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kOpen), .result = Wire(ArmoryResult::kInUse)}));
  }
  SECTION("le serveur ne la donne pas") {
    bench.Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kOpen), .result = Wire(ArmoryResult::kBusy)}));
  }
  SECTION("le serveur dit qu'elle n'est plus tenue") {
    const auto total = static_cast<std::uint16_t>(kOneSword.size());
    bench.Feed(ArmoryListStartFrame(total, kMaxPieces, {}));
    bench.Feed(ArmoryListFrame(kOneSword));
    bench.Feed(ArmoryListEndFrame(total));
    bench.Feed(ArmoryVerdictFrame({.cmd = Wire(ArmoryCommand::kOpen), .count = total}));
    REQUIRE(bench.desk.armory().open());
    REQUIRE_FALSE(bench.Looks()->unheld);
    REQUIRE(bench.Looks()->loading);
    bench.Feed(ArmoryVerdictFrame(
        {.cmd = Wire(ArmoryCommand::kLooks), .result = Wire(ArmoryResult::kNotOpen)}));
  }
  REQUIRE_FALSE(bench.desk.armory().open());
  bench.Frame(true);
  CHECK(bench.Silent());
  const ArmoryLooksView* const looks = bench.Looks();
  REQUIRE(looks != nullptr);
  CHECK(looks->unheld);
  CHECK_FALSE(looks->loading);
  CHECK_FALSE(looks->failed);
}

TEST_CASE("la session finie libère les pantins des looks et leur atelier") {
  constexpr std::uint32_t kHat = 19500;
  constexpr std::uint16_t kHatSprite = 300;
  constexpr std::uint16_t kKnight = 7;
  const std::vector<ro::test_support::ArmoryLookSpec> looks = {
      {.item_id = kHat, .sprite = kHatSprite, .flags = ro::test_support::kArmoryLookAcquiredWire}};
  StudioCounts counts;
  Bench bench(true);
  bench.desk.SeeLookStudio([&counts]() -> std::unique_ptr<moonclient::ArmoryLookStudio> {
    return std::make_unique<TallyStudio>(counts);
  });
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.Feed(ro::test_support::ArmoryLookListFrame(1, 1, 0, looks));
  bench.LooksVerdict(ArmoryResult::kOk);

  ro::render::ActorLook body;
  body.player = true;
  body.job = kKnight;
  bench.state.looks.tab_drawn = true;
  bench.state.looks.vignettes_drawn = {kHat};
  bench.desk.ComposeLooks(&body, bench.state.looks);
  REQUIRE(counts.studios_alive == 1);
  REQUIRE(counts.canvases_alive == 1);

  // Un autre onglet garde tout.
  bench.state.looks.tab_drawn = false;
  bench.desk.ComposeLooks(&body, bench.state.looks);
  CHECK(counts.canvases_alive == 1);

  // LA PARTIE FINIE, sans un mot au serveur : l'atelier, sa garde-robe et ses
  // toiles partent avec elle.
  bench.desk.Forget(bench.state, false);
  CHECK(counts.studios_alive == 0);
  CHECK(counts.canvases_alive == 0);
  CHECK(bench.desk.look_vignettes().held() == 0);
  CHECK(bench.Silent());
}

TEST_CASE("un costume qui n'a qu'un effet de chapeau montre le corps, et l'effet dessus") {
  constexpr std::uint32_t kWave = 31056;
  constexpr ro::sim::HatEffectId kWaveEffect = 23;
  constexpr std::uint16_t kKnight = 7;
  const std::vector<ro::test_support::ArmoryLookSpec> looks = {{.item_id = kWave, .sprite = 0}};
  StudioCounts counts;
  EffectCounts effects;
  Bench bench(true);
  bench.desk.SeeLookStudio([&counts]() -> std::unique_ptr<moonclient::ArmoryLookStudio> {
    return std::make_unique<TallyStudio>(counts);
  });
  bench.desk.SeeLookEffectPainter(
      [&effects]() -> std::unique_ptr<moonclient::ArmoryLookEffectPainter> {
        return std::make_unique<TallyEffectPainter>(effects);
      });
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.Feed(ro::test_support::ArmoryLookListFrame(1, 0, 0, looks));
  bench.LooksVerdict(ArmoryResult::kOk);

  ro::sim::HatEffectItems hats;
  hats.Tell(kWave, static_cast<std::int16_t>(kWaveEffect));
  bench.desk.Compose(ArmoryTables{.hat_effects = &hats}, bench.world);
  REQUIRE(bench.desk.view().looks != nullptr);
  REQUIRE(bench.desk.view().looks->looks.size() == 1);
  CHECK_FALSE(bench.desk.view().looks->looks[0].has_sprite);
  CHECK(bench.desk.view().looks->looks[0].has_effect);

  ro::render::ActorLook body;
  body.player = true;
  body.job = kKnight;
  bench.state.looks.tab_drawn = true;
  bench.state.looks.vignettes_drawn = {kWave};
  bench.desk.ComposeLooks(&body, bench.state.looks);
  // LE CORPS SEUL se peint, et l'effet se pose sur son cadrage, en silhouette :
  // le costume n'est pas acquis.
  CHECK(counts.canvases_alive == 1);
  CHECK(effects.painters_alive == 1);
  CHECK(effects.last_pose.effects == moonclient::ArmoryWornEffects(kWaveEffect));
  CHECK(effects.last_pose.framing.usable());
  CHECK(effects.last_pose.margin_boxes == ro::ui::kArmoryLookEffectMarginBoxes);
  REQUIRE(effects.last_pose.dye.has_value());
  CHECK(effects.last_pose.dye->darken);
  const ro::ui::ArmoryLookView& wave = bench.desk.view().looks->looks[0];
  CHECK(wave.vignette.usable());
  CHECK(wave.effect.paint != nullptr);

  // SANS LA TABLE DES EFFETS, le même costume n'a ni pantin ni effet : son
  // peintre passe en réserve.
  bench.desk.Compose(ArmoryTables{}, bench.world);
  CHECK_FALSE(bench.desk.view().looks->looks[0].has_effect);
  bench.desk.ComposeLooks(&body, bench.state.looks);
  CHECK(bench.desk.look_effects().spare() == 1);
  CHECK(bench.desk.view().looks->looks[0].effect.paint == nullptr);

  // L'onglet caché libère les peintres ; la partie finie, tout.
  bench.desk.Compose(ArmoryTables{.hat_effects = &hats}, bench.world);
  bench.desk.ComposeLooks(&body, bench.state.looks);
  REQUIRE(effects.painters_alive == 1);
  bench.state.looks.tab_drawn = false;
  bench.desk.ComposeLooks(&body, bench.state.looks);
  CHECK(effects.painters_alive == 0);
  bench.desk.Forget(bench.state, false);
  CHECK(counts.canvases_alive == 0);
  CHECK(bench.Silent());
}

TEST_CASE("le mannequin d'un set à effet se réduit dès sa première image") {
  constexpr ro::sim::HatEffectId kGlow = 23;
  constexpr std::uint16_t kBladeSet = 1;
  constexpr std::size_t kWeaponPlace = 1;
  Bench bench(true);
  bench.OpenHeld();
  bench.Feed(ro::test_support::ArmorySetFrame(
      {.set_no = kBladeSet, .name = "Lame", .pieces = {{kWeaponPlace, kSwordNo}}}));
  ro::sim::HatEffectItems hats;
  hats.Tell(kSword, static_cast<std::int16_t>(kGlow));
  // AUCUN SET N'A ENCORE ÉTÉ POSÉ : l'onglet revient, ou s'ouvre.
  bench.desk.Compose(ArmoryTables{.hat_effects = &hats}, bench.world);
  REQUIRE(bench.desk.view().sets.size() == 1);
  CHECK(bench.desk.view().sets[0].has_effect);
  // Sans la table des effets, rien ne s'allume.
  bench.desk.Compose(ArmoryTables{}, bench.world);
  CHECK_FALSE(bench.desk.view().sets[0].has_effect);
}

TEST_CASE("un refus de la demande des looks ne se dit pas : l'onglet le montre") {
  // Le joueur n'a rien demandé : la collection part seule à la prise.
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.LooksVerdict(ArmoryResult::kFail);
  CHECK(bench.desk.notice().empty());
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  bench.LooksVerdict(ArmoryResult::kUnavailable);
  CHECK(bench.desk.notice().empty());
  const ArmoryLooksView* looks = bench.Looks();
  REQUIRE(looks != nullptr);
  CHECK(looks->failed);
}

TEST_CASE("une demande des looks sans réponse ne dit pas « pas de réponse »") {
  Bench bench(true);
  bench.OpenHeld();
  bench.Frame(true);
  REQUIRE(bench.Asked(ArmoryCommand::kLooks));
  SECTION("seule, elle se tait") {
    bench.now_ms += ro::sim::kArmoryOrderGraceMs;
    bench.Frame(false);
    CHECK(bench.desk.notice().empty());
  }
  SECTION("avec un geste du joueur resté sans réponse, le silence se dit") {
    bench.desk.Apply({.verb = ArmoryVerb::kWithdraw, .piece_no = kSwordNo}, bench.state, bench.link,
                     bench.world, bench.now_ms);
    REQUIRE(bench.Command() == ArmoryCommandFrame(Wire(ArmoryCommand::kWithdraw), kSwordNo));
    bench.now_ms += ro::sim::kArmoryOrderGraceMs;
    bench.Frame(false);
    CHECK(bench.desk.notice() ==
          moonclient::ArmoryLocalRefusalText(moonclient::ArmoryLocalRefusal::kNoAnswer));
  }
}

TEST_CASE("les vues des looks se composent depuis la collection, et seulement quand elle change") {
  constexpr std::uint32_t kHat = 19500;
  constexpr std::uint32_t kAura = 19600;
  constexpr std::uint32_t kCape = 20500;
  constexpr std::uint16_t kHatSprite = 300;
  constexpr std::uint16_t kCapeSprite = 60;
  ro::sim::ArmoryLooks collection;
  collection.ReceiveChunk(ro::sim::ArmoryLookChunk{
      .total = 3,
      .acquired = 1,
      .first = 0,
      .looks = {{.item_id = kHat, .sprite = kHatSprite, .acquired = true, .garment = false},
                {.item_id = kAura, .sprite = 0, .acquired = false, .garment = false},
                {.item_id = kCape, .sprite = kCapeSprite, .acquired = false, .garment = true}}});
  REQUIRE(collection.complete());

  ArmoryLookViews views;
  views.Refresh(collection, ArmoryTables{});
  const std::uint32_t first_revision = views.revision();
  REQUIRE(views.looks().size() == 3);
  const ro::ui::ArmoryLookView& hat = views.looks()[0];
  CHECK(hat.item_id == kHat);
  // Sans table des objets, le nom dit au moins l'objet.
  CHECK(hat.name == "#" + std::to_string(kHat));
  CHECK(hat.slot == ArmoryLookSlot::kHead);
  CHECK(hat.acquired);
  CHECK(hat.has_sprite);
  CHECK_FALSE(views.looks()[1].has_sprite);
  CHECK(views.looks()[2].slot == ArmoryLookSlot::kGarment);
  CHECK_FALSE(views.looks()[2].acquired);

  // La même liste ne recompose rien.
  views.Refresh(collection, ArmoryTables{});
  CHECK(views.revision() == first_revision);

  // Un look qui s'ouvre recompose.
  collection.ReceiveOpened(ro::sim::ArmoryLooksOpened{.acquired = 2, .item_ids = {kCape}});
  views.Refresh(collection, ArmoryTables{});
  CHECK(views.revision() != first_revision);
  CHECK(views.looks()[2].acquired);

  views.Forget();
  CHECK(views.looks().empty());
}

TEST_CASE("un skin neuf efface les icônes des looks, qui se relisent") {
  constexpr std::uint32_t kAura = 19600;
  ro::sim::ArmoryLooks collection;
  collection.ReceiveChunk(ro::sim::ArmoryLookChunk{
      .total = 1,
      .acquired = 0,
      .first = 0,
      .looks = {{.item_id = kAura, .sprite = 0, .acquired = false, .garment = false}}});
  REQUIRE(collection.complete());
  ArmoryLookViews views;
  views.Refresh(collection, ArmoryTables{});
  REQUIRE(views.looks().size() == 1);
  const moonclient::ArmoryLookVignettes vignettes;
  const moonclient::ArmoryLookEffects effects;
  // Chaque lecture rend une image plus large que la précédente.
  int reads = 0;
  const auto read = [&reads](std::uint32_t) {
    ++reads;
    return ro::ui::SkinImage{.width = static_cast<float>(reads), .height = 1.0F};
  };
  views.Dress(vignettes, effects, {}, {.generation = 0, .read = read});
  CHECK(views.looks()[0].icon.width == 1.0F);
  views.Dress(vignettes, effects, {}, {.generation = 0, .read = read});
  CHECK(reads == 1);
  // L'onglet caché ne lit rien, mais un skin neuf efface l'icône morte.
  views.Dress(vignettes, effects, {}, {.generation = 1});
  CHECK_FALSE(views.looks()[0].icon.usable());
  // L'onglet revenu relit l'icône.
  views.Dress(vignettes, effects, {}, {.generation = 1, .read = read});
  CHECK(reads == 2);
  CHECK(views.looks()[0].icon.width == 2.0F);
}

TEST_CASE("les paliers se lisent dans la base des succès") {
  constexpr std::string_view kTable = R"(
version: 1
achievements:
  900001:
    {name: "Premier look", score: 10, targets: [[0, 1]], reward: {item: 0, title: 0, script: false},
     dependents: [],
     window: {summary: s, details: d, gauge: counts, group: LOOKS, major: 1, minor: 0,
              objectives: [{text: "Acquire"}]}}
  900002:
    {name: "Dix looks", score: 20, targets: [[0, 10]], reward: {item: 0, title: 1000, script: false},
     dependents: [],
     window: {summary: s, details: d, gauge: counts, group: LOOKS, major: 1, minor: 0,
              objectives: [{text: "Acquire"}]}}
  900003:
    {name: "Sans points", score: 0, targets: [[0, 25]], reward: {item: 0, title: 1000, script: false},
     dependents: [],
     window: {summary: s, details: d, gauge: counts, group: LOOKS, major: 1, minor: 0,
              objectives: [{text: "Acquire"}]}}
  900004:
    {name: "Rien", score: 0, targets: [[0, 50]], reward: {item: 0, title: 0, script: false},
     dependents: [],
     window: {summary: s, details: d, gauge: counts, group: LOOKS, major: 1, minor: 0,
              objectives: [{text: "Acquire"}]}}
)";
  constexpr std::string_view kTitles = R"(
version: 1
titles:
  1000: Collectionneur
)";
  auto database = ro::vfs::AchievementDatabase::Parse(kTable);
  REQUIRE(database.has_value());
  const ro::vfs::AchievementCatalog catalog = ro::vfs::AchievementCatalog::Of(*database);
  auto titles = ro::render::TitleTable::Parse(kTitles);
  REQUIRE(titles.has_value());

  // Un succès inconnu ne fait pas de palier.
  constexpr std::array<std::uint32_t, 5> kIds = {900001, 900002, 900003, 900004, 900099};
  const std::vector<moonclient::ArmoryLookTier> tiers =
      moonclient::ArmoryLookTiersOf(&catalog, &*titles, kIds);
  REQUIRE(tiers.size() == 4);
  CHECK(tiers[0].threshold == 1);
  CHECK(tiers[0].name == "Premier look");
  CHECK(tiers[0].reward == "10 points");
  CHECK(tiers[1].threshold == 10);
  CHECK(tiers[1].reward == "20 points, et le titre « Collectionneur »");
  // Le score se lit dans la fiche : nul, il ne se dit pas.
  CHECK(tiers[2].reward == "Le titre « Collectionneur »");
  CHECK(tiers[3].threshold == 50);
  CHECK(tiers[3].reward.empty());

  // Sans base, aucun.
  CHECK(moonclient::ArmoryLookTiersOf(nullptr, &*titles, kIds).empty());
}
