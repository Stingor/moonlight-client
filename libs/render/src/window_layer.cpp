// Voir l'en-tête.

#include "ro/render/window_layer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "ro/render/actor_sprite.h"

namespace ro::render {
namespace {

constexpr std::size_t kChannelsPerPixel = 4;
constexpr std::size_t kAlphaChannel = 3;
constexpr float kChannelMax = 255.0F;

// La version de .act (majeure × 10 + mineure) à partir de laquelle le jeu range
// chaque calque par son COIN haut-gauche et non plus par son centre.
constexpr std::int32_t kLayerCornerVersion = 20;
// Au-delà, un coin ne tient plus dans l'entier du jeu, ou sa différence avec un
// autre déborderait : le calque sort de la fenêtre.
constexpr float kMostCornerMagnitude = 1073741824.0F;

// Le coin d'un calque le long d'un axe : son écart, moins la MOITIÉ ARRONDIE
// VERS LE HAUT de sa taille mise à l'échelle, le tout ramené à l'échelle un et
// tronqué vers zéro. Vide pour une échelle nulle, ou un coin hors de portée.
std::optional<std::int32_t> CornerAlong(float offset, std::int32_t size, float scale) noexcept {
  if (scale == 0.0F) {
    return std::nullopt;
  }
  const std::int32_t half_up = size % 2 + size / 2;
  const float corner = (offset - static_cast<float>(half_up) * scale) / scale;
  if (!(std::fabs(corner) < kMostCornerMagnitude)) {
    return std::nullopt;
  }
  return static_cast<std::int32_t>(corner);
}

}  // namespace

std::optional<WindowLayerCorner> LayerCornerOf(const formats::ActLayer& layer,
                                               std::int32_t act_version, std::int32_t image_width,
                                               std::int32_t image_height) noexcept {
  if (act_version < kLayerCornerVersion) {
    return WindowLayerCorner{static_cast<std::int32_t>(layer.offset_x),
                             static_cast<std::int32_t>(layer.offset_y)};
  }
  const std::int32_t width = layer.declared_width.value_or(image_width);
  const std::int32_t height = layer.declared_height.value_or(image_height);
  const std::optional<std::int32_t> x = CornerAlong(layer.offset_x, width, layer.scale_x);
  const std::optional<std::int32_t> y = CornerAlong(layer.offset_y, height, layer.scale_y);
  if (!x.has_value() || !y.has_value()) {
    return std::nullopt;
  }
  return WindowLayerCorner{*x, *y};
}

void BlitLayerImage(formats::Image& into, const formats::Image& source, std::int32_t left,
                    std::int32_t top, bool mirrored) {
  const std::int32_t first_column = std::max(0, -left);
  const std::int32_t end_column = std::min(source.width, into.width - left);
  for (std::int32_t row = 0; row < source.height; ++row) {
    const std::int32_t y = top + row;
    if (y < 0 || y >= into.height) {
      continue;
    }
    for (std::int32_t column = first_column; column < end_column; ++column) {
      const std::int32_t x = left + column;
      const std::int32_t read_column = mirrored ? first_column + end_column - 1 - column : column;
      const std::size_t from =
          (static_cast<std::size_t>(row) * static_cast<std::size_t>(source.width) +
           static_cast<std::size_t>(read_column)) *
          kChannelsPerPixel;
      const std::size_t to = (static_cast<std::size_t>(y) * static_cast<std::size_t>(into.width) +
                              static_cast<std::size_t>(x)) *
                             kChannelsPerPixel;
      const float alpha = static_cast<float>(source.pixels[from + kAlphaChannel]) / kChannelMax;
      if (alpha <= 0.0F) {
        continue;
      }
      for (std::size_t channel = 0; channel < kAlphaChannel; ++channel) {
        const float colour = static_cast<float>(source.pixels[from + channel]);
        const float below = static_cast<float>(into.pixels[to + channel]);
        into.pixels[to + channel] =
            static_cast<std::uint8_t>(std::lround(colour * alpha + below * (1.0F - alpha)));
      }
      const float below_alpha = static_cast<float>(into.pixels[to + kAlphaChannel]) / kChannelMax;
      into.pixels[to + kAlphaChannel] = static_cast<std::uint8_t>(
          std::lround((alpha + below_alpha * (1.0F - alpha)) * kChannelMax));
    }
  }
}

std::vector<formats::Image> ComposeWindowAction(const formats::SprSprite& sprite,
                                                const formats::ActAnimation& animation,
                                                std::size_t action_index, std::int32_t width,
                                                std::int32_t height) {
  std::vector<formats::Image> composed;
  if (action_index >= animation.actions().size() || width <= 0 || height <= 0) {
    return composed;
  }
  const formats::ActAction& action = animation.actions()[action_index];
  composed.reserve(action.frames.size());
  for (const formats::ActFrame& frame : action.frames) {
    formats::Image canvas;
    canvas.width = width;
    canvas.height = height;
    canvas.pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * kChannelsPerPixel, 0);
    for (const formats::ActLayer& layer : frame.layers) {
      if (layer.frame_index < 0) {
        continue;
      }
      const formats::Image source =
          ResolveImage(SpriteImageKey{&sprite, nullptr, layer.section, layer.frame_index});
      if (source.empty()) {
        continue;
      }
      const std::optional<WindowLayerCorner> corner =
          LayerCornerOf(layer, animation.version(), source.width, source.height);
      if (!corner.has_value()) {
        continue;
      }
      BlitLayerImage(canvas, source, width / 2 + corner->x, height / 2 + corner->y, layer.mirrored);
    }
    composed.push_back(std::move(canvas));
  }
  return composed;
}

}  // namespace ro::render
