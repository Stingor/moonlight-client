// LA FLAMME D'UNE TORCHE DE CARTE, effet 47.
//
// Son nœud vit comme celui d'un sprite — son échelle vient de l'objet du RSW,
// sa hauteur du patron — mais il se dessine en flamme calculée : il ne lit
// aucun fichier, et ne rend ni image ni quad.

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/camera.h"
#include "ro/render/effect_node.h"
#include "ro/render/effect_node_pattern_table.h"
#include "ro/render/effect_track.h"
#include "ro/render/flame.h"
#include "ro/vfs/encoding.h"
#include "ro/vfs/vfs.h"

#include "effects/effect_node_view.h"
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
using ro::test_support::GrfFileSpec;
using ro::test_support::SprBuildOptions;
using ro::test_support::SprIndexedFrameSpec;
using ro::test_support::SpriteColor;
using ro::test_support::TempDirectory;
using ro::test_support::TgaPixel;

namespace {

constexpr std::uint32_t kTorchEffect = ro::render::kTorchEffect;
// L'échelle que portent les torches d'in_sphinx1, lue sur leur objet du RSW.
constexpr float kSphinxScale = 0.6F;
// L'instant du premier battement, et le pas d'un tic.
constexpr std::uint32_t kStartMs = 1000;
constexpr std::uint32_t kTickMs = 16;

// UNE INSTALLATION SANS AUCUN FICHIER : la torche n'en lit pas.
ro::vfs::Vfs MountBare(const TempDirectory& client) {
  client.WriteFile("vide.grf", BuildGrf({}));
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"vide.grf"}});
  REQUIRE(vfs.has_value());
  return std::move(*vfs);
}

// L'échelle du seul nœud semé.
float SownScale(float instance_scale) {
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  REQUIRE(nodes.PlayProcedural(kTorchEffect, glm::vec3(0.0F, 0.0F, 0.0F), std::nullopt, 0.0F, 0, 1,
                               0, 0, instance_scale));
  REQUIRE(nodes.living_nodes().size() == 1);
  return nodes.living_nodes().front().node.sprite_scale;
}

const ro::render::EffectNodePattern& PatternOf(std::uint32_t effect_id) {
  const std::span<const ro::render::EffectNodePattern> patterns =
      ro::render::EffectNodePatternsFor(effect_id);
  REQUIRE(patterns.size() == 1);
  return patterns.front();
}

const ro::render::EffectNodePattern& TorchPattern() { return PatternOf(kTorchEffect); }

// Fait battre la troupe de `ticks` tics à partir de `from_ms`, et rend
// l'instant atteint.
std::uint32_t Beat(moonclient::EffectNodesInPlay& nodes, std::uint32_t from_ms, int ticks) {
  const ro::render::Camera camera;
  std::uint32_t now_ms = from_ms;
  for (int tick = 0; tick < ticks; ++tick) {
    now_ms += kTickMs;
    static_cast<void>(nodes.Drawn(now_ms, camera));
  }
  return now_ms;
}

}  // namespace

TEST_CASE("la torche d'une carte prend l'échelle de son objet du RSW", "[effect_torch]") {
  // 🔴 ELLE REMPLACE CELLE DU PATRON, elle ne la multiplie pas : le cas ÉCRIT le
  // paramètre dans le champ du nœud. À 0,6 comme sur les torches d'in_sphinx1,
  // une flamme composée à un serait deux tiers trop grande.
  CHECK(SownScale(kSphinxScale) == Catch::Approx(kSphinxScale));
}

TEST_CASE("une torche sans semeur garde l'échelle du patron", "[effect_torch]") {
  // Un paramètre nul ou négatif vaut « aucun » : le client pose alors un, et
  // c'est ce que le patron porte. C'est le cas de tout lancement qui ne vient
  // pas d'une carte.
  CHECK(SownScale(0.0F) == Catch::Approx(TorchPattern().sprite_scale));
  CHECK(TorchPattern().sprite_scale == Catch::Approx(1.0F));
}

TEST_CASE("la torche se sème sans lire aucun fichier", "[effect_torch]") {
  // 🔴 SA FLAMME SE CALCULE : une installation qui n'a pas le sprite que le
  // patron nomme garde ses torches allumées.
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  REQUIRE(nodes.PlayProcedural(kTorchEffect, glm::vec3(0.0F, 0.0F, 0.0F), std::nullopt, 0.0F, 0, 1,
                               0, 0, kSphinxScale));
  REQUIRE(nodes.living_nodes().size() == 1);
  CHECK(nodes.living_nodes().front().resource_paths.empty());
  CHECK(nodes.living_nodes().front().shape == ro::render::PooledNodeShape::kSprite);
}

TEST_CASE("le nœud d'une torche se dessine en flamme, sans image ni quad", "[effect_torch]") {
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  const glm::vec3 place{40.0F, 12.0F, -8.0F};
  REQUIRE(nodes.PlayProcedural(kTorchEffect, place, std::nullopt, 0.0F, 0, 1, 0, 0, kSphinxScale));
  const ro::render::Camera camera;
  static_cast<void>(nodes.Drawn(kStartMs, camera));
  static_cast<void>(Beat(nodes, kStartMs, 2));

  CHECK(nodes.SpriteBatches().empty());
  CHECK(nodes.WorldQuads().empty());
  const std::span<const ro::render::DrawnFlame> flames = nodes.flames().drawn();
  REQUIRE(flames.size() == 1);
  CHECK(flames[0].scale == Catch::Approx(kSphinxScale));
  // Au point même de son nœud, que le patron dresse au-dessus de l'effet.
  CHECK(flames[0].anchor == nodes.living_nodes().front().ground_position);
  CHECK(flames[0].anchor.y > place.y);
  // Elle prend : ni éteinte, ni déjà pleine au bout de deux tics.
  CHECK(flames[0].strength > 0.0F);
  CHECK(flames[0].strength < 1.0F);

  // Une demi-seconde plus tard, elle brûle à plein.
  static_cast<void>(Beat(nodes, kStartMs + 2 * kTickMs, 30));
  REQUIRE(nodes.flames().drawn().size() == 1);
  CHECK(nodes.flames().drawn()[0].strength == 1.0F);
}

TEST_CASE("une torche prend le réglage que l'éditeur pose à sa place", "[effect_torch]") {
  // Le réglage se pose AU SOL : le nœud se dresse au-dessus de son objet.
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  const glm::vec3 tuned_place{40.0F, 12.0F, -8.0F};
  const glm::vec3 plain_place{90.0F, 12.0F, -8.0F};
  const ro::mapedit::FlameLook blue{.hue_degrees = -160.0F, .embers = 0.0F};
  nodes.flames().SetLooks({ro::render::PlacedFlameLook{.position = tuned_place, .look = blue}});
  REQUIRE(nodes.PlayProcedural(kTorchEffect, tuned_place, std::nullopt, 0.0F, 0, 1, 0, 0,
                               kSphinxScale));
  REQUIRE(nodes.PlayProcedural(kTorchEffect, plain_place, std::nullopt, 0.0F, 0, 1, 0, 0,
                               kSphinxScale));
  const ro::render::Camera camera;
  static_cast<void>(nodes.Drawn(kStartMs, camera));
  static_cast<void>(Beat(nodes, kStartMs, 2));

  const std::span<const ro::render::DrawnFlame> flames = nodes.flames().drawn();
  REQUIRE(flames.size() == 2);
  const auto at = [&flames](float world_x) {
    return std::ranges::find_if(
        flames, [world_x](const ro::render::DrawnFlame& f) { return f.anchor.x == world_x; });
  };
  REQUIRE(at(tuned_place.x) != flames.end());
  REQUIRE(at(plain_place.x) != flames.end());
  CHECK(at(tuned_place.x)->look == blue);
  CHECK(at(plain_place.x)->look == ro::mapedit::FlameLook{});
}

TEST_CASE("deux semis d'une même torche ne font qu'une flamme", "[effect_torch]") {
  // 🔴 LE SEMEUR D'UNE CARTE RELANCE L'EFFET AVANT QUE LE NŒUD PRÉCÉDENT NE
  // MEURE — tous les 125 pas pour une vie de 250 tics. Les deux nœuds vivent
  // ensemble, au même point, et il n'y a qu'une torche.
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  const glm::vec3 place{0.0F, 0.0F, 0.0F};
  REQUIRE(nodes.PlayProcedural(kTorchEffect, place, std::nullopt, 0.0F, 0, 1, 0, 0, kSphinxScale));
  const ro::render::Camera camera;
  static_cast<void>(nodes.Drawn(kStartMs, camera));
  const std::uint32_t later_ms = Beat(nodes, kStartMs, 125);
  REQUIRE(nodes.PlayProcedural(kTorchEffect, place, std::nullopt, 0.0F, 0, 1, 0, 0, kSphinxScale));
  static_cast<void>(Beat(nodes, later_ms, 2));

  REQUIRE(nodes.living_nodes().size() == 2);
  REQUIRE(nodes.flames().drawn().size() == 1);
  // Et le second semis ne la rallume pas : elle n'a pas cillé.
  CHECK(nodes.flames().drawn()[0].strength == 1.0F);
}

TEST_CASE("la troupe oubliée éteint ses flammes sur-le-champ", "[effect_torch]") {
  // Un changement de carte ne laisse pas une flamme mourir dans la suivante.
  const TempDirectory client;
  ro::vfs::Vfs vfs = MountBare(client);
  moonclient::EffectNodesInPlay nodes(vfs);
  REQUIRE(nodes.PlayProcedural(kTorchEffect, glm::vec3(0.0F, 0.0F, 0.0F), std::nullopt, 0.0F, 0, 1,
                               0, 0, kSphinxScale));
  const ro::render::Camera camera;
  static_cast<void>(nodes.Drawn(kStartMs, camera));
  static_cast<void>(Beat(nodes, kStartMs, 30));
  REQUIRE(nodes.flames().drawn().size() == 1);

  nodes.Forget();
  CHECK(nodes.flames().drawn().empty());
  static_cast<void>(nodes.Drawn(kStartMs + 1000, camera));
  CHECK(nodes.flames().drawn().empty());
}

TEST_CASE("la flamme couronne son applique au lieu d'en toucher le pied", "[effect_torch]") {
  // Le cas ne pose aucun mouvement, seulement une hauteur : dix unités au-dessus
  // du point de l'effet.
  CHECK(TorchPattern().launch_drop == Catch::Approx(-10.0F));
}

TEST_CASE("une seule figure de la table tire son échelle du RSW", "[effect_torch]") {
  // 🔴 CE N'EST PAS UNE LOI GÉNÉRALE : chaque cas lit ce qu'il veut des quatre
  // paramètres. Une seconde figure marquée voudrait dire qu'on l'a déduite au
  // lieu de la lire.
  const std::span<const ro::render::EffectNodePattern> all = ro::render::EffectNodePatternTable();
  const auto count = std::ranges::count_if(all, [](const ro::render::EffectNodePattern& pattern) {
    return pattern.sprite_scale_from_instance;
  });
  CHECK(count == 1);
  CHECK(std::ranges::all_of(all, [](const ro::render::EffectNodePattern& pattern) {
    return !pattern.sprite_scale_from_instance || pattern.effect_id == kTorchEffect;
  }));
}

TEST_CASE("la guirlande de Lutie prend sa cadence dans le second paramètre, un tic au moins",
          "[effect_torch]") {
  // Le cas écrit le second paramètre tronqué dans la cadence d'image, ramené à
  // un s'il est plus petit : 3,7 donne trois tics par image, 0,6 en donne un.
  constexpr std::uint32_t kGarlandEffect = 165;
  constexpr std::int32_t kBulbPixels = 8;
  const ro::render::EffectNodePattern& pattern = PatternOf(kGarlandEffect);
  REQUIRE(pattern.sprite_frame_hold_from_instance);
  const std::span<const std::string_view> couple = ro::render::EffectNodePatternTextures(pattern);
  REQUIRE(couple.size() == 1);

  const auto cadence = [&couple](float second) {
    const TempDirectory client;
    const auto cp949 = [](std::string_view utf8) {
      auto converted = ro::vfs::Utf8ToCp949(utf8);
      REQUIRE(converted.has_value());
      return *converted;
    };
    SprBuildOptions sprite;
    sprite.indexed.push_back(SprIndexedFrameSpec{
        kBulbPixels, kBulbPixels,
        std::vector<std::uint8_t>(static_cast<std::size_t>(kBulbPixels * kBulbPixels), 1)});
    sprite.palette = {SpriteColor{}, SpriteColor{.red = 255, .green = 180, .blue = 0}};
    ActBuildOptions act;
    act.actions.push_back(ActActionSpec{{ActFrameSpec{{ActLayerSpec{}}, {}, -1}}});
    act.speeds = {1.0F};
    client.WriteFile(
        "guirlande.grf",
        BuildGrf({GrfFileSpec{cp949(std::string(couple.front()) + ".spr"), BuildSpr(sprite)},
                  GrfFileSpec{cp949(std::string(couple.front()) + ".act"), BuildAct(act)}}));
    auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"guirlande.grf"}});
    REQUIRE(vfs.has_value());
    moonclient::EffectNodesInPlay nodes(*vfs);
    REQUIRE(nodes.PlayProcedural(kGarlandEffect, glm::vec3(0.0F, 0.0F, 0.0F), std::nullopt, 0.0F, 0,
                                 1, 0, 0, kSphinxScale, 0, second));
    REQUIRE_FALSE(nodes.living_nodes().empty());
    return nodes.living_nodes().front().node.frame_hold_ticks;
  };
  CHECK(cadence(3.7F) == 3);
  CHECK(cadence(0.6F) == 1);
  CHECK(cadence(0.0F) == 1);
}

TEST_CASE("l'eau d'une carte prend son cap dans le second paramètre de son objet",
          "[effect_torch]") {
  // 🔴 LES DEUX PARAMÈTRES VOYAGENT JUSQU'AU SEMIS : le premier donne le rayon,
  // le second le cap. Sans lui, l'eau de 838 naissait toujours au cap zéro.
  constexpr std::uint32_t kWaterEffect = 838;
  constexpr float kWaterRadius = 33.0F;
  constexpr float kWaterHeading = 135.0F;
  const TempDirectory client;
  const std::vector<TgaPixel> pixels(4, TgaPixel{.red = 40, .green = 90, .blue = 200});
  client.WriteFile(
      "eau.grf",
      BuildGrf({GrfFileSpec{"data\\texture\\effect\\W_c_00.tga", BuildTga(2, 2, pixels)}}));
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"eau.grf"}});
  REQUIRE(vfs.has_value());
  moonclient::EffectNodesInPlay nodes(*vfs);
  REQUIRE(nodes.PlayProcedural(kWaterEffect, glm::vec3(0.0F, 0.0F, 0.0F), std::nullopt, 0.0F, 0, 1,
                               0, 0, kWaterRadius, 0, kWaterHeading));
  REQUIRE(nodes.living_nodes().size() == 1);
  const ro::render::EffectTrack& leader = nodes.living_nodes().front().tracks[0];
  CHECK(leader.azimuth_degrees == static_cast<std::int16_t>(kWaterHeading));
}
