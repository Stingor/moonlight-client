// LA LUMIÈRE DE LA MATIÈRE DES EFFETS, peinte par les vrais nuanceurs : un quad
// du monde blanc, couché sous la caméra sur une cible noire, peint sous une
// lumière du jour baissée. Le quad mélangé par son alpha la prend ; la lueur
// additive garde sa pleine force, parce qu'elle EST de la lumière.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/image.h"
#include "ro/render/camera.h"
#include "ro/render/effect_render_word.h"
#include "ro/render/effect_renderer.h"
#include "ro/render/gl_context.h"
#include "ro/render/offscreen_target.h"

namespace {

constexpr int kSide = 64;
constexpr std::size_t kRgbaBytes = 4;
constexpr int kTextureSide = 8;
constexpr std::uint8_t kFull = 255;
constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 1.0F};
// Le quart de la lumière de midi : une nuit franche.
constexpr float kNightDaylight = 0.25F;
// L'écart toléré, en niveaux de 0 à 255, après arrondi et filtrage.
constexpr int kLevelTolerance = 3;

// Les facteurs de Direct3D que l'essai emploie, hors de ceux qu'un seau impose.
constexpr std::int32_t kBlendZero = 1;
constexpr std::int32_t kBlendSourceColor = 3;
constexpr std::int32_t kBlendDestinationAlpha = 7;
constexpr std::int32_t kBlendInverseDestinationAlpha = 8;
constexpr std::int32_t kBlendDestinationColor = 9;
// Ce que laisse une clé d'interpolation qui ne dit rien du mélange.
constexpr std::int32_t kBlendSilent = 0;

ro::formats::Image WhiteImage() {
  ro::formats::Image white;
  white.width = kTextureSide;
  white.height = kTextureSide;
  for (int texel = 0; texel < kTextureSide * kTextureSide; ++texel) {
    white.pixels.insert(white.pixels.end(), {kFull, kFull, kFull, kFull});
  }
  return white;
}

// Le demi-côté du quad blanc, en unités du monde.
constexpr float kHalf = 40.0F;
using QuadCorners = std::array<glm::vec3, 4>;
// Le quad COUCHÉ, sous la caméra qui plonge : un solide.
constexpr QuadCorners kLyingQuad = {glm::vec3{-kHalf, 0.0F, -kHalf}, glm::vec3{kHalf, 0.0F, -kHalf},
                                    glm::vec3{kHalf, 0.0F, kHalf}, glm::vec3{-kHalf, 0.0F, kHalf}};

// Les deux axes de l'écran et l'axe de visée de la caméra par défaut, lus dans
// sa matrice de vue.
glm::vec3 ViewRow(int row) {
  const glm::mat4 view = ro::render::Camera{}.ViewMatrix();
  return glm::vec3(view[0][row], view[1][row], view[2][row]);
}

// Le quad DRESSÉ FACE À LA CAMÉRA par défaut, au même endroit : une image.
QuadCorners FacingQuad() {
  const glm::vec3 right = ViewRow(0) * kHalf;
  const glm::vec3 up = ViewRow(1) * kHalf;
  return {-right - up, right - up, right + up, -right + up};
}

// Le rouge du pixel du centre après avoir peint le quad blanc dans ce mélange.
int CentreRedAfterPainting(const ro::render::GlContext& context, std::int32_t blend_source,
                           std::int32_t blend_destination,
                           const ro::render::EffectLighting& lighting,
                           const QuadCorners& corners = kLyingQuad) {
  auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
  REQUIRE(target.has_value());
  target->Bind();
  context.ClearBoundTarget(kBlack);
  auto renderer = ro::render::EffectRenderer::Create();
  REQUIRE(renderer.has_value());

  const ro::formats::Image white = WhiteImage();
  const std::string path = "essai\\white.bmp";
  ro::render::EffectWorldQuad quad;
  quad.corners = corners;
  quad.texture_uv = {glm::vec2{0.0F, 0.0F}, glm::vec2{1.0F, 0.0F}, glm::vec2{1.0F, 1.0F},
                     glm::vec2{0.0F, 1.0F}};
  quad.blend_source = blend_source;
  quad.blend_destination = blend_destination;
  const std::array<ro::render::EffectWorldQuad, 1> quads = {quad};
  ro::render::DrawnWorldQuads lot;
  lot.quads = quads;
  lot.texture_path = &path;
  lot.texture = &white;
  const std::array<ro::render::DrawnWorldQuads, 1> lots = {lot};
  renderer->DrawWorldQuads(ro::render::Camera{}, lots, 1.0F, ro::render::SceneFog(), lighting);

  auto painted = target->ReadPixels();
  REQUIRE(painted.has_value());
  const std::size_t centre = (static_cast<std::size_t>(kSide / 2) * kSide + kSide / 2) * kRgbaBytes;
  return painted->pixels[centre];
}

}  // namespace

TEST_CASE("Lumière d'effet : seule la matière recouvrante s'éclaire", "[render][effect_lighting]") {
  using ro::render::EffectBlendReceivesLight;
  // Le mélange ordinaire et le remplacement sont de la matière.
  CHECK(EffectBlendReceivesLight(ro::render::kEffectRenderBlendSourceAlpha,
                                 ro::render::kEffectRenderBlendInverseSourceAlpha));
  CHECK(EffectBlendReceivesLight(ro::render::kEffectRenderBlendOne, kBlendZero));
  // L'INVERSE DE L'ALPHA DU FOND VAUT ZÉRO sur la cible opaque : un remplacement.
  CHECK(EffectBlendReceivesLight(ro::render::kEffectRenderBlendSourceAlpha,
                                 kBlendInverseDestinationAlpha));
  // Une addition, sous ses trois écritures, n'en est pas : l'alpha du fond vaut un.
  CHECK_FALSE(EffectBlendReceivesLight(ro::render::kEffectRenderBlendSourceAlpha,
                                       ro::render::kEffectRenderBlendOne));
  CHECK_FALSE(
      EffectBlendReceivesLight(ro::render::kEffectRenderBlendSourceAlpha, kBlendDestinationAlpha));
  CHECK_FALSE(EffectBlendReceivesLight(kBlendSilent, kBlendSilent));
  // Ni une multiplication par le fond, ni un facteur tiré de la couleur.
  CHECK_FALSE(EffectBlendReceivesLight(kBlendDestinationColor, kBlendZero));
  CHECK_FALSE(EffectBlendReceivesLight(kBlendSourceColor,
                                       ro::render::kEffectRenderBlendInverseSourceAlpha));
}

TEST_CASE("Lumière d'effet : la nuit assombrit la matière et épargne la lueur",
          "[render][effect_lighting][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::render::EffectLighting night{.light = {.daylight = glm::vec3(kNightDaylight)}};
  // LA RÉFÉRENCE EST LE MÊME QUAD SANS LUMIÈRE DONNÉE, et non le blanc pur : un
  // quad du monde blanc n'arrive pas tout à fait à 255 sur la cible.
  const int unlit = CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                           ro::render::kEffectRenderBlendInverseSourceAlpha,
                                           ro::render::EffectLighting());
  REQUIRE(unlit > kFull / 2);
  const int expected_night = static_cast<int>(kNightDaylight * static_cast<float>(unlit));

  const int matter =
      CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                             ro::render::kEffectRenderBlendInverseSourceAlpha, night);
  CHECK(matter >= expected_night - kLevelTolerance);
  CHECK(matter <= expected_night + kLevelTolerance);

  const int glow = CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                          ro::render::kEffectRenderBlendOne, night);
  const int glow_unlit =
      CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                             ro::render::kEffectRenderBlendOne, ro::render::EffectLighting());
  CHECK(glow == glow_unlit);
}

// LA LUMIÈRE D'UN DONJON : ambiante 0,4 et diffuse 0,3. La formule des modèles
// en tire 0,232 pour une face que la source ne frappe pas, et 0,406 pour celle
// qu'elle frappe de face.
TEST_CASE("Lumière d'effet : la matière prend la lumière de la carte selon sa face",
          "[render][effect_lighting][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  constexpr float kDungeonAmbient = 0.4F;
  constexpr float kDungeonDiffuse = 0.3F;
  constexpr float kAmbientOnly = 0.232F;
  constexpr float kFacingSource = 0.406F;
  const int unlit = CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                           ro::render::kEffectRenderBlendInverseSourceAlpha,
                                           ro::render::EffectLighting());
  REQUIRE(unlit > kFull / 2);
  const auto painted_under = [&](const glm::vec3& toward_source) {
    const ro::render::EffectLighting dungeon{.light = {.direction = toward_source,
                                                       .ambient = glm::vec3(kDungeonAmbient),
                                                       .diffuse = glm::vec3(kDungeonDiffuse)}};
    return CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                  ro::render::kEffectRenderBlendInverseSourceAlpha, dungeon);
  };
  const auto expected = [unlit](float share) {
    return static_cast<int>(share * static_cast<float>(unlit));
  };

  // Le quad est couché, vu d'en haut : une source au zénith le frappe de face,
  // une source rasante pas du tout.
  const int facing = painted_under(glm::vec3(0.0F, 1.0F, 0.0F));
  CHECK(facing >= expected(kFacingSource) - kLevelTolerance);
  CHECK(facing <= expected(kFacingSource) + kLevelTolerance);
  const int grazed = painted_under(glm::vec3(1.0F, 0.0F, 0.0F));
  CHECK(grazed >= expected(kAmbientOnly) - kLevelTolerance);
  CHECK(grazed <= expected(kAmbientOnly) + kLevelTolerance);

  // UNE SOURCE SOUS LE QUAD n'éclaire pas sa face vue : c'est son dos qu'elle frappe.
  const int from_below = painted_under(glm::vec3(0.0F, -1.0F, 0.0F));
  CHECK(from_below == grazed);
}

TEST_CASE("Lumière d'effet : un quad tourné vers la caméra est une image",
          "[render][effect_lighting]") {
  // L'axe de visée regarde vers les profondeurs négatives de la vue.
  const glm::vec3 view_forward = -ViewRow(2);
  ro::render::EffectWorldQuad quad;
  quad.corners = FacingQuad();
  CHECK(ro::render::EffectQuadFacesCamera(quad, view_forward));
  // Retourné, c'est la même image vue de dos.
  quad.corners = {quad.corners[1], quad.corners[0], quad.corners[3], quad.corners[2]};
  CHECK(ro::render::EffectQuadFacesCamera(quad, view_forward));
  // Couché sous une caméra qui plonge de quarante-cinq degrés : un solide.
  quad.corners = kLyingQuad;
  CHECK_FALSE(ro::render::EffectQuadFacesCamera(quad, view_forward));
  // Aplati jusqu'à rien : ni l'un ni l'autre.
  quad.corners = {glm::vec3(0.0F), glm::vec3(0.0F), glm::vec3(0.0F), glm::vec3(0.0F)};
  CHECK_FALSE(ro::render::EffectQuadFacesCamera(quad, view_forward));
}

TEST_CASE("Lumière d'effet : une image ne prend pas la lumière du donjon",
          "[render][effect_lighting][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  constexpr float kDungeonAmbient = 0.4F;
  constexpr float kDungeonDiffuse = 0.3F;
  const ro::render::EffectLighting dungeon{
      .light = {.ambient = glm::vec3(kDungeonAmbient), .diffuse = glm::vec3(kDungeonDiffuse)}};
  const int unlit = CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                           ro::render::kEffectRenderBlendInverseSourceAlpha,
                                           ro::render::EffectLighting(), FacingQuad());
  REQUIRE(unlit > kFull / 2);
  const int picture = CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                                             ro::render::kEffectRenderBlendInverseSourceAlpha,
                                             dungeon, FacingQuad());
  CHECK(picture == unlit);
  // L'HEURE, ELLE, l'assombrit comme un corps.
  const ro::render::EffectLighting night{.light = {.daylight = glm::vec3(kNightDaylight)}};
  const int at_night =
      CentreRedAfterPainting(**context, ro::render::kEffectRenderBlendSourceAlpha,
                             ro::render::kEffectRenderBlendInverseSourceAlpha, night, FacingQuad());
  const int expected_night = static_cast<int>(kNightDaylight * static_cast<float>(unlit));
  CHECK(at_night >= expected_night - kLevelTolerance);
  CHECK(at_night <= expected_night + kLevelTolerance);
}
