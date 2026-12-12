// LES EFFETS DES ÉTATS DE COSTUME : un `.str` attaché à son porteur tant que
// l'état tient, posé à l'ancre d'un chapeau avec la hauteur de son identifiant ;
// et un seul ensemble avec les effets de chapeau, qui repart en entier quand
// l'un des siens y entre.

#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/formats/gnd.h"
#include "ro/formats/rsw.h"
#include "ro/render/camera.h"
#include "ro/render/effect_catalog.h"
#include "ro/render/effect_renderer.h"
#include "ro/render/hat_effect_table.h"
#include "ro/render/lightmap_atlas.h"
#include "ro/render/map_scene.h"
#include "ro/render/scene_light.h"
#include "ro/sim/actor.h"
#include "ro/sim/strike_log.h"
#include "ro/sim/walk_path.h"
#include "ro/sim/world.h"
#include "ro/vfs/vfs.h"

#include "effects/effect_layers.h"
#include "effects/effect_node_view.h"
#include "effects/effect_view.h"
#include "support/effect_builder.h"
#include "support/grf_builder.h"
#include "support/map_builder.h"
#include "support/temp_directory.h"
#include "world/map_stage.h"

using ro::test_support::BuildGnd;
using ro::test_support::BuildGrf;
using ro::test_support::BuildRsw;
using ro::test_support::Bytes;
using ro::test_support::GndBuildOptions;
using ro::test_support::GrfFileSpec;
using ro::test_support::RswBuildOptions;
using ro::test_support::TempDirectory;

namespace {

constexpr std::uint32_t kBearerId = 150'404;
constexpr std::uint32_t kWearMs = 10'000;
constexpr std::uint32_t kTickMs = static_cast<std::uint32_t>(ro::render::kEffectTickMs);

constexpr ro::sim::StatusEffectId kMoonStarState = 718;
constexpr ro::sim::StatusEffectId kStrangeLightsState = 719;
constexpr ro::sim::StatusEffectId kFlowerSmokeState = 822;
constexpr ro::sim::HatEffectId kCosmicRank = 222;

constexpr std::string_view kHatTable = R"(
version: 1
hat_effects:
  222: {name: 'HAT_EF_Cosmic_Connection', file: 'cosmic.str', offset: -11}
)";
constexpr std::string_view kCosmicPath = "data\\texture\\effect\\cosmic.str";
constexpr std::string_view kMoonStarPath = "data\\texture\\effect\\moonstar.str";
constexpr std::string_view kStrangeLightsPath = "data\\texture\\effect\\strangelights.str";
constexpr std::string_view kFlowerSmokePath =
    "data\\texture\\effect\\efst_flowersmoke\\flowersmoke.str";
constexpr std::int32_t kLastFrame = 30;

// LA HAUTEUR DE L'ANCRE, en unités du monde, pour un adulte à pied : la base de
// dix-huit, la hauteur de l'identifiant, moins sept.
constexpr float kMoonStarRiseUnits = 11.0F;
constexpr float kFlowerSmokeRiseUnits = 3.0F;
constexpr float kStrangeLightsRiseUnits = 16.0F;
constexpr float kStrangeLightsRightUnits = 5.0F;
constexpr float kAnchorToleranceUnits = 0.001F;

moonclient::MapStage FlatStage() {
  auto gnd = ro::formats::GndMap::Parse(BuildGnd(GndBuildOptions{}));
  REQUIRE(gnd.has_value());
  auto rsw = ro::formats::RswScene::Parse(BuildRsw(RswBuildOptions{}));
  REQUIRE(rsw.has_value());
  ro::render::LightmapAtlas atlas = ro::render::BuildLightmapAtlas(*gnd);
  const ro::render::SceneLight light = ro::render::MakeSceneLight(rsw->light());
  return moonclient::MapStage{.name = "plate",
                              .scene = ro::render::MapScene{
                                  .gnd = std::move(*gnd),
                                  .rsw = std::move(*rsw),
                                  .atlas = std::move(atlas),
                                  .light = light,
                              }};
}

ro::vfs::Vfs CostumeClient(const TempDirectory& client) {
  const std::vector<std::uint8_t> str = ro::test_support::BuildStr({.last_frame = kLastFrame});
  std::vector<GrfFileSpec> files = {
      {std::string(ro::render::kHatEffectTablePath), Bytes(kHatTable)},
      {std::string(kCosmicPath), str},
      {std::string(kMoonStarPath), str},
      {std::string(kStrangeLightsPath), str},
      {std::string(kFlowerSmokePath), str},
  };
  client.WriteFile("costumes.grf", BuildGrf(files));
  auto mounted = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"costumes.grf"}});
  REQUIRE(mounted.has_value());
  return std::move(*mounted);
}

struct Bench {
  TempDirectory client;
  ro::vfs::Vfs vfs = CostumeClient(client);
  ro::render::EffectCatalog catalog{vfs};
  moonclient::EffectNodesInPlay nodes{vfs};
  moonclient::EffectsInPlay effects{catalog, nodes, vfs};
  ro::sim::World world;
  moonclient::MapStage stage = FlatStage();
  ro::sim::WalkPlanner planner{moonclient::PlannedMapOf(stage)};

  Bench() {
    ro::sim::Actor bearer;
    bearer.id = kBearerId;
    bearer.kind = ro::sim::ActorKind::kPlayer;
    world.Spawn(bearer);
    effects.SeeScene(ro::render::Camera{}, {});
  }

  void State(ro::sim::StatusEffectId state, bool on, std::uint32_t now_ms) {
    REQUIRE(world.SetStatusEffect(kBearerId, state, on));
    effects.NoticeHatEffects(world, stage, planner, now_ms);
  }

  void Hat(ro::sim::HatEffectId rank, bool on, std::uint32_t now_ms) {
    REQUIRE(world.SetHatEffect(kBearerId, rank, on));
    effects.NoticeHatEffects(world, stage, planner, now_ms);
  }

  [[nodiscard]] std::span<const ro::render::DrawnEffect> Drawn(std::uint32_t now_ms) {
    return effects.Drawn(now_ms, stage, world, planner);
  }

  [[nodiscard]] glm::vec3 Feet() const {
    const ro::sim::Actor* bearer = world.Find(kBearerId);
    const std::array<float, 3> feet = moonclient::GroundPositionAt(
        stage, static_cast<float>(bearer->position.x), static_cast<float>(bearer->position.y));
    return {feet[0], feet[1], feet[2]};
  }

  // L'image que peint ce fichier, ou moins un s'il ne peint pas.
  [[nodiscard]] std::int32_t FrameOf(std::span<const ro::render::DrawnEffect> drawn,
                                     std::string_view path) {
    const ro::render::LoadedEffect* wanted = catalog.Load(std::string(path));
    for (const ro::render::DrawnEffect& effect : drawn) {
      if (effect.effect == wanted) {
        return effect.frame;
      }
    }
    return -1;
  }
};

}  // namespace

TEST_CASE("État de costume : son .str suit son porteur tant que l'état tient", "[stacked]") {
  Bench bench;
  bench.State(kMoonStarState, true, kWearMs);
  std::span<const ro::render::DrawnEffect> drawn = bench.Drawn(kWearMs);
  REQUIRE(drawn.size() == 1);
  // L'ancre d'un chapeau, sans fiche : onze unités au-dessus des pieds.
  CHECK(glm::distance(drawn.front().ground_position, bench.Feet()) ==
        Catch::Approx(kMoonStarRiseUnits).margin(kAnchorToleranceUnits));
  CHECK(drawn.front().lift_pixels == 0.0F);
  // Il dure au-delà de son fichier : rejoué à chaque fin.
  constexpr std::uint32_t kPastFileMs = kWearMs + (kLastFrame + 5) * kTickMs;
  bench.effects.NoticeHatEffects(bench.world, bench.stage, bench.planner, kPastFileMs);
  CHECK(bench.FrameOf(bench.Drawn(kPastFileMs), kMoonStarPath) >= 0);
  // L'état levé l'éteint à l'instant.
  bench.State(kMoonStarState, false, kPastFileMs + kTickMs);
  CHECK(bench.Drawn(kPastFileMs + kTickMs).empty());
}

TEST_CASE("État de costume : la hauteur et le décalage propres à l'identifiant", "[stacked]") {
  Bench smoke;
  smoke.State(kFlowerSmokeState, true, kWearMs);
  std::span<const ro::render::DrawnEffect> drawn = smoke.Drawn(kWearMs);
  REQUIRE(drawn.size() == 1);
  CHECK(glm::distance(drawn.front().ground_position, smoke.Feet()) ==
        Catch::Approx(kFlowerSmokeRiseUnits).margin(kAnchorToleranceUnits));

  Bench lights;
  lights.State(kStrangeLightsState, true, kWearMs);
  drawn = lights.Drawn(kWearMs);
  REQUIRE(drawn.size() == 1);
  CHECK(glm::distance(drawn.front().ground_position, lights.Feet()) ==
        Catch::Approx(std::hypot(kStrangeLightsRiseUnits, kStrangeLightsRightUnits))
            .margin(kAnchorToleranceUnits));
}

TEST_CASE("État de costume : un seul ensemble avec les chapeaux, qui repart à chaque entrée",
          "[stacked]") {
  constexpr std::uint32_t kTicksBeforeState = 10;
  constexpr std::uint32_t kTicksBeforeRedite = 3;
  constexpr std::uint32_t kTicksBeforeLift = 4;
  Bench bench;
  bench.Hat(kCosmicRank, true, kWearMs);
  const std::uint32_t state_ms = kWearMs + kTicksBeforeState * kTickMs;
  CHECK(bench.FrameOf(bench.Drawn(state_ms), kCosmicPath) ==
        static_cast<std::int32_t>(kTicksBeforeState));
  // L'état entre : le chapeau repart avec lui, de sa première image.
  bench.State(kMoonStarState, true, state_ms);
  std::span<const ro::render::DrawnEffect> drawn = bench.Drawn(state_ms);
  CHECK(bench.FrameOf(drawn, kCosmicPath) == 0);
  CHECK(bench.FrameOf(drawn, kMoonStarPath) == 0);
  // Redit alors qu'il tenait : tout repart encore.
  const std::uint32_t redite_ms = state_ms + kTicksBeforeRedite * kTickMs;
  bench.State(kMoonStarState, true, redite_ms);
  drawn = bench.Drawn(redite_ms);
  CHECK(bench.FrameOf(drawn, kCosmicPath) == 0);
  CHECK(bench.FrameOf(drawn, kMoonStarPath) == 0);
  // Levé : il s'éteint seul, et le chapeau poursuit.
  const std::uint32_t lift_ms = redite_ms + kTicksBeforeLift * kTickMs;
  bench.State(kMoonStarState, false, lift_ms);
  drawn = bench.Drawn(lift_ms);
  CHECK(bench.FrameOf(drawn, kMoonStarPath) == -1);
  CHECK(bench.FrameOf(drawn, kCosmicPath) == static_cast<std::int32_t>(kTicksBeforeLift));
  // Un chapeau qui entre fait repartir l'état, comme l'état faisait repartir le chapeau.
  bench.State(kMoonStarState, true, lift_ms);
  const std::uint32_t second_hat_ms = lift_ms + kTicksBeforeLift * kTickMs;
  bench.Hat(kCosmicRank, true, second_hat_ms);
  CHECK(bench.FrameOf(bench.Drawn(second_hat_ms), kMoonStarPath) == 0);
}

TEST_CASE("Monde : un effet de chapeau entre au journal des états", "[stacked]") {
  ro::sim::World world;
  ro::sim::Actor bearer;
  bearer.id = kBearerId;
  world.Spawn(bearer);
  ro::sim::StateArrivalCursor cursor;
  static_cast<void>(cursor.Take(world.state_arrivals()));
  REQUIRE(world.SetHatEffect(kBearerId, kCosmicRank, true));
  REQUIRE(world.SetHatEffect(kBearerId, kCosmicRank, true));
  const std::span<const ro::sim::StateArrival> arrivals = cursor.Take(world.state_arrivals());
  REQUIRE(arrivals.size() == 2);
  CHECK(arrivals.front().state == ro::sim::kStatusHeadEquipmentEffect);
  CHECK(arrivals.front().actor_id == kBearerId);
  CHECK(arrivals.front().active);
}
