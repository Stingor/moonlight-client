#include "ro/render/bloom.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string_view>

namespace ro::render {
namespace {

using namespace bloom;

// Le nuanceur lit chaque niveau par son nom : un tableau d'échantillonneurs ne
// s'indexe en GLSL 3.30 que par une constante.
static_assert(kLevelCount == 3, "BloomHaloAt somme trois niveaux nommés");

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kBloomBody = R"GLSL(
uniform sampler2D u_level0;
uniform sampler2D u_level1;
uniform sampler2D u_level2;
uniform float u_strength;

vec3 BloomFetch(sampler2D source, ivec2 texel) {
    return texelFetch(source, clamp(texel, ivec2(0), textureSize(source, 0) - ivec2(1)), 0).rgb;
}

// La moyenne des quatre texels que couvre un texel de la moitié.
vec3 BloomReducedAt(sampler2D source, ivec2 pixel) {
    ivec2 base = pixel * 2;
    return 0.25 * (BloomFetch(source, base) + BloomFetch(source, base + ivec2(1, 0)) +
                   BloomFetch(source, base + ivec2(0, 1)) + BloomFetch(source, base + ivec2(1, 1)));
}

vec3 BloomBlurredAt(sampler2D source, ivec2 pixel, ivec2 step) {
    vec3 sum = kBlurWeights[0] * BloomFetch(source, pixel);
    for (int reach = 1; reach <= kBlurReach; ++reach) {
        sum += kBlurWeights[reach] *
               (BloomFetch(source, pixel + reach * step) + BloomFetch(source, pixel - reach * step));
    }
    return sum;
}

// ⚠ LES NIVEAUX SE LISENT EN FILTRAGE LINÉAIRE : c'est ce qui les agrandit sans
// marches.
vec3 BloomHaloAt(vec2 uv) {
    vec3 halo = kLevelWeights[0] * texture(u_level0, uv).rgb +
                kLevelWeights[1] * texture(u_level1, uv).rgb +
                kLevelWeights[2] * texture(u_level2, uv).rgb;
    return halo * u_strength * kFullStrengthGain;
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

glm::vec3 Fetch(const GlowImage& image, glm::ivec2 texel) {
  const glm::ivec2 kept =
      glm::clamp(texel, glm::ivec2(0), glm::ivec2(image.width - 1, image.height - 1));
  return image.texels[static_cast<std::size_t>(kept.y) * static_cast<std::size_t>(image.width) +
                      static_cast<std::size_t>(kept.x)];
}

GlowImage Blank(int width, int height) {
  GlowImage image{.width = width, .height = height, .texels = {}};
  image.texels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
  return image;
}

void Put(GlowImage& image, int column, int row, const glm::vec3& value) {
  image.texels[static_cast<std::size_t>(row) * static_cast<std::size_t>(image.width) +
               static_cast<std::size_t>(column)] = value;
}

constexpr float kQuarter = 0.25F;

GlowImage Reduced(const GlowImage& source) {
  GlowImage reduced = Blank(std::max(1, source.width / 2), std::max(1, source.height / 2));
  for (int row = 0; row < reduced.height; ++row) {
    for (int column = 0; column < reduced.width; ++column) {
      const glm::ivec2 base(column * 2, row * 2);
      Put(reduced, column, row,
          kQuarter *
              (Fetch(source, base) + Fetch(source, base + glm::ivec2(1, 0)) +
               Fetch(source, base + glm::ivec2(0, 1)) + Fetch(source, base + glm::ivec2(1, 1))));
    }
  }
  return reduced;
}

GlowImage Blurred(const GlowImage& source, glm::ivec2 step) {
  GlowImage blurred = Blank(source.width, source.height);
  for (int row = 0; row < source.height; ++row) {
    for (int column = 0; column < source.width; ++column) {
      const glm::ivec2 pixel(column, row);
      glm::vec3 sum = kBlurWeights[0] * Fetch(source, pixel);
      for (int reach = 1; reach <= kBlurReach; ++reach) {
        sum += kBlurWeights[static_cast<std::size_t>(reach)] *
               (Fetch(source, pixel + reach * step) + Fetch(source, pixel - reach * step));
      }
      Put(blurred, column, row, sum);
    }
  }
  return blurred;
}

// Le filtrage linéaire d'une texture bornée à ses bords.
glm::vec3 Sampled(const GlowImage& image, glm::vec2 uv) {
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

}  // namespace

std::string BloomGlsl() {
  std::string text;
  text += std::format("const int kBlurReach = {};\n", kBlurReach);
  text += std::format("const float kFullStrengthGain = {};\n", Glsl(kFullStrengthGain));
  text += GlslArray("kLevelWeights", kLevelWeights);
  text += GlslArray("kBlurWeights", kBlurWeights);
  text += kBloomBody;
  return text;
}

GlowImage BloomReference(const GlowImage& glow, float strength) {
  std::array<GlowImage, kLevelCount> levels;
  const GlowImage* source = &glow;
  for (GlowImage& level : levels) {
    level = Blurred(Blurred(Reduced(*source), glm::ivec2(1, 0)), glm::ivec2(0, 1));
    source = &level;
  }
  GlowImage halo = Blank(glow.width, glow.height);
  const glm::vec2 size(static_cast<float>(glow.width), static_cast<float>(glow.height));
  for (int row = 0; row < glow.height; ++row) {
    for (int column = 0; column < glow.width; ++column) {
      const glm::vec2 uv =
          (glm::vec2(static_cast<float>(column), static_cast<float>(row)) + 0.5F) / size;
      glm::vec3 sum(0.0F);
      for (std::size_t rank = 0; rank < levels.size(); ++rank) {
        sum += kLevelWeights[rank] * Sampled(levels[rank], uv);
      }
      Put(halo, column, row, sum * strength * kFullStrengthGain);
    }
  }
  return halo;
}

}  // namespace ro::render
