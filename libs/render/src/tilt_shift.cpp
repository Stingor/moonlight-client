#include "ro/render/tilt_shift.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string_view>

namespace ro::render {
namespace {

using namespace tilt_shift;

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kTiltShiftBody = R"GLSL(
uniform sampler2D u_source;
uniform vec2 u_size;
uniform float u_strength;

float TiltShiftRadius(float row_share) {
    float away = abs(row_share - kFocusRow);
    return u_strength * kFullRadiusShare * u_size.y *
           smoothstep(kSharpHalfBand, kSharpHalfBand + kRampShare, away);
}

// ⚠ L'IMAGE SE LIT EN FILTRAGE LINÉAIRE : les lectures tombent entre les pixels.
vec3 TiltShiftBlurredAt(vec2 pixel, vec2 axis) {
    vec2 uv = pixel / u_size;
    float spacing = TiltShiftRadius(uv.y) / float(kTapReach);
    vec3 sum = kTapWeights[0] * texture(u_source, uv).rgb;
    for (int reach = 1; reach <= kTapReach; ++reach) {
        vec2 offset = axis * (float(reach) * spacing) / u_size;
        sum += kTapWeights[reach] *
               (texture(u_source, uv + offset).rgb + texture(u_source, uv - offset).rgb);
    }
    return sum;
}
)GLSL";

std::string Glsl(float value) { return std::format("{:#.9g}", value); }

template <std::size_t kCount>
std::string GlslArray(std::string_view name, const std::array<float, kCount>& values) {
  std::string listed;
  for (const float value : values) {
    listed += (listed.empty() ? "" : ", ") + Glsl(value);
  }
  return std::format("const float {}[{}] = float[{}]({});\n", name, kCount, kCount, listed);
}

// ---- Le témoin ----

float SmoothStep(float low, float high, float value) {
  const float share = std::clamp((value - low) / (high - low), 0.0F, 1.0F);
  return share * share * (3.0F - 2.0F * share);
}

glm::vec3 Fetch(const TiltShiftImage& image, glm::ivec2 texel) {
  const glm::ivec2 kept =
      glm::clamp(texel, glm::ivec2(0), glm::ivec2(image.width - 1, image.height - 1));
  return image.texels[static_cast<std::size_t>(kept.y) * static_cast<std::size_t>(image.width) +
                      static_cast<std::size_t>(kept.x)];
}

// Le filtrage linéaire d'une texture bornée à ses bords.
glm::vec3 Sampled(const TiltShiftImage& image, glm::vec2 uv) {
  const glm::vec2 at =
      uv * glm::vec2(static_cast<float>(image.width), static_cast<float>(image.height)) - 0.5F;
  const glm::vec2 base = glm::floor(at);
  const glm::vec2 share = at - base;
  const glm::ivec2 origin(base);
  const glm::vec3 low =
      glm::mix(Fetch(image, origin), Fetch(image, origin + glm::ivec2(1, 0)), share.x);
  const glm::vec3 high = glm::mix(Fetch(image, origin + glm::ivec2(0, 1)),
                                  Fetch(image, origin + glm::ivec2(1, 1)), share.x);
  return glm::mix(low, high, share.y);
}

TiltShiftImage Blurred(const TiltShiftImage& source, glm::vec2 axis, float strength) {
  TiltShiftImage blurred{.width = source.width, .height = source.height, .texels = {}};
  blurred.texels.resize(source.texels.size());
  const glm::vec2 size(static_cast<float>(source.width), static_cast<float>(source.height));
  for (int row = 0; row < source.height; ++row) {
    for (int column = 0; column < source.width; ++column) {
      const glm::vec2 uv =
          (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + 0.5F) / size;
      const float spacing =
          TiltShiftRadiusPixels(uv.y, size.y, strength) / static_cast<float>(kTapReach);
      glm::vec3 sum = kTapWeights[0] * Sampled(source, uv);
      for (int reach = 1; reach <= kTapReach; ++reach) {
        const glm::vec2 offset = axis * (static_cast<float>(reach) * spacing) / size;
        sum += kTapWeights[static_cast<std::size_t>(reach)] *
               (Sampled(source, uv + offset) + Sampled(source, uv - offset));
      }
      blurred.texels[static_cast<std::size_t>(row) * static_cast<std::size_t>(source.width) +
                     static_cast<std::size_t>(column)] = sum;
    }
  }
  return blurred;
}

}  // namespace

std::string TiltShiftGlsl() {
  std::string text;
  text += std::format("const float kFocusRow = {};\n", Glsl(kFocusRow));
  text += std::format("const float kSharpHalfBand = {};\n", Glsl(kSharpHalfBand));
  text += std::format("const float kRampShare = {};\n", Glsl(kRampShare));
  text += std::format("const float kFullRadiusShare = {};\n", Glsl(kFullRadiusShare));
  text += std::format("const int kTapReach = {};\n", kTapReach);
  text += GlslArray("kTapWeights", kTapWeights);
  text += kTiltShiftBody;
  return text;
}

float TiltShiftRadiusPixels(float row_share, float height_pixels, float strength) {
  const float away = std::abs(row_share - kFocusRow);
  return strength * kFullRadiusShare * height_pixels *
         SmoothStep(kSharpHalfBand, kSharpHalfBand + kRampShare, away);
}

TiltShiftImage TiltShiftReference(const TiltShiftImage& image, float strength) {
  return Blurred(Blurred(image, glm::vec2(1.0F, 0.0F), strength), glm::vec2(0.0F, 1.0F), strength);
}

}  // namespace ro::render
