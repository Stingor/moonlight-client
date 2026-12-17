// CE QUE LA PLUIE MOUILLE, peint par les vrais nuanceurs : un sol blanc et un toit
// posé au-dessus de sa moitié. Le sol découvert fonce, celui de dessous reste tel
// quel, et un temps sec ne touche à rien.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/image.h"
#include "ro/render/camera.h"
#include "ro/render/gl_context.h"
#include "ro/render/ground_mark_map.h"
#include "ro/render/ground_marks.h"
#include "ro/render/offscreen_target.h"
#include "ro/render/point_light_stage.h"
#include "ro/render/point_lights.h"
#include "ro/render/point_shadow_pass.h"
#include "ro/render/sky_cover_map.h"
#include "ro/render/snow_surface_pass.h"
#include "ro/render/terrain_mesh.h"
#include "ro/render/terrain_renderer.h"
#include "ro/render/wet_surface_pass.h"

namespace {

constexpr int kSide = 256;
constexpr std::size_t kRgbaBytes = 4;
constexpr float kGroundHalf = 200.0F;
constexpr float kRoofHeight = 60.0F;

// Un carré horizontal de deux triangles.
void AddFloor(ro::render::TerrainMesh& mesh, float from_x, float to_x, float half_z, float height) {
  const auto vertex = [height](float x, float z) {
    ro::render::TerrainVertex corner;
    corner.position = {x, height, z};
    corner.color = {1.0F, 1.0F, 1.0F, 1.0F};
    corner.normal = {0.0F, 1.0F, 0.0F};
    return corner;
  };
  for (const auto& corner :
       {vertex(from_x, -half_z), vertex(to_x, -half_z), vertex(to_x, half_z),
        vertex(from_x, -half_z), vertex(to_x, half_z), vertex(from_x, half_z)}) {
    mesh.vertices.push_back(corner);
  }
}

ro::render::TerrainMesh GroundUnderHalfARoof() {
  ro::render::TerrainMesh mesh;
  AddFloor(mesh, -kGroundHalf, kGroundHalf, kGroundHalf, 0.0F);
  AddFloor(mesh, 25.0F, 95.0F, 40.0F, kRoofHeight);
  mesh.surfaces = {
      ro::render::TerrainSurface{.texture_index = 0,
                                 .first_vertex = 0,
                                 .vertex_count = static_cast<std::uint32_t>(mesh.vertices.size())}};
  mesh.bounds_min = {-kGroundHalf, 0.0F, -kGroundHalf};
  mesh.bounds_max = {kGroundHalf, kRoofHeight, kGroundHalf};
  return mesh;
}

// Une vue rasante, qui passe sous le toit.
ro::render::Camera LowCamera() {
  ro::render::Camera camera;
  camera.distance = 400.0F;
  camera.pitch_degrees = 12.0F;
  camera.fov_degrees = 30.0F;
  return camera;
}

int ChannelAt(const ro::formats::Image& image, const glm::vec3& point, std::size_t channel) {
  const ro::render::Camera camera = LowCamera();
  const glm::vec4 clip =
      camera.ProjectionMatrix(1.0F) * camera.ViewMatrix() * glm::vec4(point, 1.0F);
  const glm::vec2 share = glm::vec2(clip.x, -clip.y) / clip.w * 0.5F + 0.5F;
  REQUIRE(share.x > 0.0F);
  REQUIRE(share.x < 1.0F);
  REQUIRE(share.y > 0.0F);
  REQUIRE(share.y < 1.0F);
  const auto column = static_cast<std::size_t>(share.x * static_cast<float>(kSide));
  const auto row = static_cast<std::size_t>(share.y * static_cast<float>(kSide));
  return image.pixels[(row * static_cast<std::size_t>(kSide) + column) * kRgbaBytes + channel];
}

int RedAt(const ro::formats::Image& image, const glm::vec3& point) {
  return ChannelAt(image, point, 0);
}

}  // namespace

TEST_CASE("la pluie fonce le sol découvert, et laisse sec ce qui est sous un toit",
          "[render][rain][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  ro::formats::Image grey{.width = 4, .height = 4, .file = ro::formats::ImageFile::kBmp};
  grey.pixels.assign(4 * 4 * kRgbaBytes, 160);
  for (std::size_t alpha = kRgbaBytes - 1; alpha < grey.pixels.size(); alpha += kRgbaBytes) {
    grey.pixels[alpha] = 255;
  }
  auto terrain = ro::render::TerrainRenderer::Create();
  REQUIRE(terrain.has_value());
  const ro::render::TerrainMesh mesh = GroundUnderHalfARoof();
  REQUIRE(terrain->Upload(mesh, {grey}, ro::formats::Image{}).has_value());
  auto cover = ro::render::SkyCoverMap::Create();
  REQUIRE(cover.has_value());
  auto wet = ro::render::WetSurfacePass::Create();
  REQUIRE(wet.has_value());

  const ro::render::Camera camera = LowCamera();
  auto snow = ro::render::SnowSurfacePass::Create();
  REQUIRE(snow.has_value());
  auto mark_map = ro::render::GroundMarkMap::Create();
  REQUIRE(mark_map.has_value());
  ro::render::GroundMarks marks;
  constexpr std::uint32_t kSeenMs = 9000;
  const auto painted = [&](float wetness, float snow_cover = 0.0F) {
    auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
    REQUIRE(target.has_value());
    target->Bind();
    terrain->Draw(camera, ro::render::SceneLight(), 1.0F, {0.0F, 0.0F, 0.0F, 1.0F});
    cover->Refresh(*terrain, mesh, nullptr, nullptr, camera.look_at);
    wet->Apply(camera, 1.0F, *cover, wetness, glm::vec3(1.0F));
    mark_map->Print(marks, camera.look_at, kSeenMs);
    snow->Apply(camera, 1.0F, *cover, *mark_map, !marks.all().empty() || marks.has_fires(),
                snow_cover, glm::vec3(1.0F));
    auto image = target->ReadPixels();
    REQUIRE(image.has_value());
    return std::move(*image);
  };
  const ro::formats::Image dry = painted(0.0F);
  const ro::formats::Image soaked = painted(1.0F);
  const glm::vec3 open(-60.0F, 0.0F, 0.0F);
  const glm::vec3 sheltered(60.0F, 0.0F, 0.0F);
  REQUIRE(RedAt(dry, open) > 60);
  CHECK(RedAt(dry, open) == RedAt(dry, sheltered));
  CHECK(RedAt(soaked, sheltered) == RedAt(dry, sheltered));
  CHECK(RedAt(soaked, open) < RedAt(dry, open) * 3 / 4);
  // Le dessus du toit, lui, se mouille.
  const glm::vec3 roof(60.0F, kRoofHeight, 0.0F);
  CHECK(RedAt(soaked, roof) < RedAt(dry, roof));

  // ET LA NEIGE BLANCHIT aux mêmes endroits.
  const ro::formats::Image white = painted(0.0F, 1.0F);
  CHECK(RedAt(white, sheltered) == RedAt(dry, sheltered));
  CHECK(RedAt(white, open) > RedAt(dry, open) + 40);
  CHECK(RedAt(white, roof) > RedAt(dry, roof) + 40);

  // LE FEU LA FOND là où il brûle, et elle tient à côté.
  using ro::render::GroundMarkKind;
  marks.Add({.kind = GroundMarkKind::kMelt,
             .place = {-60.0F, 0.0F},
             .half_size = {20.0F, 20.0F},
             .born_ms = 1000});
  const ro::formats::Image melted = painted(0.0F, 1.0F);
  // Le sol y reste, assombri de l'eau de la fonte.
  CHECK(RedAt(melted, open) < RedAt(dry, open));
  CHECK(RedAt(melted, open) > RedAt(dry, open) / 2);
  CHECK(RedAt(melted, {-60.0F, 0.0F, -70.0F}) > RedAt(dry, {-60.0F, 0.0F, -70.0F}) + 40);

  // ET UN SORT DE FROID BLANCHIT sans météo, jusque sous un toit.
  marks.Clear();
  marks.Add({.kind = GroundMarkKind::kFrost,
             .place = {60.0F, 0.0F},
             .half_size = {25.0F, 25.0F},
             .born_ms = 1000});
  const ro::formats::Image frosted = painted(0.0F, 0.0F);
  CHECK(RedAt(frosted, sheltered) > RedAt(dry, sheltered) + 40);
  CHECK(RedAt(frosted, open) == RedAt(dry, open));

  // UNE TORCHE FOND LA NEIGE DU CIEL, celle d'un sort et un glaçon.
  const std::vector<ro::render::GroundMark> torch{
      {.kind = GroundMarkKind::kMelt, .place = {-60.0F, 0.0F}, .half_size = {30.0F, 30.0F}}};
  const auto near_torch = [&](bool burning, float snow_cover) {
    marks.ForgetFires();
    if (burning) {
      marks.WarmBy(torch, kSeenMs);
    }
    return RedAt(painted(0.0F, snow_cover), open);
  };
  marks.Clear();
  CHECK(near_torch(true, 1.0F) < near_torch(false, 1.0F) - 40);
  for (const GroundMarkKind cold : {GroundMarkKind::kFrost, GroundMarkKind::kIce}) {
    marks.Clear();
    marks.Add(
        {.kind = cold, .place = {-60.0F, 0.0F}, .half_size = {12.0F, 12.0F}, .born_ms = 1000});
    CHECK(near_torch(false, 0.0F) != RedAt(dry, open));
    CHECK(near_torch(true, 0.0F) == RedAt(dry, open));
  }
}

TEST_CASE("la neige s'assombrit la nuit, et une lampe l'éclaire de sa couleur",
          "[render][snow][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  ro::formats::Image grey{.width = 4, .height = 4, .file = ro::formats::ImageFile::kBmp};
  grey.pixels.assign(4 * 4 * kRgbaBytes, 160);
  for (std::size_t alpha = kRgbaBytes - 1; alpha < grey.pixels.size(); alpha += kRgbaBytes) {
    grey.pixels[alpha] = 255;
  }
  auto terrain = ro::render::TerrainRenderer::Create();
  REQUIRE(terrain.has_value());
  const ro::render::TerrainMesh mesh = GroundUnderHalfARoof();
  REQUIRE(terrain->Upload(mesh, {grey}, ro::formats::Image{}).has_value());
  auto cover = ro::render::SkyCoverMap::Create();
  REQUIRE(cover.has_value());
  auto snow = ro::render::SnowSurfacePass::Create();
  REQUIRE(snow.has_value());
  auto mark_map = ro::render::GroundMarkMap::Create();
  REQUIRE(mark_map.has_value());
  auto stage = ro::render::PointLightStage::Create();
  REQUIRE(stage.has_value());

  const ro::render::Camera camera = LowCamera();
  const glm::vec3 near_lamp(-60.0F, 0.0F, 0.0F);
  const glm::vec3 far_away(-60.0F, 0.0F, -90.0F);
  // Une flamme : rouge surtout, sans bleu.
  ro::render::PointLightSet lamp;
  lamp.lights.push_back({.world_position = near_lamp + glm::vec3(0.0F, 12.0F, 0.0F),
                         .color = {1.0F, 0.5F, 0.0F},
                         .range_world = 60.0F});
  const auto painted = [&](float hour_share, const ro::render::PointLightSet& lights) {
    const ro::render::PointLightSet points =
        ro::render::DrawPointShadows(*stage, nullptr, lights, camera, 1.0F);
    auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
    REQUIRE(target.has_value());
    target->Bind();
    ro::render::SceneLight light;
    light.daylight = glm::vec3(hour_share);
    terrain->Draw(camera, light, 1.0F, {0.0F, 0.0F, 0.0F, 1.0F}, {}, {}, {}, points);
    cover->Refresh(*terrain, mesh, nullptr, nullptr, camera.look_at);
    mark_map->Print({}, camera.look_at, 0);
    snow->Apply(camera, 1.0F, *cover, *mark_map, false, 1.0F, light.daylight, points);
    auto image = target->ReadPixels();
    REQUIRE(image.has_value());
    return std::move(*image);
  };
  constexpr float kNight = 0.1F;
  const ro::formats::Image day = painted(1.0F, {});
  const ro::formats::Image night = painted(kNight, {});
  const ro::formats::Image lit = painted(kNight, lamp);
  CHECK(RedAt(night, near_lamp) < RedAt(day, near_lamp) / 5);
  CHECK(RedAt(lit, near_lamp) > RedAt(night, near_lamp) + 60);
  // SA COULEUR, et pas seulement sa clarté.
  CHECK(ChannelAt(lit, near_lamp, 0) > ChannelAt(lit, near_lamp, 2) + 60);
  // Hors de sa portée, la nuit reste entière.
  CHECK(RedAt(lit, far_away) == RedAt(night, far_away));
}
