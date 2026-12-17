// OÙ UN SPRITE TOUCHE LE SOL : les marges vides ne comptent pas, deux pieds font deux
// appuis, et le reflet part de chacun.

#include "ro/render/sprite_contacts.h"

#include <cstddef>
#include <cstdint>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using ro::render::BodyContacts;
using ro::render::ImageContacts;

namespace {

constexpr int kWidth = 40;
constexpr int kHeight = 100;

// Un tronc, un pied gauche qui finit à `left_bottom` et un droit à `right_bottom`.
ro::formats::Image Body(int left_bottom, int right_bottom) {
  ro::formats::Image image;
  image.width = kWidth;
  image.height = kHeight;
  image.pixels.assign(static_cast<std::size_t>(kWidth * kHeight) * 4, 0);
  const auto fill = [&image](int left, int right, int top, int bottom) {
    for (int row = top; row < bottom; ++row) {
      for (int column = left; column < right; ++column) {
        image.pixels[(static_cast<std::size_t>((row * kWidth) + column) * 4) + 3] = 255;
      }
    }
  };
  fill(8, 32, 10, 70);
  fill(8, 14, 70, left_bottom);
  fill(26, 32, 70, right_bottom);
  return image;
}

ro::render::SpriteQuad Quad(bool mirrored) {
  ro::render::SpriteQuad quad;
  quad.corners = {glm::vec2{-20.0F, -90.0F}, glm::vec2{20.0F, -90.0F}, glm::vec2{20.0F, 10.0F},
                  glm::vec2{-20.0F, 10.0F}};
  quad.mirrored = mirrored;
  return quad;
}

}  // namespace

TEST_CASE("deux pieds font deux appuis, marges vides exclues", "[sprite_contacts]") {
  const ImageContacts contacts = ro::render::ContactsOf(Body(84, 90));
  CHECK(contacts.bottom == Approx(0.90F));
  CHECK(contacts.top == Approx(0.10F));
  CHECK(contacts.left.y == Approx(0.84F));
  CHECK(contacts.right.y == Approx(0.90F));
  CHECK(contacts.left.x < 0.5F);
  CHECK(contacts.right.x > 0.5F);
  // Une image vide se tient sur son bord bas.
  CHECK(ro::render::ContactsOf(ro::formats::Image()).bottom == 1.0F);
}

TEST_CASE("le talon d'un pied qui déborde ne cache pas l'autre", "[sprite_contacts]") {
  // Vu de biais : une longue chaussure à gauche, dont le talon entre dans le tiers droit,
  // et l'autre pied plus haut derrière elle.
  ro::formats::Image image = Body(90, 82);
  for (int row = 84; row < 90; ++row) {
    for (int column = 8; column < 27; ++column) {
      image.pixels[(static_cast<std::size_t>((row * kWidth) + column) * 4) + 3] = 255;
    }
  }
  const ImageContacts contacts = ro::render::ContactsOf(image);
  CHECK(contacts.left.y == Approx(0.90F));
  CHECK(contacts.right.y == Approx(0.82F));
}

TEST_CASE("une robe longue n'est pas un pied", "[sprite_contacts]") {
  // Deux pieds à la même hauteur sous un ourlet large, juste au-dessus.
  ro::formats::Image image = Body(90, 90);
  for (int row = 70; row < 85; ++row) {
    for (int column = 2; column < 38; ++column) {
      image.pixels[(static_cast<std::size_t>((row * kWidth) + column) * 4) + 3] = 255;
    }
  }
  const ImageContacts contacts = ro::render::ContactsOf(image);
  CHECK(contacts.left.y == Approx(0.90F));
  CHECK(contacts.right.y == Approx(0.90F));
  CHECK(contacts.right.x - contacts.left.x > 0.3F);
}

TEST_CASE("le reflet part de chaque pied, et le haut du corps reste droit", "[sprite_contacts]") {
  for (const bool flipped : {false, true}) {
    CAPTURE(flipped);
    const BodyContacts body =
        ro::render::ContactsOnQuad(ro::render::ContactsOf(Body(84, 90)), Quad(flipped));
    // Un pixel de moins que le bas de l'image : le contour de la semelle se recouvre.
    CHECK(body.bottom == Approx(-1.0F).margin(0.001));
    CHECK(body.slanted());
    for (const glm::vec2 foot : {body.left, body.right}) {
      // Retourné sous le bas du corps, ce point retombe sur lui-même.
      const float turned = (2.0F * body.bottom) - (foot.y + body.DropAt(foot));
      CHECK(turned == Approx(foot.y).margin(0.35));
    }
    CHECK(body.DropAt({body.left.x, body.top}) == 0.0F);
    // UN PIED SE DÉPLACE D'UN BLOC : sa semelle et son dessus, du même écart.
    const glm::vec2 raised = body.left.y < body.right.y ? body.left : body.right;
    CHECK(body.DropAt(raised - glm::vec2(0.0F, 8.0F)) == Approx(body.DropAt(raised)));
  }
  CHECK_FALSE(
      ro::render::ContactsOnQuad(ro::render::ContactsOf(Body(90, 90)), Quad(false)).slanted());
}
