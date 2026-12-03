#include "ro/render/ambient_occlusion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string_view>

#include <glm/gtc/constants.hpp>

namespace ro::render {
namespace {

using namespace ambient_occlusion;

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kOcclusionBody = R"GLSL(
uniform sampler2D u_depth;
uniform mat4 u_projection;
uniform mat4 u_inverse_projection;
uniform float u_strength;

ivec2 OcclusionClamp(ivec2 texel) {
    return clamp(texel, ivec2(0), textureSize(u_depth, 0) - ivec2(1));
}

float OcclusionDepth(ivec2 texel) {
    return texelFetch(u_depth, OcclusionClamp(texel), 0).r;
}

// Le point de l'espace de la caméra qu'un pixel montre.
vec3 OcclusionViewPosition(ivec2 texel) {
    vec2 uv = (vec2(OcclusionClamp(texel)) + 0.5) / vec2(textureSize(u_depth, 0));
    vec4 clip = vec4(uv * 2.0 - 1.0, OcclusionDepth(texel) * 2.0 - 1.0, 1.0);
    vec4 view = u_inverse_projection * clip;
    return view.xyz / view.w;
}

float OcclusionAt(ivec2 pixel) {
    if (u_strength <= 0.0 || OcclusionDepth(pixel) >= kSkyDepth) {
        return 1.0;
    }
    vec3 center = OcclusionViewPosition(pixel);
    vec3 left = OcclusionViewPosition(pixel - ivec2(1, 0));
    vec3 right = OcclusionViewPosition(pixel + ivec2(1, 0));
    vec3 below = OcclusionViewPosition(pixel - ivec2(0, 1));
    vec3 above = OcclusionViewPosition(pixel + ivec2(0, 1));
    // LA NORMALE SE LIT DU CÔTÉ OÙ LA PROFONDEUR CHANGE LE MOINS : au bord d'un
    // mur, le voisin d'au-delà appartient à une autre surface.
    vec3 along_x = abs(right.z - center.z) < abs(center.z - left.z) ? right - center
                                                                     : center - left;
    vec3 along_y = abs(above.z - center.z) < abs(center.z - below.z) ? above - center
                                                                      : center - below;
    // ⚠ AU BORD DE L'IMAGE, un voisin borné est le pixel lui-même : sans
    // normale, rien ne s'y occulte.
    if (dot(along_x, along_x) <= 0.0 || dot(along_y, along_y) <= 0.0) {
        return 1.0;
    }
    vec3 normal = normalize(cross(along_x, along_y));
    // LA MARGE GRANDIT AVEC LE PIXEL : un point d'essai se compare à la
    // surface vue au centre de son pixel, qui s'en écarte d'autant que la
    // profondeur change d'un pixel au suivant.
    float bias = kBiasUnits + abs(along_x.z) + abs(along_y.z);

    // Deux axes perpendiculaires à la normale, sans cas particulier.
    float side = normal.z >= 0.0 ? 1.0 : -1.0;
    float scale = -1.0 / (side + normal.z);
    float shear = normal.x * normal.y * scale;
    vec3 first = vec3(1.0 + side * normal.x * normal.x * scale, side * shear, -side * normal.x);
    vec3 second = vec3(shear, side + normal.y * normal.y * scale, -normal.y);
    int order = kNoiseOrder[(pixel.y % kNoiseSide) * kNoiseSide + pixel.x % kNoiseSide];
    float angle = (float(order) + 0.5) * kNoiseAngleStep;
    vec3 tangent = cos(angle) * first + sin(angle) * second;
    vec3 bitangent = cross(normal, tangent);

    float occluded = 0.0;
    for (int rank = 0; rank < kSampleCount; ++rank) {
        vec3 offset = kOcclusionKernel[rank];
        vec3 probe = center + kRadiusUnits * (offset.x * tangent + offset.y * bitangent +
                                              offset.z * normal);
        vec4 clip = u_projection * vec4(probe, 1.0);
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) {
            continue;
        }
        ivec2 texel = ivec2(floor(uv * vec2(textureSize(u_depth, 0))));
        if (OcclusionDepth(texel) >= kSkyDepth) {
            continue;
        }
        float surface = OcclusionViewPosition(texel).z;
        // ⚠ UNE SURFACE BIEN PLUS PROCHE N'OCCULTE PAS : c'est un objet devant,
        // pas un voisin. Son poids tombe avec la distance au-delà du rayon.
        if (surface >= probe.z + bias) {
            occluded += smoothstep(0.0, 1.0, kRadiusUnits / max(abs(center.z - surface), bias));
        }
    }
    return 1.0 - u_strength * occluded / float(kSampleCount);
}

// LE FLOU qui efface le motif tournant : la moyenne d'un carré de la taille du
// motif, sans les pixels d'une autre profondeur.
float OcclusionBlurAt(sampler2D occlusion, ivec2 pixel) {
    float center = OcclusionViewPosition(pixel).z;
    float sum = 0.0;
    float count = 0.0;
    for (int dy = -kBlurReach; dy < kNoiseSide - kBlurReach; ++dy) {
        for (int dx = -kBlurReach; dx < kNoiseSide - kBlurReach; ++dx) {
            ivec2 at = OcclusionClamp(pixel + ivec2(dx, dy));
            if (abs(OcclusionViewPosition(at).z - center) <= kBlurDepthUnits) {
                sum += texelFetch(occlusion, at, 0).r;
                count += 1.0;
            }
        }
    }
    return sum / max(count, 1.0);
}
)GLSL";

// Le pas de la rotation du motif : un tour en autant de rangs que le motif en compte.
constexpr float kNoiseAngleStep =
    glm::two_pi<float>() / static_cast<float>(kNoiseSide * kNoiseSide);
// Le flou commence à ce rang avant le pixel : le carré de quatre en couvre
// deux avant et un après.
constexpr int kBlurReach = kNoiseSide / 2;
// L'angle d'or, qui répartit les directions sans qu'aucune ne s'aligne.
const float kGoldenAngle = glm::pi<float>() * (3.0F - std::sqrt(5.0F));

std::string Glsl(float value) { return std::format("{:#.9g}", value); }

std::string Glsl(const glm::vec3& value) {
  return std::format("vec3({}, {}, {})", Glsl(value.x), Glsl(value.y), Glsl(value.z));
}

// ---- Le témoin ----

glm::ivec2 Clamp(const DepthImage& depth, glm::ivec2 texel) {
  return glm::clamp(texel, glm::ivec2(0), glm::ivec2(depth.width - 1, depth.height - 1));
}

float Depth(const DepthImage& depth, glm::ivec2 texel) {
  const glm::ivec2 kept = Clamp(depth, texel);
  return depth.depths[static_cast<std::size_t>(kept.y) * static_cast<std::size_t>(depth.width) +
                      static_cast<std::size_t>(kept.x)];
}

glm::vec3 ViewPosition(const DepthImage& depth, const glm::mat4& inverse_projection,
                       glm::ivec2 texel) {
  const glm::vec2 uv = (glm::vec2(Clamp(depth, texel)) + 0.5F) /
                       glm::vec2(static_cast<float>(depth.width), static_cast<float>(depth.height));
  const glm::vec4 clip(uv * 2.0F - 1.0F, Depth(depth, texel) * 2.0F - 1.0F, 1.0F);
  const glm::vec4 view = inverse_projection * clip;
  return glm::vec3(view) / view.w;
}

}  // namespace

std::array<glm::vec3, kSampleCount> OcclusionKernel() {
  std::array<glm::vec3, kSampleCount> kernel{};
  const auto count = static_cast<float>(kSampleCount);
  for (int rank = 0; rank < kSampleCount; ++rank) {
    const float height_share = (static_cast<float>(rank) + 0.5F) / count;
    const float spread = std::sqrt(height_share);
    const float angle = static_cast<float>(rank) * kGoldenAngle;
    const glm::vec3 direction(spread * std::cos(angle), spread * std::sin(angle),
                              std::sqrt(1.0F - height_share));
    const float length_share =
        (static_cast<float>((rank * kLengthStride) % kSampleCount) + 0.5F) / count;
    kernel[static_cast<std::size_t>(rank)] =
        direction * glm::mix(kNearestSampleShare, 1.0F, length_share * length_share);
  }
  return kernel;
}

std::string AmbientOcclusionGlsl() {
  std::string text;
  const auto line = [&text](std::string_view type, std::string_view name,
                            const std::string& value) {
    text += std::format("const {} {} = {};\n", type, name, value);
  };
  line("int", "kSampleCount", std::to_string(kSampleCount));
  line("float", "kRadiusUnits", Glsl(kRadiusUnits));
  line("float", "kBiasUnits", Glsl(kBiasUnits));
  line("int", "kNoiseSide", std::to_string(kNoiseSide));
  line("float", "kNoiseAngleStep", Glsl(kNoiseAngleStep));
  line("int", "kBlurReach", std::to_string(kBlurReach));
  line("float", "kBlurDepthUnits", Glsl(kBlurDepthUnits));
  line("float", "kSkyDepth", Glsl(kSkyDepth));
  std::string order;
  for (const int rank : kNoiseOrder) {
    order += (order.empty() ? "" : ", ") + std::to_string(rank);
  }
  text += std::format("const int kNoiseOrder[{}] = int[{}]({});\n", kNoiseOrder.size(),
                      kNoiseOrder.size(), order);
  std::string kernel;
  for (const glm::vec3& offset : OcclusionKernel()) {
    kernel += (kernel.empty() ? "" : ", ") + Glsl(offset);
  }
  text += std::format("const vec3 kOcclusionKernel[{}] = vec3[{}]({});\n", kSampleCount,
                      kSampleCount, kernel);
  text += kOcclusionBody;
  return text;
}

float OcclusionReference(const DepthImage& depth, glm::ivec2 pixel, const glm::mat4& projection,
                         float strength) {
  if (strength <= 0.0F || Depth(depth, pixel) >= kSkyDepth) {
    return 1.0F;
  }
  const glm::mat4 inverse_projection = glm::inverse(projection);
  const auto at = [&depth, &inverse_projection](glm::ivec2 texel) {
    return ViewPosition(depth, inverse_projection, texel);
  };
  const glm::vec3 center = at(pixel);
  const glm::vec3 left = at(pixel - glm::ivec2(1, 0));
  const glm::vec3 right = at(pixel + glm::ivec2(1, 0));
  const glm::vec3 below = at(pixel - glm::ivec2(0, 1));
  const glm::vec3 above = at(pixel + glm::ivec2(0, 1));
  const glm::vec3 along_x =
      std::abs(right.z - center.z) < std::abs(center.z - left.z) ? right - center : center - left;
  const glm::vec3 along_y =
      std::abs(above.z - center.z) < std::abs(center.z - below.z) ? above - center : center - below;
  if (glm::dot(along_x, along_x) <= 0.0F || glm::dot(along_y, along_y) <= 0.0F) {
    return 1.0F;
  }
  const glm::vec3 normal = glm::normalize(glm::cross(along_x, along_y));
  const float bias = kBiasUnits + std::abs(along_x.z) + std::abs(along_y.z);

  const float side = normal.z >= 0.0F ? 1.0F : -1.0F;
  const float scale = -1.0F / (side + normal.z);
  const float shear = normal.x * normal.y * scale;
  const glm::vec3 first(1.0F + side * normal.x * normal.x * scale, side * shear, -side * normal.x);
  const glm::vec3 second(shear, side + normal.y * normal.y * scale, -normal.y);
  const int order = kNoiseOrder[static_cast<std::size_t>((pixel.y % kNoiseSide) * kNoiseSide +
                                                         pixel.x % kNoiseSide)];
  const float angle = (static_cast<float>(order) + 0.5F) * kNoiseAngleStep;
  const glm::vec3 tangent = std::cos(angle) * first + std::sin(angle) * second;
  const glm::vec3 bitangent = glm::cross(normal, tangent);

  const glm::vec2 size(static_cast<float>(depth.width), static_cast<float>(depth.height));
  float occluded = 0.0F;
  for (const glm::vec3& offset : OcclusionKernel()) {
    const glm::vec3 probe =
        center + kRadiusUnits * (offset.x * tangent + offset.y * bitangent + offset.z * normal);
    const glm::vec4 clip = projection * glm::vec4(probe, 1.0F);
    const glm::vec2 uv = glm::vec2(clip) / clip.w * 0.5F + 0.5F;
    if (uv.x < 0.0F || uv.y < 0.0F || uv.x >= 1.0F || uv.y >= 1.0F) {
      continue;
    }
    const glm::ivec2 texel(glm::floor(uv * size));
    if (Depth(depth, texel) >= kSkyDepth) {
      continue;
    }
    const float surface = at(texel).z;
    if (surface >= probe.z + bias) {
      occluded +=
          glm::smoothstep(0.0F, 1.0F, kRadiusUnits / std::max(std::abs(center.z - surface), bias));
    }
  }
  return 1.0F - strength * occluded / static_cast<float>(kSampleCount);
}

}  // namespace ro::render
