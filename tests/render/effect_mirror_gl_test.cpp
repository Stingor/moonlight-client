// LE REFLET DES EFFETS DANS L'EAU, peint par les vrais nuanceurs : une nappe
// noire, et au-dessus d'elle un quad d'effet plein. Sous l'effet, l'eau prend sa
// couleur ; ailleurs, et sans intensité, elle reste noire.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/image.h"
#include "ro/formats/spr.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/camera.h"
#include "ro/render/effect_mirror.h"
#include "ro/render/effect_node_world.h"
#include "ro/render/effect_renderer.h"
#include "ro/render/effect_texture_touchup.h"
#include "ro/render/flame.h"
#include "ro/render/gl_context.h"
#include "ro/render/offscreen_target.h"
#include "ro/render/shore_foam.h"
#include "ro/render/sprite_billboard.h"
#include "ro/render/sprite_frame.h"
#include "ro/render/sprite_renderer.h"
#include "ro/render/water_depth_map.h"
#include "ro/render/water_plane.h"
#include "ro/render/water_reflection.h"
#include "ro/render/water_renderer.h"

using Catch::Approx;

namespace {

constexpr int kSide = 128;
constexpr int kTextureSide = 4;
constexpr std::size_t kRgbaBytes = 4;
constexpr std::uint8_t kFull = 255;
constexpr float kWaterLevel = -5.0F;
constexpr float kStrength = 1.0F;
constexpr float kMirroredRed = static_cast<float>(kFull - ro::render::kEffectBlackPedestal) *
                               ro::render::water_reflection::kReflectionShare;
// Les facteurs de Direct3D : l'alpha de la source, son inverse, et un.
constexpr std::int32_t kOne = 2;
constexpr std::int32_t kSourceAlpha = 5;
constexpr std::int32_t kInverseSourceAlpha = 6;

ro::formats::Image Plain(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
  ro::formats::Image image;
  image.width = kTextureSide;
  image.height = kTextureSide;
  for (int texel = 0; texel < kTextureSide * kTextureSide; ++texel) {
    image.pixels.insert(image.pixels.end(), {red, green, blue, kFull});
  }
  return image;
}

// Une nappe plate et sans houle, large de part et d'autre de la caméra.
ro::render::WaterPlane FlatWater() {
  constexpr float kHalf = 400.0F;
  const auto vertex = [](float x, float z) {
    return ro::render::WaterVertex{.position = {x, kWaterLevel, z}};
  };
  ro::render::WaterPlane plane;
  plane.vertices = {vertex(-kHalf, -kHalf), vertex(kHalf, -kHalf), vertex(kHalf, kHalf),
                    vertex(-kHalf, -kHalf), vertex(kHalf, kHalf),  vertex(-kHalf, kHalf)};
  ro::render::WaterZoneMesh zone;
  // L'axe vertical du fichier descend.
  zone.settings.level = -kWaterLevel;
  zone.settings.wave_height = 0.0F;
  zone.vertex_count = static_cast<std::uint32_t>(plane.vertices.size());
  plane.zones = {zone};
  return plane;
}

ro::render::Camera DivingCamera() {
  ro::render::Camera camera;
  camera.look_at = glm::vec3(0.0F);
  camera.pitch_degrees = 45.0F;
  return camera;
}

// Un mur vertical de vingt unités de haut, face à la caméra, posé sur l'eau.
ro::render::EffectWorldQuad Wall(float bottom, std::int32_t blend_destination) {
  constexpr float kHalfWidth = 10.0F;
  constexpr float kHeight = 20.0F;
  const glm::vec3 right = ro::render::MakeBillboardBasis(DivingCamera()).right * kHalfWidth;
  const glm::vec3 low(0.0F, bottom, 0.0F);
  const glm::vec3 high(0.0F, bottom + kHeight, 0.0F);
  ro::render::EffectWorldQuad quad;
  quad.corners = {high - right, high + right, low + right, low - right};
  quad.texture_uv = {glm::vec2{0.0F, 0.0F}, glm::vec2{1.0F, 0.0F}, glm::vec2{1.0F, 1.0F},
                     glm::vec2{0.0F, 1.0F}};
  quad.blend_source = kSourceAlpha;
  quad.blend_destination = blend_destination;
  return quad;
}

// Où tombe à l'image un point du monde.
std::size_t PixelOf(const glm::vec3& point) {
  const ro::render::Camera camera = DivingCamera();
  const glm::vec4 clip =
      camera.ProjectionMatrix(1.0F) * camera.ViewMatrix() * glm::vec4(point, 1.0F);
  const glm::vec2 share = glm::vec2(clip.x, -clip.y) / clip.w * 0.5F + 0.5F;
  REQUIRE(share.x > 0.0F);
  REQUIRE(share.x < 1.0F);
  REQUIRE(share.y > 0.0F);
  REQUIRE(share.y < 1.0F);
  const auto column = static_cast<std::size_t>(share.x * static_cast<float>(kSide));
  const auto row = static_cast<std::size_t>(share.y * static_cast<float>(kSide));
  return (row * static_cast<std::size_t>(kSide) + column) * kRgbaBytes;
}

// L'image de la nappe sous `quad`, qui ne s'y peint que reflété.
ro::formats::Image WaterUnder(const ro::render::GlContext& context,
                              const ro::render::EffectWorldQuad& quad, float strength,
                              const ro::formats::Image& water_texture) {
  auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
  REQUIRE(target.has_value());
  target->Bind();
  constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 1.0F};
  context.ClearBoundTarget(kBlack);
  auto water = ro::render::WaterRenderer::Create();
  REQUIRE(water.has_value());
  ro::render::WaterAnimation animation;
  animation.frames = {water_texture};
  REQUIRE(water->Upload(FlatWater(), ro::render::ShoreFoam{}, {animation}).has_value());
  water->set_reflection(strength);
  auto effects = ro::render::EffectRenderer::Create();
  REQUIRE(effects.has_value());

  const ro::formats::Image red = Plain(kFull, 0, 0);
  const std::string path = "essai\\rouge.bmp";
  const std::vector<ro::render::EffectWorldQuad> quads = {quad};
  ro::render::DrawnWorldQuads lot;
  lot.quads = quads;
  lot.texture_path = &path;
  lot.texture = &red;
  const std::array<ro::render::DrawnWorldQuads, 1> lots = {lot};
  const ro::render::Camera camera = DivingCamera();
  water->Draw(camera, 1.0F, 0, ro::render::SceneFog(), glm::vec3(1.0F), {}, [&](float level) {
    CHECK(level == kWaterLevel);
    effects->set_mirror(level);
    effects->DrawWorldQuads(camera, lots, 1.0F);
    effects->set_mirror(std::nullopt);
    return true;
  });
  auto painted = target->ReadPixels();
  REQUIRE(painted.has_value());
  return std::move(*painted);
}

// Le point de l'image retournée du mur, à `height` au-dessus de l'eau.
glm::vec3 Reflected(float height) { return {0.0F, kWaterLevel - height, 0.0F}; }

}  // namespace

TEST_CASE("une lueur au-dessus de l'eau s'y reflète, et l'eau garde le reste",
          "[render][effect_mirror][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image black = Plain(0, 0, 0);
  const ro::formats::Image image = WaterUnder(**context, Wall(kWaterLevel, kOne), kStrength, black);
  // La part du reflet à pleine intensité, sur une texture sans son socle noir.
  CHECK(+image.pixels[PixelOf(Reflected(10.0F))] == Approx(kMirroredRed).margin(4));
  CHECK(+image.pixels[PixelOf(Reflected(10.0F)) + 1] == 0);
  // Au-delà du haut du mur, et à sa place À L'ENDROIT, rien.
  CHECK(+image.pixels[PixelOf(Reflected(26.0F))] == 0);
  CHECK(+image.pixels[PixelOf(glm::vec3(0.0F, kWaterLevel + 10.0F, 0.0F))] == 0);

  const ro::formats::Image dull = WaterUnder(**context, Wall(kWaterLevel, kOne), 0.0F, black);
  CHECK(+dull.pixels[PixelOf(Reflected(10.0F))] == 0);
}

TEST_CASE("la matière reflétée recouvre l'eau, la lueur s'y ajoute",
          "[render][effect_mirror][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image green = Plain(0, kFull, 0);
  const std::size_t at = PixelOf(Reflected(10.0F));
  const ro::formats::Image bare = WaterUnder(**context, Wall(kWaterLevel, kOne), 0.0F, green);
  const ro::formats::Image glow = WaterUnder(**context, Wall(kWaterLevel, kOne), kStrength, green);
  const ro::formats::Image solid =
      WaterUnder(**context, Wall(kWaterLevel, kInverseSourceAlpha), kStrength, green);
  REQUIRE(+bare.pixels[at + 1] > 100);
  CHECK(+glow.pixels[at + 1] == Approx(+bare.pixels[at + 1]).margin(2));
  CHECK(+solid.pixels[at + 1] < bare.pixels[at + 1] / 2);
  CHECK(+solid.pixels[at] == Approx(kMirroredRed).margin(4));
}

TEST_CASE("ce qu'un effet a sous l'eau ne se reflète pas", "[render][effect_mirror][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  // Une pointe enfouie de dix unités sous la nappe : retournée sans coupe, sa
  // base remonterait au-dessus de l'eau.
  const ro::formats::Image image =
      WaterUnder(**context, Wall(kWaterLevel - 10.0F, kOne), kStrength, Plain(0, 0, 0));
  CHECK(+image.pixels[PixelOf(Reflected(5.0F))] > 100);
  CHECK(+image.pixels[PixelOf(Reflected(-5.0F))] == 0);
}

TEST_CASE("un panneau se redresse sans bouger à l'écran, jusqu'aux bords", "[effect_mirror]") {
  const ro::render::Camera camera = DivingCamera();
  const ro::render::BillboardBasis facing = ro::render::MakeBillboardBasis(camera);
  const glm::mat4 view_projection = camera.ProjectionMatrix(1.0F) * camera.ViewMatrix();
  const auto on_screen = [&view_projection](const glm::vec3& point) {
    const glm::vec4 clip = view_projection * glm::vec4(point, 1.0F);
    return glm::vec2(clip.x, clip.y) / clip.w;
  };
  // Le panneau se tient loin du centre de l'image.
  const glm::vec3 foot = facing.right * 60.0F;
  for (const float height : {-5.0F, 0.0F, 20.0F}) {
    CAPTURE(height);
    const glm::vec3 corner = foot + facing.up * height + facing.right * 4.0F;
    const glm::vec3 upright =
        ro::render::StandOnSightLine(corner, camera.Position(), foot, facing.forward);
    CHECK(on_screen(upright).x == Approx(on_screen(corner).x).margin(0.0005));
    CHECK(on_screen(upright).y == Approx(on_screen(corner).y).margin(0.0005));
    // Dans le plan vertical du pied, qui fait face à la caméra.
    const glm::vec3 level(facing.forward.x, 0.0F, facing.forward.z);
    CHECK(glm::dot(upright - foot, level) == Approx(0.0F).margin(0.001));
  }
}

TEST_CASE("la nappe se trouve par la profondeur, et rien au sec", "[effect_mirror]") {
  // Deux points de grille : l'un sous quatre unités d'eau, l'autre sur la berge.
  ro::render::WaterDepthMap map;
  map.columns = 2;
  map.rows = 1;
  map.depth = {4.2F, -1.0F};
  std::vector<ro::render::WaterZoneMesh> zones(2);
  zones[0].settings.level = 30.0F;
  zones[1].settings.level = 12.0F;
  const float shore_x = ro::render::kWaterDepthSpacing;
  CHECK(ro::render::WaterHeightAbove(map, zones, -16.0F, 0.0F, 0.0F) == -12.0F);
  CHECK(ro::render::WaterHeightAbove(map, zones, -34.0F, 0.0F, 0.0F) == -30.0F);
  CHECK_FALSE(ro::render::WaterHeightAbove(map, zones, -11.0F, shore_x, 0.0F).has_value());
  CHECK_FALSE(ro::render::WaterHeightAbove(map, zones, -16.0F, 900.0F, 0.0F).has_value());
}

TEST_CASE("la part noyée et la part émergée d'un lot se peignent chacune de son côté",
          "[render][effect_mirror][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image red = Plain(kFull, 0, 0);
  const std::string path = "essai\\rouge.bmp";
  const std::vector<ro::render::EffectWorldQuad> quads = {Wall(kWaterLevel - 10.0F, kOne)};
  const ro::render::Camera camera = DivingCamera();
  const auto painted = [&](bool under, std::optional<float> water_level) {
    auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
    REQUIRE(target.has_value());
    target->Bind();
    constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 1.0F};
    (**context).ClearBoundTarget(kBlack);
    auto effects = ro::render::EffectRenderer::Create();
    REQUIRE(effects.has_value());
    ro::render::DrawnWorldQuads lot;
    lot.quads = quads;
    lot.texture_path = &path;
    lot.texture = &red;
    lot.water_level = water_level;
    const std::array<ro::render::DrawnWorldQuads, 1> lots = {lot};
    if (under) {
      effects->DrawUnderWater(camera, lots, 1.0F, ro::render::SceneFog(),
                              ro::render::EffectLighting());
    } else {
      effects->set_water_side(ro::render::EffectWaterSide::kOver);
      effects->DrawWorldQuads(camera, lots, 1.0F);
    }
    auto image = target->ReadPixels();
    REQUIRE(image.has_value());
    const auto red_at = [&image](float height) {
      return int{image->pixels[PixelOf(glm::vec3(0.0F, kWaterLevel + height, 0.0F))]};
    };
    return std::pair(red_at(-5.0F) > 100, red_at(5.0F) > 100);
  };
  CHECK(painted(true, kWaterLevel) == std::pair(true, false));
  CHECK(painted(false, kWaterLevel) == std::pair(false, true));
  // Au sec, tout se peint après l'eau, et rien avant.
  CHECK(painted(true, std::nullopt) == std::pair(false, false));
  CHECK(painted(false, std::nullopt) == std::pair(true, true));
}

TEST_CASE("un sprite et une flamme se reflètent, et un corps efface ce qu'il cache",
          "[render][effect_mirror][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  // Un carré rouge de vingt unités de haut, les pieds sur l'eau.
  const std::vector<ro::formats::Image> images = {Plain(kFull, 0, 0)};
  const ro::formats::SprSprite sheet = ro::formats::SprSprite::FromRgbaFrames(images);
  constexpr float kHalfWidth = 70.0F;
  constexpr float kHeight = 140.0F;
  constexpr std::int32_t kBgraSection = 1;
  ro::render::SpriteQuad quad;
  quad.image_index = 0;
  quad.section = kBgraSection;
  quad.corners = {glm::vec2{-kHalfWidth, -kHeight}, glm::vec2{kHalfWidth, -kHeight},
                  glm::vec2{kHalfWidth, 0.0F}, glm::vec2{-kHalfWidth, 0.0F}};
  ro::render::ComposedActor composed;
  composed.quads = {quad};
  composed.sources = {ro::render::SpriteImageKey{&sheet, nullptr, kBgraSection, 0}};
  ro::render::DrawnActor actor;
  actor.actor = &composed;
  actor.ground_position = glm::vec3(0.0F, kWaterLevel, 0.0F);
  actor.fogged = false;
  const std::array<ro::render::DrawnActor, 1> actors = {actor};
  ro::render::DrawnFlame flame;
  flame.anchor = glm::vec3(0.0F, kWaterLevel + 4.0F, 0.0F);
  flame.scale = 2.0F;
  flame.strength = 1.0F;
  const std::array<ro::render::DrawnFlame, 1> flames = {flame};
  const ro::render::Camera camera = DivingCamera();

  enum class Scene : std::uint8_t { kSprite, kErased, kFlame };
  const auto painted = [&](Scene scene) {
    auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
    REQUIRE(target.has_value());
    target->Bind();
    constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 1.0F};
    (**context).ClearBoundTarget(kBlack);
    auto sprites = ro::render::SpriteRenderer::Create();
    REQUIRE(sprites.has_value());
    auto effects = ro::render::EffectRenderer::Create();
    REQUIRE(effects.has_value());
    if (scene == Scene::kFlame) {
      effects->set_mirror(kWaterLevel);
      effects->DrawFlames(camera, flames, 1.0F);
    } else {
      sprites->set_mirror(kWaterLevel);
      sprites->Draw(camera, actors, 1.0F);
      if (scene == Scene::kErased) {
        sprites->set_mirror(kWaterLevel, ro::render::SpriteRenderer::MirrorPass::kErase);
        sprites->Draw(camera, actors, 1.0F);
      }
    }
    auto image = target->ReadPixels();
    REQUIRE(image.has_value());
    // Le reflet à dix unités sous l'eau, et sa place à l'endroit.
    return std::pair(int{image->pixels[PixelOf(Reflected(10.0F))]},
                     int{image->pixels[PixelOf(Reflected(-10.0F))]});
  };
  const auto [sprite, sprite_upright] = painted(Scene::kSprite);
  CHECK(sprite > 240);
  CHECK(sprite_upright == 0);
  CHECK(painted(Scene::kErased).first == 0);
  const auto [fire, fire_upright] = painted(Scene::kFlame);
  CHECK(fire > 20);
  // Sa lueur, large, en déborde un peu.
  CHECK(fire > 2 * fire_upright);
}
