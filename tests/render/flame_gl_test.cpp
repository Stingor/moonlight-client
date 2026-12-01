// LA FLAMME CALCULÉE, PEINTE PAR SON VRAI NUANCEUR : une flamme seule, sur une
// cible hors écran. Le nuanceur ne se compile qu'à l'exécution : cet essai est
// ce qui prouve qu'il se lie, qu'il peint une flamme là où le nœud la pose, et
// qu'il ne peint rien d'une flamme éteinte.

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/formats/image.h"
#include "ro/render/camera.h"
#include "ro/render/flame.h"
#include "ro/render/flame_renderer.h"
#include "ro/render/gl_context.h"
#include "ro/render/offscreen_target.h"

namespace {

constexpr int kSide = 96;
constexpr std::size_t kRgbaBytes = 4;
constexpr std::array<float, 4> kBlack = {0.0F, 0.0F, 0.0F, 1.0F};
constexpr std::array<float, 4> kBlue = {0.0F, 0.0F, 1.0F, 1.0F};

struct Pixel {
  int red = 0;
  int green = 0;
  int blue = 0;
};

Pixel At(const ro::formats::Image& image, int x, int y) {
  const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                          static_cast<std::size_t>(x)) *
                         kRgbaBytes;
  return {image.pixels[at], image.pixels[at + 1], image.pixels[at + 2]};
}

// Le pixel le plus chaud de l'image : celui où le rouge et le vert pèsent le
// plus — le cœur de la flamme.
Pixel Hottest(const ro::formats::Image& image) {
  Pixel best;
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const Pixel pixel = At(image, x, y);
      if (pixel.red + pixel.green > best.red + best.green) {
        best = pixel;
      }
    }
  }
  return best;
}

// Une flamme pleine, posée là où la caméra regarde.
ro::render::DrawnFlame Torch(float strength) {
  ro::render::DrawnFlame flame;
  flame.anchor = glm::vec3(0.0F, 0.0F, 0.0F);
  flame.scale = 1.0F;
  flame.strength = strength;
  flame.seed = ro::render::FlameSeedAt(flame.anchor);
  flame.clock_seconds = 3.25;
  flame.fogged = false;
  return flame;
}

ro::formats::Image Painted(const ro::render::GlContext& context,
                           const ro::render::DrawnFlame& flame,
                           const std::array<float, 4>& background) {
  auto target = ro::render::OffscreenTarget::Create(kSide, kSide);
  REQUIRE(target.has_value());
  target->Bind();
  context.ClearBoundTarget(background);
  auto renderer = ro::render::FlameRenderer::Create();
  REQUIRE(renderer.has_value());
  const std::array<ro::render::DrawnFlame, 1> flames = {flame};
  renderer->Draw(ro::render::Camera{}, flames, 1.0F);
  auto image = target->ReadPixels();
  REQUIRE(image.has_value());
  return std::move(*image);
}

}  // namespace

TEST_CASE("Flamme : le nuanceur se lie et peint une flamme orangée", "[render][flame][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image image = Painted(**context, Torch(1.0F), kBlack);

  const Pixel core = Hottest(image);
  // Le cœur est clair et chaud : du rouge plein, du vert, moins de bleu.
  CHECK(core.red > 240);
  CHECK(core.green > 180);
  CHECK(core.blue < core.green);
  // Le coin de l'image est hors du panneau, lueur comprise : rien n'y est peint.
  const Pixel corner = At(image, 0, 0);
  CHECK(corner.red == 0);
  CHECK(corner.green == 0);
  CHECK(corner.blue == 0);
}

TEST_CASE("Flamme : elle couvre ce qui est derrière au lieu de seulement s'y ajouter",
          "[render][flame][snapshot]") {
  // 🔴 UNE ADDITION PURE GARDERAIT LE BLEU DU FOND À SON PLEIN dans le cœur :
  // la flamme s'y noierait dans un mur clair.
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image image = Painted(**context, Torch(1.0F), kBlue);
  const Pixel core = Hottest(image);
  CHECK(core.red > 240);
  CHECK(core.blue < 235);
}

TEST_CASE("Flamme : une flamme éteinte ne peint rien", "[render][flame][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  const ro::formats::Image image = Painted(**context, Torch(0.0F), kBlack);
  const Pixel core = Hottest(image);
  CHECK(core.red == 0);
  CHECK(core.green == 0);
}

TEST_CASE("Flamme : la teinte réglée la verdit", "[render][flame][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  ro::render::DrawnFlame flame = Torch(1.0F);
  flame.look.hue_degrees = 120.0F;
  const ro::formats::Image image = Painted(**context, flame, kBlack);
  // Le pixel le plus clair, toutes couleurs confondues : le cœur.
  Pixel core;
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const Pixel pixel = At(image, x, y);
      if (pixel.red + pixel.green + pixel.blue > core.red + core.green + core.blue) {
        core = pixel;
      }
    }
  }
  CHECK(core.green > core.red + 20);
}

TEST_CASE("Flamme : sans lueur réglée, rien ne se peint hors du corps",
          "[render][flame][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  // La bande de droite de l'image : hors du corps et des braises, dans la lueur.
  constexpr int kBandFrom = kSide * 3 / 4;
  const auto band_red = [](const ro::formats::Image& image) {
    int sum = 0;
    for (int y = 0; y < image.height; ++y) {
      for (int x = kBandFrom; x < image.width; ++x) {
        sum += At(image, x, y).red;
      }
    }
    return sum;
  };
  CHECK(band_red(Painted(**context, Torch(1.0F), kBlack)) > 0);
  ro::render::DrawnFlame dark = Torch(1.0F);
  dark.look.halo = 0.0F;
  CHECK(band_red(Painted(**context, dark, kBlack)) == 0);
}
