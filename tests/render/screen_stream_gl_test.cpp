// L'ÉCRAN RELU EN CONTINU : les images sortent à l'endroit, dans l'ordre, et
// avec l'heure où on les a demandées.

#include <cstddef>
#include <cstdint>
#include <optional>

#include <glad/glad.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/gl_context.h"
#include "ro/render/screen_grab.h"

namespace {

constexpr int kSide = 64;

// L'écran en deux moitiés : le haut d'une teinte, le bas noir.
void PaintTopHalf(float red, float green) {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  glScissor(0, kSide / 2, kSide, kSide / 2);
  glClearColor(red, green, 0.0F, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT);
  glDisable(GL_SCISSOR_TEST);
}

[[nodiscard]] std::optional<ro::render::TimedImage> Wait(ro::render::ScreenStream& stream) {
  glFinish();
  constexpr int kMostTries = 1000;
  for (int attempt = 0; attempt < kMostTries; ++attempt) {
    if (auto taken = stream.Collect()) return taken;
  }
  return std::nullopt;
}

}  // namespace

TEST_CASE("l'écran relu en continu sort à l'endroit, dans l'ordre et daté",
          "[render][capture][snapshot]") {
  auto context = ro::render::GlContext::CreateHeadless(kSide, kSide);
  if (!context) SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  auto stream = ro::render::ScreenStream::Create(kSide / 2, kSide / 2);
  REQUIRE(stream.has_value());
  CHECK_FALSE((*stream)->Collect().has_value());

  const ro::render::ScreenRegion whole{.left = 0, .top = 0, .width = kSide, .height = kSide};
  PaintTopHalf(1.0F, 0.0F);
  (*stream)->Ask(whole, kSide, 100U);
  PaintTopHalf(0.0F, 1.0F);
  (*stream)->Ask(whole, kSide, 133U);
  (*stream)->Ask(whole, kSide, 166U);
  // Les trois tampons attendent : la quatrième demande est sautée.
  (*stream)->Ask(whole, kSide, 200U);

  const auto first = Wait(**stream);
  REQUIRE(first.has_value());
  CHECK(first->at_ms == 100U);
  CHECK(first->image.width == kSide / 2);
  CHECK(first->image.pixels.front() == 255);
  CHECK(first->image.pixels[first->image.pixels.size() - 4] == 0);

  const auto second = Wait(**stream);
  REQUIRE(second.has_value());
  CHECK(second->at_ms == 133U);
  CHECK(second->image.pixels[0] == 0);
  CHECK(second->image.pixels[1] == 255);

  const auto third = Wait(**stream);
  REQUIRE(third.has_value());
  CHECK(third->at_ms == 166U);
  CHECK_FALSE((*stream)->Collect().has_value());

  // Une relecture ordinaire marche encore derrière : rien n'est resté lié.
  auto grab = ro::render::ScreenGrab::Create(kSide, kSide);
  REQUIRE(grab.has_value());
  const auto still = grab->Take(whole, kSide);
  REQUIRE(still.has_value());
  CHECK(still->pixels[1] == 255);
}
