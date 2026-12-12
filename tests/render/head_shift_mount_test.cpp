// LE DÉPLACEMENT DE LA TÊTE SOUS LA MONTURE DU SHOP : il se mesure depuis la
// place de repos sur le corps à pied du métier EN SELLE. Une Star Gladiator en
// lévitation qui monte la monture du shop descend à la Star Gladiator, et non à
// son corps de lévitation.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_catalog.h"
#include "ro/render/sprite_frame.h"
#include "ro/vfs/vfs.h"

#include "support/actor_client.h"
#include "support/grf_builder.h"
#include "support/sprite_builder.h"
#include "support/temp_directory.h"

using ro::render::ActorLook;
using ro::render::kDirectionCount;
using ro::test_support::ActActionSpec;
using ro::test_support::ActAnchorSpec;
using ro::test_support::ActBuildOptions;
using ro::test_support::ActFrameSpec;
using ro::test_support::ActLayerSpec;
using ro::test_support::TempDirectory;

namespace {

constexpr std::uint32_t kStarGladiatorUnion = 4048;
// Les ancres : le corps monté, la Star Gladiator à pied, son corps de
// lévitation, et la tête.
constexpr ActAnchorSpec kMountedAnchor{.x = 0, .y = -10};
constexpr ActAnchorSpec kFootAnchor{.x = 0, .y = -30};
constexpr ActAnchorSpec kUnionAnchor{.x = 0, .y = -50};
constexpr ActAnchorSpec kHeadAnchor{.x = 2, .y = 3};
// Une tête dessine son second calque : il en faut deux.
constexpr std::size_t kHeadLayers = 2;

std::vector<std::uint8_t> AnimationBytes(ActAnchorSpec anchor, std::size_t layers) {
  ActFrameSpec frame;
  frame.layers.assign(layers, ActLayerSpec{.frame_index = 0});
  frame.anchors = {anchor};
  ActActionSpec action;
  action.frames = {frame};
  ActBuildOptions options;
  options.actions.assign(kDirectionCount, action);
  options.speeds.assign(kDirectionCount, ro::test_support::kFrameSpeed);
  return ro::test_support::BuildAct(options);
}

void MakeUnionClient(const TempDirectory& client) {
  ro::test_support::MakeClient(client);
  const std::array<std::pair<std::string_view, ActAnchorSpec>, 3> bodies = {{
      {"data\\sprite\\인간족\\몸통\\남\\권성포링_남", kMountedAnchor},
      {"data\\sprite\\인간족\\몸통\\남\\권성_남", kFootAnchor},
      {"data\\sprite\\인간족\\몸통\\남\\권성융합_남", kUnionAnchor},
  }};
  std::vector<ro::test_support::GrfFileSpec> files;
  for (const auto& [base, anchor] : bodies) {
    files.push_back(
        ro::test_support::Entry(std::string(base) + ".spr", ro::test_support::SpriteBytes()));
    files.push_back(ro::test_support::Entry(std::string(base) + ".act", AnimationBytes(anchor, 1)));
  }
  const std::string head = "data\\sprite\\인간족\\머리통\\남\\2_남";
  files.push_back(ro::test_support::Entry(head + ".spr", ro::test_support::SpriteBytes()));
  files.push_back(ro::test_support::Entry(head + ".act", AnimationBytes(kHeadAnchor, kHeadLayers)));
  client.WriteFile("sprites.grf", ro::test_support::BuildGrf(files));
}

std::optional<glm::vec2> UnionHeadShift(bool cash_mount) {
  TempDirectory client;
  MakeUnionClient(client);
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"sprites.grf"}});
  REQUIRE(vfs.has_value());
  auto catalog = ro::render::LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  ro::render::ActorWardrobe wardrobe(*vfs, std::move(*catalog));
  ActorLook look = ro::test_support::Novice();
  look.job = kStarGladiatorUnion;
  look.cash_mount = cash_mount;
  ro::render::ActorOutfit* outfit = wardrobe.OutfitFor(look);
  REQUIRE(outfit != nullptr);
  CHECK(wardrobe.missing().empty());
  const ro::render::ComposedActor& composed = outfit->Composed(ro::render::kAnimationIdle, 0, 0.0F);
  return wardrobe.HeadShift(*outfit, look, composed);
}

}  // namespace

TEST_CASE(
    "Tête : sous la monture du shop, le repos se prend sur le corps à pied du métier en selle",
    "[render][head_shift]") {
  const std::optional<glm::vec2> shift = UnionHeadShift(true);
  REQUIRE(shift.has_value());
  CHECK(*shift == glm::vec2(kMountedAnchor.x - kFootAnchor.x, kMountedAnchor.y - kFootAnchor.y));
}

TEST_CASE("Tête : en lévitation sans monture, la tête est à sa place de repos",
          "[render][head_shift]") {
  const std::optional<glm::vec2> shift = UnionHeadShift(false);
  REQUIRE(shift.has_value());
  CHECK(*shift == glm::vec2(0.0F, 0.0F));
}
