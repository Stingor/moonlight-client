// LES SORTS QUI ÉCLAIRENT PAR LEURS NŒUDS : la colonne de Fire Pillar, que le
// mot de rendu de son nœud peint au mélange ordinaire, et les boules de feu de
// Sight, qui sont des sprites et tournent autour du lanceur.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/camera.h"
#include "ro/render/effect_frame.h"
#include "ro/render/effect_lights.h"
#include "ro/render/effect_node_pattern_table.h"
#include "ro/vfs/vfs.h"

#include "effects/effect_node_view.h"
#include "support/client_vfs.h"
#include "support/grf_builder.h"
#include "support/image_builder.h"
#include "support/sprite_builder.h"
#include "support/temp_directory.h"

using ro::test_support::ActActionSpec;
using ro::test_support::ActBuildOptions;
using ro::test_support::ActFrameSpec;
using ro::test_support::ActLayerSpec;
using ro::test_support::BuildAct;
using ro::test_support::BuildGrf;
using ro::test_support::BuildSpr;
using ro::test_support::BuildTga;
using ro::test_support::Cp949;
using ro::test_support::GrfFileSpec;
using ro::test_support::SprBuildOptions;
using ro::test_support::SprIndexedFrameSpec;
using ro::test_support::SpriteColor;
using ro::test_support::TempDirectory;
using ro::test_support::TgaPixel;

namespace {

constexpr std::uint32_t kFirePillarWaiting = 138;
constexpr std::uint32_t kSight = 22;
constexpr std::uint32_t kBearerId = 150'402;
constexpr std::uint32_t kFirstFrameMs = 100;
constexpr std::int32_t kTexturePixels = 4;
constexpr std::int32_t kSpritePixels = 16;
// Assez de tics pour que les nœuds aient pris leur alpha et leur place.
constexpr std::int32_t kTicks = 12;
// Plus loin que cela de l'axe du lanceur, une lumière n'est plus « sur lui ».
constexpr float kOffAxisWorld = 1.0F;

// Un `.act` de soixante-quatre actions d'une image : un nœud tire son action.
std::vector<std::uint8_t> ManyActionsAct() {
  ActBuildOptions options;
  constexpr std::size_t kActions = 64;
  for (std::size_t action = 0; action < kActions; ++action) {
    options.actions.push_back(ActActionSpec{{ActFrameSpec{{ActLayerSpec{}}, {}, -1}}});
    options.speeds.push_back(1.0F);
  }
  return BuildAct(options);
}

// Une image pleine, d'un orangé de flamme.
std::vector<std::uint8_t> FlameSpr() {
  SprBuildOptions options;
  options.indexed.push_back(SprIndexedFrameSpec{
      kSpritePixels, kSpritePixels,
      std::vector<std::uint8_t>(static_cast<std::size_t>(kSpritePixels * kSpritePixels), 1)});
  options.palette = {SpriteColor{}, SpriteColor{.red = 255, .green = 170, .blue = 70}};
  return BuildSpr(options);
}

[[nodiscard]] float OffAxis(glm::vec3 position) {
  return glm::length(glm::vec2(position.x, position.z));
}

}  // namespace

TEST_CASE("la colonne de Fire Pillar éclaire, quoique peinte au mélange ordinaire",
          "[effect_spell_lights]") {
  const std::vector<TgaPixel> texture(static_cast<std::size_t>(kTexturePixels * kTexturePixels),
                                      TgaPixel{.red = 255, .green = 230, .blue = 230});
  std::vector<GrfFileSpec> files;
  for (const ro::render::EffectNodePattern& pattern :
       ro::render::EffectNodePatternsFor(kFirePillarWaiting)) {
    for (const std::string_view name : ro::render::EffectNodePatternTextures(pattern)) {
      files.push_back(GrfFileSpec{Cp949(name), BuildTga(kTexturePixels, kTexturePixels, texture)});
    }
  }
  REQUIRE_FALSE(files.empty());
  const TempDirectory client;
  client.WriteFile("effets.grf", BuildGrf(files));
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"effets.grf"}});
  REQUIRE(vfs.has_value());
  moonclient::EffectNodesInPlay nodes(*vfs);
  REQUIRE(nodes.PlayProcedural(kFirePillarWaiting, glm::vec3(0.0F), std::nullopt, 0.0F, 0));
  const ro::render::Camera camera;
  for (std::int32_t tick = 0; tick <= kTicks; ++tick) {
    static_cast<void>(nodes.Drawn(
        kFirstFrameMs + static_cast<std::uint32_t>(tick * ro::render::kEffectTickMs), camera));
  }
  REQUIRE_FALSE(nodes.WorldQuads().empty());
  // Le seau du nœud impose bien le mélange ordinaire : c'est ce qu'il faut
  // savoir franchir.
  for (const ro::render::DrawnWorldQuads& lot : nodes.WorldQuads()) {
    REQUIRE(lot.render_word.has_value());
    CHECK(*lot.render_word == ro::render::kEffectRenderWordOfConstructor);
  }
  ro::render::TextureGlowCache glows;
  std::vector<ro::render::PointLight> lights;
  ro::render::EffectLightsOf({}, nodes.WorldQuads(), ro::render::MakeBillboardBasis(camera), glows,
                             lights);
  REQUIRE_FALSE(lights.empty());
  for (const ro::render::PointLight& light : lights) {
    CHECK(light.world_position.y > 0.0F);
    CHECK(light.color.r > 0.0F);
  }
}

TEST_CASE("les boules de feu de Sight éclairent d'où elles tournent, pas du lanceur",
          "[effect_spell_lights]") {
  std::vector<GrfFileSpec> files;
  for (const ro::render::EffectNodePattern& pattern : ro::render::EffectNodePatternsFor(kSight)) {
    for (const std::string_view name : ro::render::EffectNodePatternTextures(pattern)) {
      const std::string base(name);
      files.push_back(GrfFileSpec{Cp949(base + ".spr"), FlameSpr()});
      files.push_back(GrfFileSpec{Cp949(base + ".act"), ManyActionsAct()});
    }
  }
  REQUIRE_FALSE(files.empty());
  const TempDirectory client;
  client.WriteFile("effets.grf", BuildGrf(files));
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"effets.grf"}});
  REQUIRE(vfs.has_value());
  moonclient::EffectNodesInPlay nodes(*vfs);
  REQUIRE(nodes.PlayProcedural(kSight, glm::vec3(0.0F), std::nullopt, 0.0F, kBearerId));
  const ro::render::Camera camera;
  for (std::int32_t tick = 0; tick <= kTicks; ++tick) {
    static_cast<void>(nodes.Drawn(
        kFirstFrameMs + static_cast<std::uint32_t>(tick * ro::render::kEffectTickMs), camera));
  }
  std::vector<ro::render::DrawnActor> sprites;
  for (const moonclient::EffectNodesInPlay::SpriteNodeBatch& lot : nodes.SpriteBatches()) {
    sprites.insert(sprites.end(), lot.actors.begin(), lot.actors.end());
  }
  REQUIRE_FALSE(sprites.empty());
  ro::render::SpriteGlowCache glows;
  std::vector<ro::render::PointLight> lights;
  ro::render::EffectSpriteLightsOf(sprites, ro::render::MakeBillboardBasis(camera), glows, lights);
  REQUIRE_FALSE(lights.empty());
  // Une image se décode une fois, quel que soit le nombre de ses sprites.
  CHECK(glows.size() < sprites.size() + 1);
  for (const ro::render::PointLight& light : lights) {
    CHECK(OffAxis(light.world_position) > kOffAxisWorld);
    CHECK(light.color.r > light.color.b);
  }
}
