#include "ro/render/texel_smoothing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string_view>

namespace ro::render {
namespace {

using namespace texel_smoothing;

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kSmoothingBody = R"GLSL(
vec3 SmoothingYuv(vec4 color) {
    vec3 shown = color.rgb * color.a;
    return vec3(dot(shown, kLuma), dot(shown, kBlueChroma), dot(shown, kRedChroma));
}

float SmoothingDistance(vec4 left, vec4 right) {
    vec3 delta = abs(SmoothingYuv(left) - SmoothingYuv(right));
    return kLumaWeight * delta.x + kBlueChromaWeight * delta.y + kRedChromaWeight * delta.z +
           kAlphaWeight * abs(left.a - right.a);
}

// ⚠ PAS DE `%` SUR UN ENTIER NÉGATIF : GLSL n'en dit pas le résultat.
vec4 SmoothingFetch(sampler2D source, ivec2 at, ivec2 size) {
    ivec2 kept = u_smoothing_edges == kRepeatedEdges
                     ? at - size * ivec2(floor(vec2(at) / vec2(size)))
                     : clamp(at, ivec2(0), size - ivec2(1));
    return texelFetch(source, kept, 0);
}

// La part d'un pixel au-delà de la droite `line = 0.5`, quand `line` gagne
// `spread` d'un pixel à l'autre : un bord adouci sur un pixel.
float SmoothingCoverage(float line, float spread) {
    return clamp((line - 0.5) / max(spread, kSmallestFootprint) + 0.5, 0.0, 1.0);
}

vec4 SmoothedTexel(sampler2D source, vec2 uv) {
    vec4 filtered = texture(source, uv);
    ivec2 size = textureSize(source, 0);
    vec2 at = uv * vec2(size);
    // ⚠ HORS DE TOUTE BRANCHE : une dérivée n'a de sens que si les pixels
    // voisins l'ont calculée aussi.
    vec2 footprint = max(fwidth(at), vec2(kSmallestFootprint));
    if (u_smoothing <= 0.0) {
        return filtered;
    }
    float magnification = 1.0 / max(footprint.x, footprint.y);
    float weight = u_smoothing * smoothstep(kOnsetMagnification, kFullMagnification, magnification);
    if (weight <= 0.0) {
        return filtered;
    }

    ivec2 center = ivec2(floor(at));
    vec2 offset = fract(at) - vec2(0.5);
    ivec2 across = ivec2(offset.x < 0.0 ? -1 : 1, 0);
    ivec2 along = ivec2(0, offset.y < 0.0 ? -1 : 1);
    vec2 corner = abs(offset);

    vec4 e = SmoothingFetch(source, center, size);
    vec4 f = SmoothingFetch(source, center + across, size);
    vec4 h = SmoothingFetch(source, center + along, size);
    vec4 i = SmoothingFetch(source, center + across + along, size);
    vec4 b = SmoothingFetch(source, center - along, size);
    vec4 d = SmoothingFetch(source, center - across, size);
    vec4 c = SmoothingFetch(source, center + across - along, size);
    vec4 g = SmoothingFetch(source, center - across + along, size);
    vec4 f4 = SmoothingFetch(source, center + 2 * across + along, size);
    vec4 h5 = SmoothingFetch(source, center + across + 2 * along, size);
    vec4 i4 = SmoothingFetch(source, center + 2 * across, size);
    vec4 i5 = SmoothingFetch(source, center + 2 * along, size);

    float e_f = SmoothingDistance(e, f);
    float e_h = SmoothingDistance(e, h);
    vec4 smoothed = e;
    if (e_f > kSameColorDistance && e_h > kSameColorDistance) {
        float along_edge = SmoothingDistance(e, c) + SmoothingDistance(e, g) +
                           SmoothingDistance(i, f4) + SmoothingDistance(i, h5) +
                           kEdgeDiagonalWeight * SmoothingDistance(h, f);
        float across_edge = SmoothingDistance(h, d) + SmoothingDistance(h, i5) +
                            SmoothingDistance(f, i4) + SmoothingDistance(f, b) +
                            kEdgeDiagonalWeight * SmoothingDistance(e, i);
        if (along_edge < across_edge) {
            vec4 neighbor = e_f <= e_h ? f : h;
            float coverage = SmoothingCoverage(corner.x + corner.y, footprint.x + footprint.y);
            float f_g = SmoothingDistance(f, g);
            float h_c = SmoothingDistance(h, c);
            if (kSlopeRatio * f_g <= h_c && SmoothingDistance(e, g) > kSameColorDistance &&
                SmoothingDistance(d, g) > kSameColorDistance) {
                coverage = max(coverage, SmoothingCoverage(corner.x + kSlopedLineGain * corner.y,
                                                           footprint.x + kSlopedLineGain * footprint.y));
            }
            if (kSlopeRatio * h_c <= f_g && SmoothingDistance(e, c) > kSameColorDistance &&
                SmoothingDistance(b, c) > kSameColorDistance) {
                coverage = max(coverage, SmoothingCoverage(kSlopedLineGain * corner.x + corner.y,
                                                           kSlopedLineGain * footprint.x + footprint.y));
            }
            smoothed = mix(e, neighbor, coverage);
        }
    }
    return mix(filtered, smoothed, weight);
}
)GLSL";

// Un flottant écrit pour GLSL : neuf chiffres significatifs rendent exactement
// le même flottant, et la forme `#` garde le point décimal.
std::string Glsl(float value) { return std::format("{:#.9g}", value); }

std::string Glsl(const std::array<float, 3>& value) {
  return std::format("vec3({}, {}, {})", Glsl(value[0]), Glsl(value[1]), Glsl(value[2]));
}

// ---- Le témoin ----

using Texel = glm::vec4;

constexpr float kChannelMost = 255.0F;
constexpr std::size_t kRgbaChannels = 4;

float Dot(const glm::vec3& left, const std::array<float, 3>& right) {
  return left.x * right[0] + left.y * right[1] + left.z * right[2];
}

glm::vec3 Yuv(const Texel& color) {
  const glm::vec3 shown = glm::vec3(color) * color.a;
  return {Dot(shown, kLuma), Dot(shown, kBlueChroma), Dot(shown, kRedChroma)};
}

float Distance(const Texel& left, const Texel& right) {
  const glm::vec3 delta = glm::abs(Yuv(left) - Yuv(right));
  return kLumaWeight * delta.x + kBlueChromaWeight * delta.y + kRedChromaWeight * delta.z +
         kAlphaWeight * std::abs(left.a - right.a);
}

int Kept(int at, int size, TexelEdges edges) {
  if (edges == TexelEdges::kRepeated) {
    const int turn = at % size;
    return turn < 0 ? turn + size : turn;
  }
  return std::clamp(at, 0, size - 1);
}

Texel Fetch(const formats::Image& image, glm::ivec2 at, TexelEdges edges) {
  const int column = Kept(at.x, image.width, edges);
  const int row = Kept(at.y, image.height, edges);
  const std::size_t first = (static_cast<std::size_t>(row) * static_cast<std::size_t>(image.width) +
                             static_cast<std::size_t>(column)) *
                            kRgbaChannels;
  const auto channel = [&image, first](std::size_t rank) {
    return static_cast<float>(image.pixels[first + rank]) / kChannelMost;
  };
  return {channel(0), channel(1), channel(2), channel(3)};
}

// Le filtrage linéaire, aux bords que la texture se donne.
Texel Filtered(const formats::Image& image, glm::vec2 at, TexelEdges edges) {
  const glm::vec2 from = at - glm::vec2(0.5F);
  const glm::vec2 base = glm::floor(from);
  const glm::vec2 share = from - base;
  const glm::ivec2 origin(base);
  const Texel top = glm::mix(Fetch(image, origin, edges),
                             Fetch(image, origin + glm::ivec2(1, 0), edges), share.x);
  const Texel bottom = glm::mix(Fetch(image, origin + glm::ivec2(0, 1), edges),
                                Fetch(image, origin + glm::ivec2(1, 1), edges), share.x);
  return glm::mix(top, bottom, share.y);
}

float Coverage(float line, float spread) {
  return std::clamp((line - 0.5F) / std::max(spread, kSmallestFootprint) + 0.5F, 0.0F, 1.0F);
}

}  // namespace

std::string TexelSmoothingGlsl() {
  std::string text;
  const auto line = [&text](std::string_view type, std::string_view name,
                            const std::string& value) {
    text += std::format("const {} {} = {};\n", type, name, value);
  };
  line("vec3", "kLuma", Glsl(kLuma));
  line("vec3", "kBlueChroma", Glsl(kBlueChroma));
  line("vec3", "kRedChroma", Glsl(kRedChroma));
  line("float", "kLumaWeight", Glsl(kLumaWeight));
  line("float", "kBlueChromaWeight", Glsl(kBlueChromaWeight));
  line("float", "kRedChromaWeight", Glsl(kRedChromaWeight));
  line("float", "kAlphaWeight", Glsl(kAlphaWeight));
  line("float", "kSameColorDistance", Glsl(kSameColorDistance));
  line("float", "kEdgeDiagonalWeight", Glsl(kEdgeDiagonalWeight));
  line("float", "kSlopeRatio", Glsl(kSlopeRatio));
  line("float", "kSlopedLineGain", Glsl(kSlopedLineGain));
  line("float", "kOnsetMagnification", Glsl(kOnsetMagnification));
  line("float", "kFullMagnification", Glsl(kFullMagnification));
  line("float", "kSmallestFootprint", Glsl(kSmallestFootprint));
  text += std::format("const int kRepeatedEdges = {};\n", static_cast<int>(TexelEdges::kRepeated));
  text += "uniform float u_smoothing;\nuniform int u_smoothing_edges;\n";
  text += kSmoothingBody;
  return text;
}

std::array<float, 4> SmoothedTexelReference(const formats::Image& image, glm::vec2 uv,
                                            glm::vec2 texels_per_pixel, float strength,
                                            TexelEdges edges) {
  const glm::vec2 size(static_cast<float>(image.width), static_cast<float>(image.height));
  const glm::vec2 at = uv * size;
  const Texel filtered = Filtered(image, at, edges);
  const glm::vec2 footprint = glm::max(texels_per_pixel, glm::vec2(kSmallestFootprint));
  const auto out = [](const Texel& color) {
    return std::array<float, 4>{color.r, color.g, color.b, color.a};
  };
  if (strength <= 0.0F) {
    return out(filtered);
  }
  const float magnification = 1.0F / std::max(footprint.x, footprint.y);
  const float weight =
      strength * glm::smoothstep(kOnsetMagnification, kFullMagnification, magnification);
  if (weight <= 0.0F) {
    return out(filtered);
  }
  const glm::ivec2 center(glm::floor(at));
  const glm::vec2 offset = glm::fract(at) - glm::vec2(0.5F);
  const glm::ivec2 across(offset.x < 0.0F ? -1 : 1, 0);
  const glm::ivec2 along(0, offset.y < 0.0F ? -1 : 1);
  const glm::vec2 corner = glm::abs(offset);
  constexpr int kTwice = 2;

  const Texel e = Fetch(image, center, edges);
  const Texel f = Fetch(image, center + across, edges);
  const Texel h = Fetch(image, center + along, edges);
  const Texel i = Fetch(image, center + across + along, edges);
  const Texel b = Fetch(image, center - along, edges);
  const Texel d = Fetch(image, center - across, edges);
  const Texel c = Fetch(image, center + across - along, edges);
  const Texel g = Fetch(image, center - across + along, edges);
  const Texel f4 = Fetch(image, center + kTwice * across + along, edges);
  const Texel h5 = Fetch(image, center + across + kTwice * along, edges);
  const Texel i4 = Fetch(image, center + kTwice * across, edges);
  const Texel i5 = Fetch(image, center + kTwice * along, edges);

  const float e_f = Distance(e, f);
  const float e_h = Distance(e, h);
  Texel smoothed = e;
  if (e_f > kSameColorDistance && e_h > kSameColorDistance) {
    const float along_edge = Distance(e, c) + Distance(e, g) + Distance(i, f4) + Distance(i, h5) +
                             kEdgeDiagonalWeight * Distance(h, f);
    const float across_edge = Distance(h, d) + Distance(h, i5) + Distance(f, i4) + Distance(f, b) +
                              kEdgeDiagonalWeight * Distance(e, i);
    if (along_edge < across_edge) {
      const Texel neighbor = e_f <= e_h ? f : h;
      float coverage = Coverage(corner.x + corner.y, footprint.x + footprint.y);
      const float f_g = Distance(f, g);
      const float h_c = Distance(h, c);
      if (kSlopeRatio * f_g <= h_c && Distance(e, g) > kSameColorDistance &&
          Distance(d, g) > kSameColorDistance) {
        coverage = std::max(coverage, Coverage(corner.x + kSlopedLineGain * corner.y,
                                               footprint.x + kSlopedLineGain * footprint.y));
      }
      if (kSlopeRatio * h_c <= f_g && Distance(e, c) > kSameColorDistance &&
          Distance(b, c) > kSameColorDistance) {
        coverage = std::max(coverage, Coverage(kSlopedLineGain * corner.x + corner.y,
                                               kSlopedLineGain * footprint.x + footprint.y));
      }
      smoothed = glm::mix(e, neighbor, coverage);
    }
  }
  return out(glm::mix(filtered, smoothed, weight));
}

}  // namespace ro::render
