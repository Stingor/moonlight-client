#include "ro/render/effect_lights.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

#include "ro/render/effect_dye.h"
#include "ro/render/effect_laid.h"
#include "ro/render/effect_render_word.h"
#include "ro/render/effect_scene.h"

namespace ro::render {
namespace {

// Les poids de la luminance, ceux de la Rec. 709.
constexpr glm::vec3 kLuminanceWeights{0.2126F, 0.7152F, 0.0722F};
constexpr float kChannelMax = 255.0F;
constexpr std::size_t kRgbaChannels = 4;
constexpr std::size_t kAlphaChannel = 3;

// Les facteurs de Direct3D que la règle d'addition lit, dans l'ordre de
// D3DBLEND.
constexpr std::int32_t kBlendZero = 1;
constexpr std::int32_t kBlendDestinationAlpha = 7;
constexpr std::int32_t kBlendSourceAlphaSaturate = 11;

// UNE COUCHE AJOUTE SA LUMIÈRE quand sa destination garde le fond tel quel et
// que sa source n'est pas nulle. La destination vaut alors un, l'alpha de la
// destination — la scène est peinte sur une cible opaque : c'est le couple
// dominant des fichiers —, ou un facteur que Direct3D ne connaît pas, que le
// renderer peint comme un.
bool AddsLight(std::int32_t source, std::int32_t destination) {
  const bool keeps_background = destination == kEffectRenderBlendOne ||
                                destination == kBlendDestinationAlpha || destination < kBlendZero ||
                                destination > kBlendSourceAlphaSaturate;
  return keeps_background && source != kBlendZero;
}

// CE QU'UNE COUCHE AJOUTE à la lumière de son effet, avant qu'on les réunisse.
struct LayerGlow {
  glm::vec3 emission{0.0F};
  glm::vec3 centre{0.0F};
  float half_size_world = 0.0F;
};

// LA SOMME des couches d'un effet : la position et la taille se pèsent par
// l'intensité de chacune.
class GlowSum {
 public:
  void Add(const LayerGlow& layer) {
    const float weight = std::max({layer.emission.r, layer.emission.g, layer.emission.b});
    if (weight <= 0.0F) {
      return;
    }
    emission_ += layer.emission;
    weighted_centre_ += layer.centre * weight;
    weighted_size_ += layer.half_size_world * weight;
    weight_ += weight;
  }

  [[nodiscard]] bool empty() const noexcept { return weight_ <= 0.0F; }
  // Le centre et le demi-diamètre moyen des couches déjà réunies : à ne lire
  // que d'une somme qui n'est pas vide.
  [[nodiscard]] glm::vec3 Centre() const noexcept { return weighted_centre_ / weight_; }
  [[nodiscard]] float HalfSize() const noexcept { return weighted_size_ / weight_; }
  // La portée de la lumière qu'elle émettrait.
  [[nodiscard]] float RangeWorld() const noexcept {
    return std::clamp(HalfSize() * kEffectLightRangePerSize, kEffectLightMinRangeWorld,
                      kEffectLightMaxRangeWorld);
  }

  void Merge(const GlowSum& other) {
    emission_ += other.emission_;
    weighted_centre_ += other.weighted_centre_;
    weighted_size_ += other.weighted_size_;
    weight_ += other.weight_;
  }

  void Emit(std::vector<PointLight>& out) const {
    glm::vec3 color = emission_ * kEffectLightGain;
    const float brightest = std::max({color.r, color.g, color.b});
    if (brightest < kEffectLightMinStrength) {
      return;
    }
    if (brightest > kEffectLightPeak) {
      color *= kEffectLightPeak / brightest;
    }
    out.push_back(PointLight{.world_position = Centre(),
                             .color = color,
                             .range_world = RangeWorld(),
                             .shadow_depth = kEffectShadowDepth,
                             .shadow_spread = kEffectShadowSpread});
  }

 private:
  glm::vec3 emission_{0.0F};
  glm::vec3 weighted_centre_{0.0F};
  float weighted_size_ = 0.0F;
  float weight_ = 0.0F;
};

// LES LUMIÈRES QUI TOMBENT DANS LA PORTÉE L'UNE DE L'AUTRE SE FONDENT, de
// proche en proche : les cases d'une même unité au sol — les trente-trois de la
// croix de Magnus Exorcismus — et le fichier joué en leur centre n'éclairent
// qu'une fois, sous un seul plafond, au lieu de s'additionner sur le sol
// jusqu'au blanc. Chaque groupe est émis dans `out`.
//
// ⚠ DEUX FICHIERS NE SE FONDENT JAMAIS : les torches d'une carte passent par la
// même porte, et un couloir de torches n'éclairerait plus que de son milieu. Un
// lien demande au moins un lot du monde — les rangs à partir de
// `first_world_lot`.
void EmitJoined(const std::vector<GlowSum>& sums, std::size_t first_world_lot,
                std::vector<PointLight>& out) {
  // Le représentant du groupe de chaque lumière, à chemins raccourcis.
  std::vector<std::size_t> root(sums.size());
  for (std::size_t rank = 0; rank < root.size(); ++rank) {
    root[rank] = rank;
  }
  const auto find = [&root](std::size_t rank) {
    while (root[rank] != rank) {
      root[rank] = root[root[rank]];
      rank = root[rank];
    }
    return rank;
  };
  for (std::size_t first = 0; first < sums.size(); ++first) {
    // Le second rang dépasse le premier : un lien entre fichiers seuls est un
    // second rang sous `first_world_lot`.
    for (std::size_t second = std::max(first + 1, first_world_lot); second < sums.size();
         ++second) {
      const float reach = std::max(sums[first].RangeWorld(), sums[second].RangeWorld());
      if (glm::distance(sums[first].Centre(), sums[second].Centre()) <= reach) {
        root[find(second)] = find(first);
      }
    }
  }
  // Un groupe se range au rang de sa première lumière : l'ordre des effets.
  std::vector<GlowSum> joined;
  std::vector<std::size_t> slot_of_root(sums.size(), sums.size());
  for (std::size_t rank = 0; rank < sums.size(); ++rank) {
    const std::size_t group = find(rank);
    if (slot_of_root[group] == sums.size()) {
      slot_of_root[group] = joined.size();
      joined.push_back(sums[rank]);
      continue;
    }
    joined[slot_of_root[group]].Merge(sums[rank]);
  }
  for (const GlowSum& light : joined) {
    light.Emit(out);
  }
}

// UNE COUCHE ASSOMBRIE N'ÉCLAIRE PLUS : elle se peint en fumée, en alpha, et ne
// s'ajoute plus au fond.
bool Darkened(const std::optional<EffectDye>& dye) { return dye.has_value() && dye->darken; }

// LA COULEUR DE LA LUMIÈRE PREND LA TEINTURE DE SON EFFET, comme ses texels : un
// effet recoloré n'éclaire plus le sol de sa couleur d'origine.
glm::vec3 DyedLight(glm::vec3 color, const std::optional<EffectDye>& dye) {
  if (!dye.has_value() || IsNeutralEffectDye(*dye)) {
    return color;
  }
  const auto to_byte = [](float unit) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(unit, 0.0F, 1.0F) * kChannelMax));
  };
  const std::array<std::uint8_t, 4> dyed =
      DyeEffectTexel({to_byte(color.r), to_byte(color.g), to_byte(color.b),
                      static_cast<std::uint8_t>(kChannelMax)},
                     *dye);
  return glm::vec3(static_cast<float>(dyed[0]), static_cast<float>(dyed[1]),
                   static_cast<float>(dyed[2])) /
         kChannelMax;
}

// La lumière d'une couche additive : la lueur de sa texture, teintée de sa
// couleur puis de la teinture de son effet, pesée par son alpha et par sa
// taille jusqu'à la pleine lueur.
LayerGlow LayerOf(const TextureGlow& glow, const std::array<std::uint8_t, 4>& tint, float alpha,
                  const std::array<glm::vec3, 4>& corners, const std::optional<EffectDye>& dye) {
  const glm::vec3 tint_color = glm::vec3(static_cast<float>(tint[0]), static_cast<float>(tint[1]),
                                         static_cast<float>(tint[2])) /
                               kChannelMax;
  const float tint_alpha = alpha * static_cast<float>(tint[kAlphaChannel]) / kChannelMax;
  // Les coins vont dans l'ordre d'un quad : le premier et le troisième se font
  // face.
  const float half_size = glm::length(corners[2] - corners[0]) * 0.5F;
  const float size_share = std::min(half_size / kEffectLightFullSizeWorld, 1.0F);
  return LayerGlow{.emission = DyedLight(glow.color * tint_color, dye) *
                               (glow.strength * tint_alpha * size_share),
                   .centre = (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25F,
                   .half_size_world = half_size};
}

}  // namespace

TextureGlow GlowOfImage(const formats::Image& image) {
  const std::size_t texels = image.pixels.size() / kRgbaChannels;
  if (texels == 0) {
    return {};
  }
  glm::vec3 weighted_color{0.0F};
  float coverage = 0.0F;
  for (std::size_t texel = 0; texel < texels; ++texel) {
    const std::uint8_t* rgba = &image.pixels[texel * kRgbaChannels];
    const glm::vec3 color = glm::vec3(static_cast<float>(rgba[0]), static_cast<float>(rgba[1]),
                                      static_cast<float>(rgba[2])) /
                            kChannelMax;
    const float luminance = glm::dot(color, kLuminanceWeights);
    if (luminance < kGlowTexelLuminance) {
      continue;
    }
    const float weight = luminance * static_cast<float>(rgba[kAlphaChannel]) / kChannelMax;
    weighted_color += color * weight;
    coverage += weight;
  }
  coverage /= static_cast<float>(texels);
  if (coverage < kGlowMinCoverage) {
    return {};
  }
  return TextureGlow{.color = weighted_color / (coverage * static_cast<float>(texels)),
                     .strength = std::min(coverage / kGlowFullCoverage, 1.0F)};
}

const TextureGlow& TextureGlowCache::Of(const std::string& path, const formats::Image& image) {
  auto found = glows_.find(path);
  if (found == glows_.end()) {
    found = glows_.emplace(path, GlowOfImage(image)).first;
  }
  return found->second;
}

void EffectLightsOf(std::span<const DrawnEffect> effects,
                    std::span<const DrawnWorldQuads> world_lots, const BillboardBasis& basis,
                    TextureGlowCache& glows, std::vector<PointLight>& out) {
  std::vector<GlowSum> lights;
  std::vector<EffectQuad> quads;
  for (const DrawnEffect& drawn : effects) {
    if (drawn.effect == nullptr || Darkened(drawn.dye)) {
      continue;
    }
    const LoadedEffect& loaded = *drawn.effect;
    ComposeEffect(loaded.prepared, drawn.frame, quads, drawn.frame_fraction);
    // L'ancre se relève le long de l'axe du panneau, comme au dessin.
    const glm::vec3 anchor =
        drawn.ground_position + basis.up * (drawn.lift_pixels / kSpritePixelsPerWorldUnit);
    GlowSum sum;
    for (const EffectQuad& quad : quads) {
      if (!AddsLight(quad.blend_source, quad.blend_destination) ||
          quad.texture >= loaded.textures.size() || loaded.textures[quad.texture].empty()) {
        continue;
      }
      const TextureGlow& glow =
          glows.Of(loaded.texture_paths[quad.texture], loaded.textures[quad.texture]);
      if (glow.strength <= 0.0F) {
        continue;
      }
      std::array<glm::vec2, 4> pixels = quad.corners;
      ShapeStandingEffectCorners(pixels, drawn.lift_pixels, drawn.spin_degrees, drawn.scale,
                                 drawn.flip_x, drawn.flip_y);
      sum.Add(LayerOf(glow, quad.tint, drawn.alpha, BillboardCorners(pixels, anchor, basis),
                      drawn.dye));
    }
    if (!sum.empty()) {
      lights.push_back(sum);
    }
  }
  const std::size_t first_world_lot = lights.size();
  for (const DrawnWorldQuads& lot : world_lots) {
    if (lot.texture == nullptr || lot.texture_path == nullptr || lot.texture->empty() ||
        Darkened(lot.dye)) {
      continue;
    }
    const TextureGlow& glow = glows.Of(*lot.texture_path, *lot.texture);
    if (glow.strength <= 0.0F) {
      continue;
    }
    GlowSum sum;
    for (const EffectWorldQuad& quad : lot.quads) {
      if (const EffectRenderBlend blend =
              EffectWorldQuadBlend(quad.blend_source, quad.blend_destination, lot.render_word);
          !AddsLight(blend.source, blend.destination) &&
          !AddsLight(quad.blend_source, quad.blend_destination)) {
        continue;
      }
      sum.Add(LayerOf(glow, quad.tint, 1.0F, quad.corners, lot.dye));
    }
    if (!sum.empty()) {
      lights.push_back(sum);
    }
  }
  EmitJoined(lights, first_world_lot, out);
}

bool SpriteGlowCache::KeyOrder::operator()(const SpriteImageKey& left,
                                           const SpriteImageKey& right) const noexcept {
  const auto rank = [](const SpriteImageKey& key) {
    return std::tuple(std::bit_cast<std::uintptr_t>(key.sprite),
                      std::bit_cast<std::uintptr_t>(key.palette), key.section, key.image_index,
                      key.palette_serial, std::bit_cast<std::uintptr_t>(key.tint));
  };
  return rank(left) < rank(right);
}

const TextureGlow& SpriteGlowCache::Of(const SpriteImageKey& key) {
  auto found = glows_.find(key);
  if (found == glows_.end()) {
    found = glows_.emplace(key, GlowOfImage(ResolveImage(key))).first;
  }
  return found->second;
}

void EffectSpriteLightsOf(std::span<const DrawnActor> sprites, const BillboardBasis& basis,
                          SpriteGlowCache& glows, std::vector<PointLight>& out) {
  std::vector<GlowSum> lights;
  for (const DrawnActor& drawn : sprites) {
    if (drawn.actor == nullptr || Darkened(drawn.dye)) {
      continue;
    }
    const ComposedActor& composed = *drawn.actor;
    const std::size_t layers = std::min(composed.quads.size(), composed.sources.size());
    for (std::size_t rank = 0; rank < layers; ++rank) {
      const TextureGlow& glow = glows.Of(composed.sources[rank]);
      if (glow.strength <= 0.0F) {
        continue;
      }
      const SpriteQuad& quad = composed.quads[rank];
      // Les coins tels que le sprite les peint : grandis depuis les pieds,
      // écrasés en hauteur, puis décalés à l'écran.
      std::array<glm::vec2, 4> pixels = quad.corners;
      for (glm::vec2& corner : pixels) {
        corner *= drawn.scale;
        corner.y *= drawn.height_scale;
        corner *= drawn.body_stretch;
        corner += drawn.screen_offset_pixels;
      }
      std::array<std::uint8_t, 4> tint{};
      for (std::size_t channel = 0; channel < tint.size(); ++channel) {
        tint[channel] = static_cast<std::uint8_t>(
            (static_cast<unsigned>(quad.tint[channel]) * drawn.tint[channel]) /
            static_cast<unsigned>(kChannelMax));
      }
      const LayerGlow layer = LayerOf(
          glow, tint, 1.0F, BillboardCorners(pixels, drawn.ground_position, basis), drawn.dye);
      const auto overlapping = std::ranges::find_if(lights, [&layer](const GlowSum& light) {
        return glm::distance(light.Centre(), layer.centre) <=
               light.HalfSize() + layer.half_size_world;
      });
      if (overlapping != lights.end()) {
        overlapping->Add(layer);
        continue;
      }
      GlowSum light;
      light.Add(layer);
      if (!light.empty()) {
        lights.push_back(light);
      }
    }
  }
  for (const GlowSum& light : lights) {
    light.Emit(out);
  }
}

PointLightSet WithEffectLights(const PointLightSet& document, std::span<const PointLight> effects,
                               glm::vec3 eye) {
  const PointLightSet nearest_effects = PointLightsByDistance(effects, eye);
  const std::size_t effect_count = std::min(nearest_effects.lights.size(), kMaxEffectLights);
  PointLightSet merged = document;
  merged.lights.insert(merged.lights.end(), nearest_effects.lights.begin(),
                       nearest_effects.lights.begin() + static_cast<std::ptrdiff_t>(effect_count));
  return merged;
}

}  // namespace ro::render
