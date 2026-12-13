// LES AURAS DE COSTUME « NIVEAU 99 » ET « NIVEAU 160 » : les figures des
// auras de niveau maximal, teintes par la recette de l'identifiant. Voir
// `ro/render/level_aura.h` et `docs/auras-de-costume.md`.
//
// Chaque figure est transcrite de l'aura de niveau du client, formule par
// formule ; la couleur et le mélange sont les nôtres. Toutes les particules
// sont posées au sol (mot de rendu 13) et vivent tant que le porteur est là.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/render/effect_dye.h"
#include "ro/render/level_aura.h"

#include "effect_class_internal.h"

namespace ro::render::effect_class {
namespace {

// Le quart de tour en radians, tel que le client l'écrit.
constexpr float kQuarterTurnRadians = 1.570796F;
constexpr float kQuarterTurnDegrees = 90.0F;
constexpr std::int32_t kWholeTurn = 360;

// UNE BANDE se découpe en vingt et un segments de texture.
constexpr float kBandSegments = 21.0F;
// Le degré de la table des sinus par rang de segment : le profil d'une bande
// suit le sinus de `9 × rang`.
constexpr std::int32_t kProfileDegreesPerSegment = 9;
// Le pas angulaire d'un segment se lit comme l'étendue de la bande divisée par
// vingt, tronquée.
constexpr float kSweepDivisor = 20.0F;

// UNE AURA SE PEINT EN ALPHA, et non en lumière : ajoutée au fond, sa couleur
// pâlit sur un sol clair et vire au blanc là où ses couches se recouvrent, si
// bien que deux teintes voisines ne se distinguent plus. Peinte, elle garde sa
// couleur pleine (voir `EffectDye::darken`) ; le noir et le gris y prennent
// une clarté nulle ou moitié.
constexpr int kDarkenSaturationPercent = -100;
constexpr int kBlackValuePercent = -100;
constexpr int kGrayValuePercent = -50;

EffectDye DyeOf(LevelAuraShade shade) {
  switch (shade) {
    case LevelAuraShade::kColored:
      return MakeEffectDye(0, 0, 0, true);
    case LevelAuraShade::kBlack:
      return MakeEffectDye(0, kDarkenSaturationPercent, kBlackValuePercent, true);
    case LevelAuraShade::kGray:
      return MakeEffectDye(0, kDarkenSaturationPercent, kGrayValuePercent, true);
  }
  return MakeEffectDye(0, 0, 0, true);
}

// LE HALO EST BLEU DANS SA TEXTURE : sa couleur moyenne, portée à pleine
// intensité, a pour teinte 209 degrés et pour clarté deux tiers. Multiplié par
// un orange, ce bleu vire au vert. On le teint donc en TOURNANT sa teinte vers
// celle de l'aura, sa saturation et sa clarté ramenées à celles de l'aura.
constexpr float kHaloTextureHueDegrees = 209.0F;
constexpr float kHaloTextureLightness = 0.66F;
constexpr float kChannelMax = 255.0F;
constexpr std::int32_t kWhite = 255;
constexpr float kSextantDegrees = 60.0F;
constexpr float kBlueSextant = 4.0F;
constexpr float kGreenSextant = 2.0F;
constexpr float kSextants = 6.0F;

EffectDye HaloDye(const LevelAuraRecipe& recipe) {
  if (recipe.shade != LevelAuraShade::kColored) {
    return DyeOf(recipe.shade);
  }
  const float red = static_cast<float>(recipe.hue[0]) / kChannelMax;
  const float green = static_cast<float>(recipe.hue[1]) / kChannelMax;
  const float blue = static_cast<float>(recipe.hue[2]) / kChannelMax;
  const float high = std::max({red, green, blue});
  const float low = std::min({red, green, blue});
  const float lightness = (high + low) / 2.0F;
  const float spread = high - low;
  float hue = 0.0F;
  float saturation = 0.0F;
  if (spread > 0.0F) {
    saturation = lightness > 0.5F ? spread / (2.0F - high - low) : spread / (high + low);
    const float sextant = high == red ? std::fmod((green - blue) / spread + kSextants, kSextants)
                          : high == green ? (blue - red) / spread + kGreenSextant
                                          : (red - green) / spread + kBlueSextant;
    hue = sextant * kSextantDegrees;
  }
  return EffectDye{.hue_degrees = hue - kHaloTextureHueDegrees,
                   .saturation_scale = saturation,
                   .lightness_scale = lightness / kHaloTextureLightness,
                   .darken = true};
}

// Une particule neuve de l'aura : posée au sol, de la couleur de l'aura.
QuadParticle AuraQuad(const LevelAuraRecipe& recipe, std::string_view texture, std::int32_t alpha,
                      glm::vec3 position) {
  QuadParticle quad;
  quad.texture = texture;
  quad.color = {recipe.hue[0], recipe.hue[1], recipe.hue[2]};
  quad.alpha = alpha;
  quad.position = position;
  quad.render_word = kGroundRenderWord;
  quad.dye = DyeOf(recipe.shade);
  return quad;
}

// Le lacet de la caméra en degrés entiers, tronqué comme le client le lit.
std::int32_t WholeYawDegrees(const EffectClassTick& tick) {
  return tick.view != nullptr ? static_cast<std::int32_t>(tick.view->yaw_degrees) : 0;
}

// ── La figure de niveau 99 ──────────────────────────────────────────────────
//
// DEUX HALOS couchés sous les pieds, qui pulsent de neuf à dix fois et huit
// dixièmes leur taille, et TROIS BANDES d'anneau de vingt-deux segments,
// inclinées de 55, 50 et 45 degrés, qui tournent de 3, 4 et 5 degrés par tic.
// Une bande couvre 315 degrés ; sa largeur suit le sinus de son rang, nulle à
// ses bouts.
constexpr std::string_view kHaloTexture = "effect\\pikapika2.bmp";
constexpr std::string_view kBandTexture = "effect\\ring_blue.tga";
constexpr std::int32_t kHaloCount = 2;
constexpr std::int32_t kHaloAlpha = 200;
constexpr std::int32_t kHaloHeadingStep = 22;
constexpr std::int32_t kHaloPhaseStep = 180;
constexpr std::int32_t kHaloPulseStep = 3;
constexpr float kHaloSize = 9.0F;
constexpr float kHaloPulseShare = 0.1F;
constexpr std::int32_t kBandSegmentsPerRing = 22;
constexpr std::int32_t kBandAlpha = 120;
constexpr std::int32_t kBandSweepDegrees = 315;
constexpr std::int32_t kBandFirstTilt = 55;
constexpr std::int32_t kBandTiltStep = 5;
constexpr std::int32_t kBandLastTiltExcluded = 40;
constexpr std::int32_t kBandHeadingStep = 90;
constexpr std::int32_t kBandSpinBase = 3;
constexpr float kBandWidth = 15.0F;
constexpr float kBandWidthStep = 2.0F;
constexpr float kBandInnerRadius = 3.9F;
constexpr float kBandInnerRadiusStep = 0.2F;

class LevelAura99 final : public EffectClassInstance {
 public:
  LevelAura99(const EffectClassBirth& birth, const LevelAuraRecipe& recipe)
      : EffectClassInstance(birth) {
    for (std::int32_t rank = 0; rank < kHaloCount; ++rank) {
      Halo halo;
      halo.quad = AuraQuad(recipe, kHaloTexture, kHaloAlpha, position_);
      // Blanc : c'est la teinture qui le colore, voir `HaloDye`.
      halo.quad.color = {kWhite, kWhite, kWhite};
      halo.quad.dye = HaloDye(recipe);
      halo.heading_degrees = static_cast<float>(rank * kHaloHeadingStep);
      halo.phase_degrees = rank * kHaloPhaseStep;
      halos_.push_back(halo);
    }
    std::int32_t ring = 0;
    std::int32_t heading = 0;
    std::int32_t tilt = kBandFirstTilt;
    do {
      Band previous;
      for (std::int32_t segment = 0; segment < kBandSegmentsPerRing; ++segment) {
        Band band;
        band.quad = AuraQuad(recipe, kBandTexture, kBandAlpha, position_);
        band.segment = segment;
        band.ring = ring;
        band.spin_degrees = static_cast<float>(heading);
        const float width = kBandWidth - static_cast<float>(ring) * kBandWidthStep;
        const float inner = static_cast<float>(ring) * kBandInnerRadiusStep + kBandInnerRadius;
        ShapeBand(band, previous, heading, tilt, width, inner);
        previous = band;
        bands_.push_back(band);
      }
      ++ring;
      heading += kBandHeadingStep;
      tilt -= kBandTiltStep;
    } while (tilt > kBandLastTiltExcluded);
  }

  [[nodiscard]] bool Alive(const EffectClassTick& tick) const override {
    return tick.owner_present;
  }

  void Draw(const EffectClassView& view, EffectClassOutput& output) const override {
    for (const Halo& halo : halos_) {
      SubmitQuad(halo.quad, QuadUv{}, false, view, output);
    }
    // Le premier segment d'une bande n'a pas de bord qui le précède : il ne
    // se peint pas.
    for (const Band& band : bands_) {
      if (band.segment > 0) {
        const QuadUv uv{0.0F, 1.0F, static_cast<float>(band.segment - 1) / kBandSegments,
                        static_cast<float>(band.segment) / kBandSegments};
        SubmitQuad(band.quad, uv, false, view, output);
      }
    }
  }

 protected:
  void Update(const EffectClassTick& /*tick*/, EffectClassOutput& /*output*/) override {
    for (Halo& halo : halos_) {
      halo.quad.position = position_;
      halo.phase_degrees += kHaloPulseStep;
      if (halo.phase_degrees >= kWholeTurn) {
        halo.phase_degrees -= kWholeTurn;
      }
      const float size =
          (EffectClassSinTable(halo.phase_degrees) + 1.0F) * (kHaloSize * kHaloPulseShare) +
          kHaloSize;
      NativeMatrix matrix = NativeScale(size, size, 1.0F);
      MultiplyRotationZ(matrix, Radians(halo.heading_degrees));
      MultiplyRotationX(matrix, kQuarterTurnRadians);
      halo.quad.matrix = matrix;
    }
    for (Band& band : bands_) {
      band.quad.position = position_;
      // L'angle avance d'un nombre entier de degrés : le ramener au tour ne
      // change aucune rotation, et le garde loin des grands flottants.
      const auto spun =
          static_cast<std::int32_t>(static_cast<float>(band.ring) + band.spin_degrees +
                                    static_cast<float>(kBandSpinBase)) %
          kWholeTurn;
      band.spin_degrees = static_cast<float>(spun);
      NativeMatrix matrix = kNativeIdentity;
      MultiplyRotationY(matrix, Radians(band.spin_degrees));
      band.quad.matrix = matrix;
    }
  }

 private:
  struct Halo {
    QuadParticle quad;
    float heading_degrees = 0.0F;
    std::int32_t phase_degrees = 0;
  };
  struct Band {
    QuadParticle quad;
    std::int32_t segment = 0;
    std::int32_t ring = 0;
    float spin_degrees = 0.0F;
  };

  // LES COINS D'UN SEGMENT : le bord intérieur au sol, sur le cercle de rayon
  // `inner`, le bord extérieur relevé selon l'inclinaison ; les deux autres
  // coins sont ceux du segment qui précède.
  static void ShapeBand(Band& band, const Band& previous, std::int32_t heading, std::int32_t tilt,
                        float width, float inner) {
    const float reach = EffectClassSinTable(band.segment * kProfileDegreesPerSegment) * width;
    const std::int32_t step =
        static_cast<std::int32_t>(static_cast<float>(kBandSweepDegrees) / kSweepDivisor);
    const std::int32_t angle = (step * band.segment + heading) % kWholeTurn;
    const float cosinus = EffectClassCosTable(angle);
    const float sinus = EffectClassSinTable(angle);
    const float spread = reach * EffectClassCosTable(tilt);
    const float rise = reach * EffectClassSinTable(tilt);
    const glm::vec3 low{inner * cosinus, 0.0F, inner * sinus};
    const glm::vec3 high{low.x + spread * cosinus, -rise, low.z + spread * sinus};
    band.quad.corners[3] = low;
    band.quad.corners[1] = high;
    if (band.segment != 0) {
      band.quad.corners[0] = previous.quad.corners[1];
      band.quad.corners[2] = previous.quad.corners[3];
    }
  }

  std::vector<Halo> halos_;
  std::vector<Band> bands_;
};

// ── La figure de niveau 160 ─────────────────────────────────────────────────
//
// HUIT ANNEAUX DE BULLES de vingt-deux segments — deux séries de quatre, la
// seconde moins opaque —, dont la texture défile sur vingt-sept images et qui
// se redressent en s'élargissant puis s'effacent et renaissent ; QUATRE ONDES
// couchées au sol qui pulsent ; et HUIT ONDES DEBOUT, par paires, qui
// s'élargissent du simple au double à dix unités de haut, s'effacent et
// renaissent tournées au hasard, les paires décalées de vingt tics.
constexpr std::int32_t kBubbleFrames = 27;
constexpr std::int32_t kBubbleRings = 4;
constexpr std::int32_t kBubbleSegmentsPerRing = 22;
constexpr std::array<std::int32_t, 2> kBubbleSeriesAlpha = {45, 25};
constexpr std::int32_t kBubbleRingAlphaStep = 45;
constexpr std::int32_t kBubbleLastRing = 3;
constexpr std::int32_t kBubbleHeadingRingOffset = 2;
constexpr std::int32_t kBubbleHeadingStep = 90;
constexpr std::int32_t kBubbleSweepDegrees = 360;
constexpr float kBubbleRadius = 30.0F;
constexpr float kBubbleInnerRadius = 3.5F;
constexpr std::int32_t kBubbleBuildTilt = 80;
constexpr float kBubbleProfileShare = 0.15F;
// Le bord intérieur est enfoui de cinq unités sous le sol.
constexpr float kBubbleSunkDepth = 5.0F;
constexpr float kBubbleGrowth = 0.07F;
constexpr float kBubbleFullSize = 3.5F;
constexpr float kBubbleRebornSize = 2.87F;
constexpr std::int32_t kBubbleLowestTilt = 10;
constexpr std::int32_t kBubbleRebornTilt = 74;
constexpr std::int32_t kBubbleFadeStep = 3;
constexpr std::int32_t kBubbleBrightenStep = 10;
constexpr float kBubbleHalf = 0.5F;

// Les deux sortes d'onde au sol : leur texture et leur taille.
struct GroundWaveKind {
  std::string_view texture;
  float size = 0.0F;
};
constexpr std::array<GroundWaveKind, 2> kGroundWaveKinds = {{
    {"effect\\emp shock.tga", 11.0F},
    {"effect\\cir0002.tga", 18.0F},
}};
constexpr std::int32_t kGroundWavesPerKind = 2;
constexpr std::int32_t kGroundWaveAlpha = 200;
constexpr std::int32_t kGroundWavePhaseStep = 180;
constexpr std::int32_t kGroundWavePulseStep = 3;
constexpr float kGroundWavePulseShare = 0.1F;
constexpr float kGroundWaveBaseShare = 0.8F;
constexpr float kGroundWaveHeadingStep = 23.0F;
constexpr float kGroundWaveHeadingOffset = 160.0F;

constexpr std::string_view kStandingWaveTexture = "effect\\emp shock.tga";
constexpr std::int32_t kStandingWavePairs = 4;
constexpr std::int32_t kStandingWavesPerPair = 2;
constexpr std::int32_t kStandingWaveAlpha = 200;
constexpr std::int32_t kStandingWaveDelayTicks = 20;
constexpr float kStandingWaveSize = 10.0F;
constexpr float kStandingWaveMostSize = 20.0F;
constexpr double kStandingWaveGrowth = 1.02;
constexpr std::int32_t kStandingWaveFadeStep = 3;
constexpr float kStandingWaveHeight = 10.0F;
constexpr float kStandingWaveHalf = 0.5F;

// LA FIGURE 160 EST RESSERRÉE à `kLevelAura160Spread` de son diamètre, sa
// hauteur gardée : à sa taille d'origine, elle s'étalait sur trois cases autour
// du porteur. Le resserrement suit la matrice propre de chaque particule ; il
// se fait dans le plan du sol, que la rotation de la caméra ne quitte pas.
QuadParticle Narrowed(const QuadParticle& particle) {
  QuadParticle narrowed = particle;
  narrowed.matrix =
      Multiply(particle.matrix, NativeScale(kLevelAura160Spread, 1.0F, kLevelAura160Spread));
  return narrowed;
}

// Les vingt-sept images des bulles, nommées une fois pour toutes.
const std::array<std::string, kBubbleFrames>& BubbleTextures() {
  static const std::array<std::string, kBubbleFrames> names = [] {
    std::array<std::string, kBubbleFrames> built;
    constexpr std::size_t kNameBytes = 32;
    for (std::int32_t frame = 0; frame < kBubbleFrames; ++frame) {
      std::array<char, kNameBytes> name{};
      std::snprintf(name.data(), name.size(), "effect\\W_bubble%02d.tga", frame + 1);
      built[static_cast<std::size_t>(frame)] = name.data();
    }
    return built;
  }();
  return names;
}

class LevelAura160 final : public EffectClassInstance {
 public:
  LevelAura160(const EffectClassBirth& birth, const LevelAuraRecipe& recipe)
      : EffectClassInstance(birth) {
    Bubble previous;
    for (const std::int32_t series_alpha : kBubbleSeriesAlpha) {
      for (std::int32_t ring = 0; ring < kBubbleRings; ++ring) {
        for (std::int32_t segment = 0; segment < kBubbleSegmentsPerRing; ++segment) {
          Bubble bubble;
          bubble.quad =
              AuraQuad(recipe, BubbleTextures()[static_cast<std::size_t>(segment)],
                       series_alpha + (kBubbleLastRing - ring) * kBubbleRingAlphaStep, position_);
          bubble.segment = segment;
          bubble.radius = kBubbleRadius - static_cast<float>(ring);
          bubble.size = kBubbleInnerRadius;
          bubble.tilt_degrees = kBubbleBuildTilt;
          const std::int32_t heading =
              (ring + kBubbleHeadingRingOffset) * kBubbleHeadingStep % kWholeTurn;
          ShapeBubble(bubble, previous, heading);
          previous = bubble;
          bubbles_.push_back(bubble);
        }
      }
    }
    for (const GroundWaveKind& kind : kGroundWaveKinds) {
      for (std::int32_t rank = 0; rank < kGroundWavesPerKind; ++rank) {
        GroundWave wave;
        wave.quad = AuraQuad(recipe, kind.texture, kGroundWaveAlpha, position_);
        wave.rank = rank;
        wave.size = kind.size;
        wave.phase_degrees = rank * kGroundWavePhaseStep;
        ground_waves_.push_back(wave);
      }
    }
    for (std::int32_t pair = 0; pair < kStandingWavePairs; ++pair) {
      for (std::int32_t rank = 0; rank < kStandingWavesPerPair; ++rank) {
        StandingWave wave;
        wave.quad = AuraQuad(recipe, kStandingWaveTexture, kStandingWaveAlpha, position_);
        wave.heading_degrees = static_cast<float>(std::max(Rand() % kWholeTurn, 0));
        wave.size = kStandingWaveSize;
        wave.age = -kStandingWaveDelayTicks * pair;
        standing_waves_.push_back(wave);
      }
    }
  }

  [[nodiscard]] bool Alive(const EffectClassTick& tick) const override {
    return tick.owner_present;
  }

  void Draw(const EffectClassView& view, EffectClassOutput& output) const override {
    for (const Bubble& bubble : bubbles_) {
      if (bubble.segment <= 0) {
        continue;
      }
      QuadParticle quad = Narrowed(bubble.quad);
      quad.texture = BubbleTextures()[static_cast<std::size_t>(bubble.age % kBubbleFrames)];
      const QuadUv uv{0.0F, 1.0F, static_cast<float>(bubble.segment) / kBandSegments,
                      static_cast<float>(bubble.segment + 1) / kBandSegments};
      SubmitQuad(quad, uv, false, view, output);
    }
    for (const GroundWave& wave : ground_waves_) {
      SubmitQuad(Narrowed(wave.quad), QuadUv{}, false, view, output);
    }
    for (const StandingWave& wave : standing_waves_) {
      SubmitQuad(Narrowed(wave.quad), QuadUv{}, false, view, output);
    }
  }

 protected:
  void Update(const EffectClassTick& tick, EffectClassOutput& /*output*/) override {
    const std::int32_t yaw = WholeYawDegrees(tick);
    for (Bubble& bubble : bubbles_) {
      bubble.quad.position = position_;
      UpdateBubble(bubble);
      ++bubble.age;
    }
    for (GroundWave& wave : ground_waves_) {
      wave.quad.position = position_;
      UpdateGroundWave(wave, yaw);
    }
    for (StandingWave& wave : standing_waves_) {
      wave.quad.position = position_;
      if (wave.age > 0) {
        UpdateStandingWave(wave, yaw);
      }
      ++wave.age;
    }
  }

 private:
  struct Bubble {
    QuadParticle quad;
    std::int32_t segment = 0;
    float radius = 0.0F;
    float size = 0.0F;
    std::int32_t tilt_degrees = 0;
    std::int32_t age = 0;
  };
  struct GroundWave {
    QuadParticle quad;
    std::int32_t rank = 0;
    float size = 0.0F;
    std::int32_t phase_degrees = 0;
  };
  struct StandingWave {
    QuadParticle quad;
    float heading_degrees = 0.0F;
    float size = 0.0F;
    // Négatif tant que la paire attend son tour : l'onde garde alors sa
    // matrice de naissance.
    std::int32_t age = 0;
  };

  // Le rayon d'un segment : celui de l'anneau, gonflé selon le sinus du rang.
  static float SegmentRadius(const Bubble& bubble) {
    return bubble.radius * EffectClassSinTable(bubble.segment * kProfileDegreesPerSegment) *
               kBubbleProfileShare +
           bubble.radius;
  }

  // LES COINS D'UN SEGMENT DE BULLES, posés une fois : le bord intérieur
  // enfoui sous le sol, le bord extérieur relevé de l'inclinaison de naissance.
  static void ShapeBubble(Bubble& bubble, const Bubble& previous, std::int32_t heading) {
    const float radius = SegmentRadius(bubble);
    const std::int32_t step =
        static_cast<std::int32_t>(static_cast<float>(kBubbleSweepDegrees) / kSweepDivisor);
    const std::int32_t angle = static_cast<std::int32_t>(static_cast<float>(step * bubble.segment) +
                                                         static_cast<float>(heading)) %
                               kWholeTurn;
    const float cosinus = EffectClassCosTable(angle);
    const float sinus = EffectClassSinTable(angle);
    const float spread = radius * EffectClassCosTable(bubble.tilt_degrees);
    const float rise = radius * EffectClassSinTable(bubble.tilt_degrees);
    const glm::vec3 low{cosinus * bubble.size, kBubbleSunkDepth, sinus * bubble.size};
    const glm::vec3 high{low.x + spread * cosinus, kBubbleSunkDepth - rise, low.z + spread * sinus};
    bubble.quad.corners[3] = low;
    bubble.quad.corners[1] = high;
    if (bubble.segment != 0) {
      bubble.quad.corners[0] = previous.quad.corners[1];
      bubble.quad.corners[2] = previous.quad.corners[3];
    }
  }

  // UN TIC D'UN SEGMENT DE BULLES : il se redresse d'un degré et s'élargit ;
  // plein, il s'efface, et effacé il renaît plus petit et plus incliné, puis
  // se ravive jusqu'à reprendre sa taille.
  static void UpdateBubble(Bubble& bubble) {
    std::int32_t tilt = bubble.tilt_degrees - 1;
    float size = bubble.size + kBubbleGrowth;
    std::int32_t alpha = bubble.quad.alpha;
    if (tilt < kBubbleLowestTilt) {
      tilt = kBubbleLowestTilt;
      alpha = 0;
    }
    if (size >= kBubbleFullSize) {
      alpha -= kBubbleFadeStep;
      if (alpha <= 0) {
        tilt = kBubbleRebornTilt;
        size = kBubbleRebornSize;
      }
      alpha = std::max(0, alpha);
    } else {
      alpha += kBubbleBrightenStep;
    }
    bubble.quad.alpha = alpha;
    bubble.size = size;
    bubble.tilt_degrees = tilt;
    const float height = bubble.radius * EffectClassSinTable(tilt) / SegmentRadius(bubble);
    bubble.quad.matrix = NativeScale(size * kBubbleHalf, height, size * kBubbleHalf);
  }

  // UN TIC D'UNE ONDE AU SOL : couchée, tournée d'un angle fixe dans le
  // monde, sa taille pulse autour de huit dixièmes de la sienne.
  static void UpdateGroundWave(GroundWave& wave, std::int32_t yaw) {
    wave.phase_degrees += kGroundWavePulseStep;
    if (wave.phase_degrees >= kWholeTurn) {
      wave.phase_degrees -= kWholeTurn;
    }
    const float scale =
        wave.size * kGroundWavePulseShare * EffectClassSinTable(wave.phase_degrees) + 1.0F +
        wave.size * kGroundWaveBaseShare;
    NativeMatrix matrix = NativeScale(scale, scale, 1.0F);
    MultiplyRotationX(matrix, Radians(kQuarterTurnDegrees));
    MultiplyRotationY(matrix, Radians(static_cast<float>(wave.rank) * kGroundWaveHeadingStep) -
                                  Radians(kGroundWaveHeadingOffset) -
                                  Radians(static_cast<float>(yaw)));
    wave.quad.matrix = matrix;
  }

  // UN TIC D'UNE ONDE DEBOUT : elle grandit de deux pour cent ; passée sa
  // taille double, elle s'efface, et effacée elle renaît à sa taille première,
  // tournée au hasard.
  void UpdateStandingWave(StandingWave& wave, std::int32_t yaw) {
    auto size = static_cast<float>(static_cast<double>(wave.size) * kStandingWaveGrowth);
    if (size > kStandingWaveMostSize) {
      std::int32_t alpha = wave.quad.alpha - kStandingWaveFadeStep;
      if (alpha <= 0) {
        alpha = kStandingWaveAlpha;
        size = kStandingWaveSize;
        wave.heading_degrees = static_cast<float>(std::max(Rand() % kWholeTurn, 0));
      }
      wave.quad.alpha = alpha;
    }
    wave.size = size;
    const auto heading = static_cast<std::int32_t>(wave.heading_degrees);
    NativeMatrix matrix = NativeScale(size * kStandingWaveHalf, size * kStandingWaveHalf, 1.0F);
    MultiplyRotationY(matrix,
                      Radians(static_cast<float>(heading)) - Radians(static_cast<float>(yaw)));
    MultiplyTranslation(matrix, glm::vec3{0.0F, -kStandingWaveHeight, 0.0F});
    wave.quad.matrix = matrix;
  }

  std::vector<Bubble> bubbles_;
  std::vector<GroundWave> ground_waves_;
  std::vector<StandingWave> standing_waves_;
};

}  // namespace

std::unique_ptr<EffectClassInstance> MakeLevelAura(const EffectClassBirth& birth,
                                                   const EffectClassView& /*view*/) {
  const LevelAuraRecipe* recipe = LevelAuraRecipeFor(birth.effect_id);
  if (recipe == nullptr) {
    return nullptr;
  }
  if (recipe->figure == LevelAuraFigure::kLevel99) {
    return std::make_unique<LevelAura99>(birth, *recipe);
  }
  return std::make_unique<LevelAura160>(birth, *recipe);
}

}  // namespace ro::render::effect_class
