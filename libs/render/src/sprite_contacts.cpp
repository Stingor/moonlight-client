#include "ro/render/sprite_contacts.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ro::render {
namespace {

// Un texel plus transparent que cela est une marge.
constexpr std::uint8_t kSeenAlpha = 128;
constexpr std::size_t kChannels = 4;
// Une colonne est un appui si elle descend dans ce dernier quart de la hauteur peinte.
constexpr float kFootShare = 0.25F;
// Deux appuis plus serrés que cela, en part de la largeur, n'en font qu'un.
constexpr float kLeastStance = 0.12F;
// CHAQUE PIED SE DÉPLACE D'UN BLOC, et la jambe seule se plie : la part de la hauteur du
// corps que tient un pied, puis celle où la jambe rattrape l'écart.
constexpr float kFootHeightShare = 0.14F;
constexpr float kBentShare = 0.55F;
// Entre les deux appuis, où l'on passe d'un pied à l'autre.
constexpr float kLeftFootEnds = 0.35F;
constexpr float kRightFootStarts = 0.65F;
// Le contour sombre d'une semelle ne se voit pas sur l'eau : les deux se recouvrent.
constexpr float kOutlinePixels = 1.0F;

}  // namespace

ImageContacts ContactsOf(const formats::Image& image) {
  const auto width = static_cast<std::size_t>(std::max(image.width, 0));
  const auto height = static_cast<std::size_t>(std::max(image.height, 0));
  if (width == 0 || height == 0 || image.pixels.size() < width * height * kChannels) {
    return {};
  }
  const auto seen = [&image, width](std::size_t column, std::size_t row) {
    return image.pixels[((((row * width) + column) * kChannels) + 3)] >= kSeenAlpha;
  };
  // Le bas de chaque colonne, la rangée qui suit son dernier texel ; zéro, elle est vide.
  std::vector<std::size_t> bottoms(width, 0);
  std::size_t top = height;
  std::size_t bottom = 0;
  for (std::size_t column = 0; column < width; ++column) {
    for (std::size_t row = 0; row < height; ++row) {
      if (seen(column, row)) {
        bottoms[column] = row + 1;
        top = std::min(top, row);
      }
    }
    bottom = std::max(bottom, bottoms[column]);
  }
  if (bottom == 0) {
    return {};
  }
  const auto share = [](std::size_t at, std::size_t whole) {
    return static_cast<float>(at) / static_cast<float>(whole);
  };
  const float lowest_foot =
      static_cast<float>(bottom) - (kFootShare * static_cast<float>(bottom - top));
  const auto is_foot = [&bottoms, lowest_foot](std::size_t column) {
    return static_cast<float>(bottoms[column]) >= lowest_foot;
  };
  std::size_t first = width;
  std::size_t last = 0;
  for (std::size_t column = 0; column < width; ++column) {
    if (is_foot(column)) {
      first = std::min(first, column);
      last = std::max(last, column);
    }
  }
  // LE PREMIER ET LE DERNIER TIERS de l'assise : au milieu, des pieds serrés se mêlent.
  const std::size_t third = std::max<std::size_t>((last + 1 - first) / 3, 1);
  // L'appui d'un côté : sa colonne la plus basse, au milieu de celles qui l'égalent.
  const auto support = [&](std::size_t from, std::size_t to) {
    std::size_t low = 0;
    for (std::size_t column = from; column < to; ++column) {
      low = std::max(low, bottoms[column]);
    }
    std::size_t sum = 0;
    std::size_t count = 0;
    for (std::size_t column = from; column < to; ++column) {
      if (bottoms[column] == low) {
        sum += column;
        ++count;
      }
    }
    return glm::vec2(
        (static_cast<float>(sum) / static_cast<float>(std::max<std::size_t>(count, 1)) + 0.5F) /
            static_cast<float>(width),
        share(low, height));
  };
  ImageContacts contacts{.top = share(top, height), .bottom = share(bottom, height)};
  contacts.left = support(first, first + third);
  contacts.right = support(last + 1 - third, last + 1);
  if (contacts.right.x - contacts.left.x < kLeastStance) {
    const glm::vec2 only = contacts.left.y > contacts.right.y ? contacts.left : contacts.right;
    contacts.left = only;
    contacts.right = only;
  }
  return contacts;
}

BodyContacts ContactsOnQuad(const ImageContacts& image, const SpriteQuad& quad) {
  // Les coins vont du haut à gauche, dans le sens des aiguilles. Le miroir échange les
  // abscisses de l'image, il ne déplace pas le quad.
  const auto place = [&quad](glm::vec2 at) {
    const float across = quad.mirrored ? 1.0F - at.x : at.x;
    return glm::mix(glm::mix(quad.corners[0], quad.corners[1], across),
                    glm::mix(quad.corners[3], quad.corners[2], across), at.y);
  };
  BodyContacts body{
      .top = place({0.5F, image.top}).y, .left = place(image.left), .right = place(image.right)};
  body.left.y -= kOutlinePixels;
  body.right.y -= kOutlinePixels;
  if (body.left.x > body.right.x) {
    std::swap(body.left, body.right);
  }
  // Le plus bas peut être entre les deux.
  body.bottom =
      std::max({place({0.5F, image.bottom}).y - kOutlinePixels, body.left.y, body.right.y});
  return body;
}

bool BodyContacts::slanted() const { return std::abs(left.y - right.y) >= 1.0F; }

BodyContacts BodyContacts::Stretched(glm::vec2 stretch) const {
  return {.top = top * stretch.y,
          .bottom = bottom * stretch.y,
          .left = left * stretch,
          .right = right * stretch};
}

float BodyContacts::DropAt(glm::vec2 point) const {
  const float stance = right.x - left.x;
  const float bent = (bottom - top) * kBentShare;
  if (stance <= 0.0F || bent <= 0.0F) {
    return 0.0F;
  }
  const float across =
      glm::smoothstep(kLeftFootEnds, kRightFootStarts, (point.x - left.x) / stance);
  const float line = std::lerp(left.y, right.y, across);
  const float knee = bottom - bent;
  const float ankle = line - (bottom - top) * kFootHeightShare;
  const float near_ground = std::clamp((point.y - knee) / std::max(ankle - knee, 1.0F), 0.0F, 1.0F);
  return 2.0F * (bottom - line) * near_ground;
}

}  // namespace ro::render
