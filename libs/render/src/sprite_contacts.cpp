#include "ro/render/sprite_contacts.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace ro::render {
namespace {

// Un texel plus transparent que cela est une marge.
constexpr std::uint8_t kSeenAlpha = 128;
constexpr std::size_t kChannels = 4;
// Une colonne est un appui si elle descend dans ce dernier quart de la hauteur peinte.
constexpr float kFootShare = 0.25F;
// De combien de rangées une semelle s'arrondit.
constexpr std::size_t kSoleCurveRows = 3;
// UNE SEMELLE : des colonnes voisines qui finissent à la même hauteur, à ces rangées près.
constexpr std::size_t kSoleRows = 2;
// Plus étroite, ce n'est pas un pied : un talon qui dépasse, une frange de cape.
constexpr std::size_t kNarrowestSole = 4;

// CHAQUE PIED SE DÉPLACE D'UN BLOC, et la jambe seule se plie : la part de la hauteur du
// corps que tient un pied, puis celle où la jambe rattrape l'écart.
constexpr float kFootHeightShare = 0.14F;
constexpr float kBentShare = 0.42F;
// Entre les deux appuis, où l'on passe d'un pied à l'autre.
constexpr float kLeftFootEnds = 0.35F;
constexpr float kRightFootStarts = 0.65F;
// Le contour sombre d'une semelle ne se voit pas sur l'eau : les deux se recouvrent.
constexpr float kOutlinePixels = 1.0F;

struct Sole {
  std::size_t first = 0;
  std::size_t last = 0;
  // La rangée qui suit la dernière peinte.
  std::size_t bottom = 0;
};

// La semelle la plus basse de ces colonnes, données par leur bas, ou rien au-dessus de
// `highest`.
std::optional<Sole> LowestSole(const std::vector<std::size_t>& bottoms, std::size_t highest) {
  for (std::size_t bottom = std::ranges::max(bottoms); bottom >= std::max<std::size_t>(highest, 1);
       --bottom) {
    const std::size_t least = bottom - std::min(bottom, kSoleRows);
    std::size_t run = 0;
    for (std::size_t column = 0; column <= bottoms.size(); ++column) {
      const bool held =
          column < bottoms.size() && bottoms[column] >= least && bottoms[column] <= bottom;
      if (held) {
        ++run;
        continue;
      }
      if (run >= kNarrowestSole) {
        return Sole{.first = column - run, .last = column - 1, .bottom = bottom};
      }
      run = 0;
    }
  }
  return std::nullopt;
}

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
  const std::size_t painted = bottom - top;
  const auto lowest_foot = static_cast<std::size_t>(static_cast<float>(bottom) -
                                                    (kFootShare * static_cast<float>(painted)));
  const std::optional<Sole> lower = LowestSole(bottoms, lowest_foot);
  ImageContacts contacts{.top = share(top, height), .bottom = share(bottom, height)};
  const auto place = [&share, width, height](const Sole& sole) {
    return glm::vec2(
        (static_cast<float>(sole.first + sole.last) * 0.5F + 0.5F) / static_cast<float>(width),
        share(sole.bottom, height));
  };
  contacts.left = contacts.right =
      lower.has_value() ? place(*lower) : glm::vec2(0.5F, contacts.bottom);
  if (!lower.has_value()) {
    return contacts;
  }
  // L'AUTRE PIED : la première semelle retirée, arrondi compris, la plus basse du reste.
  std::vector<std::size_t> others = bottoms;
  const std::size_t curved = lower->bottom - std::min(lower->bottom, 2 * kSoleRows);
  for (std::size_t column = lower->first; column < width && others[column] >= curved; ++column) {
    others[column] = 0;
  }
  for (std::size_t column = lower->first; column > 0 && others[column - 1] >= curved; --column) {
    others[column - 1] = 0;
  }
  if (const std::optional<Sole> higher = LowestSole(others, lowest_foot); higher.has_value()) {
    (higher->first < lower->first ? contacts.left : contacts.right) = place(*higher);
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
