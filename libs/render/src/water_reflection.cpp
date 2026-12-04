#include "ro/render/water_reflection.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string_view>

namespace ro::render {
namespace {

using namespace water_reflection;

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kReflectionBody = R"GLSL(
uniform float u_reflection;
uniform sampler2D u_scene_color;
uniform sampler2D u_scene_depth;
uniform mat4 u_reflect_view_projection;
uniform vec2 u_reflect_depth_terms;
uniform vec3 u_reflect_eye;

float ReflectionViewDistance(float window_depth) {
    float ndc = window_depth * 2.0 - 1.0;
    return u_reflect_depth_terms.y / (ndc + u_reflect_depth_terms.x);
}

ivec2 ReflectionTexel(vec2 uv) {
    ivec2 size = textureSize(u_scene_depth, 0);
    return clamp(ivec2(uv * vec2(size)), ivec2(0), size - ivec2(1));
}

bool ReflectionInside(vec2 uv) {
    return all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0)));
}

// De combien le point du rayon passe derrière la scène, en distance à l'œil.
float ReflectionBehind(vec4 clip, vec2 uv) {
    return clip.w - ReflectionViewDistance(texelFetch(u_scene_depth, ReflectionTexel(uv), 0).r);
}

float ReflectionEdgeFade(vec2 uv) {
    vec2 edge = min(uv, vec2(1.0) - uv);
    return clamp(min(edge.x, edge.y) / kEdgeFadeShare, 0.0, 1.0);
}

vec4 WaterReflectionAt(vec3 world) {
    if (u_reflection <= 0.0) {
        return vec4(0.0);
    }
    vec3 ray = reflect(normalize(world - u_reflect_eye), vec3(0.0, 1.0, 0.0));
    float before = 0.0;
    float travelled = 0.0;
    float step = kFirstStepUnits;
    bool was_front = true;
    vec4 start = u_reflect_view_projection * vec4(world, 1.0);
    float front_surface = start.w - ReflectionBehind(start, start.xy / start.w * 0.5 + 0.5);
    for (int march = 0; march < kMarchSteps; ++march) {
        travelled += step;
        step *= kStepGrowth;
        vec4 clip = u_reflect_view_projection * vec4(world + ray * travelled, 1.0);
        if (clip.w <= 0.0) {
            break;
        }
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (!ReflectionInside(uv)) {
            break;
        }
        float behind = ReflectionBehind(clip, uv);
        bool crossed = was_front && (behind > 0.0 || clip.w - behind > front_surface);
        float low = before;
        float high = travelled;
        bool bracketed = false;
        if (crossed) {
            for (int slice = 1; slice <= kSliceSteps && !bracketed; ++slice) {
                float at = mix(before, travelled, float(slice) / float(kSliceSteps));
                vec4 probe = u_reflect_view_projection * vec4(world + ray * at, 1.0);
                if (ReflectionBehind(probe, probe.xy / probe.w * 0.5 + 0.5) > 0.0) {
                    high = at;
                    bracketed = true;
                } else {
                    low = at;
                }
            }
        }
        if (bracketed) {
            for (int refine = 0; refine < kRefineSteps; ++refine) {
                float middle = 0.5 * (low + high);
                vec4 probe = u_reflect_view_projection * vec4(world + ray * middle, 1.0);
                vec2 probe_uv = probe.xy / probe.w * 0.5 + 0.5;
                if (ReflectionBehind(probe, probe_uv) > 0.0) {
                    high = middle;
                } else {
                    low = middle;
                }
            }
            vec4 hit = u_reflect_view_projection * vec4(world + ray * high, 1.0);
            vec2 hit_uv = hit.xy / hit.w * 0.5 + 0.5;
            float hit_behind = ReflectionBehind(hit, hit_uv);
            vec4 front = u_reflect_view_projection * vec4(world + ray * low, 1.0);
            float front_seen =
                front.w - ReflectionBehind(front, front.xy / front.w * 0.5 + 0.5);
            float reach = high - low + kHitToleranceUnits;
            if (hit_behind <= reach && front_seen - (hit.w - hit_behind) <= reach) {
                float fade =
                    ReflectionEdgeFade(hit_uv) * (1.0 - clamp(high / kFarthestUnits, 0.0, 1.0));
                return vec4(texelFetch(u_scene_color, ReflectionTexel(hit_uv), 0).rgb,
                            u_reflection * kReflectionShare * fade);
            }
        }
        was_front = behind <= 0.0;
        if (was_front) {
            front_surface = clip.w - behind;
        }
        before = travelled;
    }
    return vec4(0.0);
}
)GLSL";

std::string Glsl(float value) { return std::format("{:#.9g}", value); }

// ---- Le témoin ----

float ViewDistance(const ReflectionScene& scene, float window_depth) {
  const float ndc = window_depth * 2.0F - 1.0F;
  return scene.depth_terms.y / (ndc + scene.depth_terms.x);
}

std::size_t TexelRank(const ReflectionScene& scene, glm::vec2 uv) {
  const glm::ivec2 size(scene.width, scene.height);
  const glm::ivec2 texel =
      glm::clamp(glm::ivec2(uv * glm::vec2(size)), glm::ivec2(0), size - glm::ivec2(1));
  return static_cast<std::size_t>(texel.y) * static_cast<std::size_t>(scene.width) +
         static_cast<std::size_t>(texel.x);
}

bool Inside(glm::vec2 uv) { return uv.x >= 0.0F && uv.y >= 0.0F && uv.x <= 1.0F && uv.y <= 1.0F; }

glm::vec2 UvOf(const glm::vec4& clip) { return glm::vec2(clip.x, clip.y) / clip.w * 0.5F + 0.5F; }

float Behind(const ReflectionScene& scene, const glm::vec4& clip, glm::vec2 uv) {
  return clip.w - ViewDistance(scene, scene.depth[TexelRank(scene, uv)]);
}

float EdgeFade(glm::vec2 uv) {
  const glm::vec2 edge = glm::min(uv, glm::vec2(1.0F) - uv);
  return std::clamp(std::min(edge.x, edge.y) / kEdgeFadeShare, 0.0F, 1.0F);
}

}  // namespace

std::string WaterReflectionGlsl() {
  std::string text;
  text += std::format("const int kMarchSteps = {};\n", kMarchSteps);
  text += std::format("const float kFirstStepUnits = {};\n", Glsl(kFirstStepUnits));
  text += std::format("const float kStepGrowth = {};\n", Glsl(kStepGrowth));
  text += std::format("const int kSliceSteps = {};\n", kSliceSteps);
  text += std::format("const int kRefineSteps = {};\n", kRefineSteps);
  text += std::format("const float kHitToleranceUnits = {};\n", Glsl(kHitToleranceUnits));
  text += std::format("const float kFarthestUnits = {};\n", Glsl(kFarthestUnits));
  text += std::format("const float kEdgeFadeShare = {};\n", Glsl(kEdgeFadeShare));
  text += std::format("const float kReflectionShare = {};\n", Glsl(kReflectionShare));
  text += kReflectionBody;
  return text;
}

glm::vec4 WaterReflectionReference(const ReflectionScene& scene, const glm::vec3& world,
                                   float strength) {
  if (strength <= 0.0F) {
    return glm::vec4(0.0F);
  }
  const glm::vec3 ray =
      glm::reflect(glm::normalize(world - scene.eye), glm::vec3(0.0F, 1.0F, 0.0F));
  float before = 0.0F;
  float travelled = 0.0F;
  float step = kFirstStepUnits;
  bool was_front = true;
  const glm::vec4 start = scene.view_projection * glm::vec4(world, 1.0F);
  float front_surface = start.w - Behind(scene, start, UvOf(start));
  for (int march = 0; march < kMarchSteps; ++march) {
    travelled += step;
    step *= kStepGrowth;
    const glm::vec4 clip = scene.view_projection * glm::vec4(world + ray * travelled, 1.0F);
    if (clip.w <= 0.0F) {
      break;
    }
    const glm::vec2 uv = UvOf(clip);
    if (!Inside(uv)) {
      break;
    }
    const float behind = Behind(scene, clip, uv);
    const bool crossed = was_front && (behind > 0.0F || clip.w - behind > front_surface);
    float low = before;
    float high = travelled;
    bool bracketed = false;
    if (crossed) {
      for (int slice = 1; slice <= kSliceSteps && !bracketed; ++slice) {
        const float at = glm::mix(before, travelled,
                                  static_cast<float>(slice) / static_cast<float>(kSliceSteps));
        const glm::vec4 probe = scene.view_projection * glm::vec4(world + ray * at, 1.0F);
        if (Behind(scene, probe, UvOf(probe)) > 0.0F) {
          high = at;
          bracketed = true;
        } else {
          low = at;
        }
      }
    }
    if (bracketed) {
      for (int refine = 0; refine < kRefineSteps; ++refine) {
        const float middle = 0.5F * (low + high);
        const glm::vec4 probe = scene.view_projection * glm::vec4(world + ray * middle, 1.0F);
        if (Behind(scene, probe, UvOf(probe)) > 0.0F) {
          high = middle;
        } else {
          low = middle;
        }
      }
      const glm::vec4 hit = scene.view_projection * glm::vec4(world + ray * high, 1.0F);
      const glm::vec2 hit_uv = UvOf(hit);
      const float hit_behind = Behind(scene, hit, hit_uv);
      const glm::vec4 front = scene.view_projection * glm::vec4(world + ray * low, 1.0F);
      const float front_seen = front.w - Behind(scene, front, UvOf(front));
      const float reach = high - low + kHitToleranceUnits;
      if (hit_behind <= reach && front_seen - (hit.w - hit_behind) <= reach) {
        const float fade =
            EdgeFade(hit_uv) * (1.0F - std::clamp(high / kFarthestUnits, 0.0F, 1.0F));
        return glm::vec4(scene.color[TexelRank(scene, hit_uv)], strength * kReflectionShare * fade);
      }
    }
    was_front = behind <= 0.0F;
    if (was_front) {
      front_surface = clip.w - behind;
    }
    before = travelled;
  }
  return glm::vec4(0.0F);
}

}  // namespace ro::render
