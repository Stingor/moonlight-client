#include "ro/render/flame_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

#include "ro/render/fog_shader.h"
#include "ro/render/sprite_billboard.h"

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";

// 🔴 LE BRUIT SE TIRE D'ENTIERS, et l'heure y entre en deux morceaux. Chaque
// nappe de bruit monte d'un nombre ENTIER de cases par seconde : les secondes
// entières décalent le treillis par une addition d'entiers, exacte, et seule
// leur fraction passe par un flottant. Une heure entière dans un flottant
// perdrait sa précision au fil de la partie, et la flamme se mettrait à
// trembler par à-coups au bout de quelques heures de jeu.
//
// Partagé par les deux nuanceurs : celui des sommets tire ce qui ne dépend que
// de l'heure, une fois par flamme au lieu d'une fois par pixel.
constexpr std::string_view kNoiseGlsl = R"GLSL(
// Un tirage entre zéro et un pour une case du treillis.
float Hash(ivec2 cell) {
    uvec2 q = uvec2(cell);
    uint n = (q.x * 1597334677u) ^ (q.y * 3812015801u);
    n = (n ^ (n >> 16u)) * 2246822519u;
    n = (n ^ (n >> 13u)) * 3266489917u;
    n = n ^ (n >> 16u);
    return float(n) * (1.0 / 4294967295.0);
}

// Le bruit de valeur d'un point, sur le treillis décalé de `shift`.
float Noise(vec2 point, ivec2 shift) {
    vec2 cell = floor(point);
    vec2 within = point - cell;
    vec2 ease = within * within * (3.0 - 2.0 * within);
    ivec2 corner = ivec2(cell) + shift;
    float a = Hash(corner);
    float b = Hash(corner + ivec2(1, 0));
    float c = Hash(corner + ivec2(0, 1));
    float d = Hash(corner + ivec2(1, 1));
    return mix(mix(a, b, ease.x), mix(c, d, ease.x), ease.y);
}

// LE BRUIT QUI MONTE de `rate` cases par seconde, recentré sur zéro, à l'heure
// faite de `whole` secondes et de leur fraction `part`.
float Rising(vec2 point, int rate, ivec2 shift, int whole, float part) {
    return Noise(vec2(point.x, point.y - float(rate) * part),
                 ivec2(shift.x, shift.y - rate * whole)) - 0.5;
}
)GLSL";

// LA FORME est celle du panneau face à l'écran, LA PROFONDEUR celle d'un
// panneau debout au même endroit : voir `sprite_billboard.h`.
constexpr std::string_view kVertexShader = R"GLSL(
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_depth_position;
// Le point dans le repère de la flamme, en hauteurs de flamme.
layout(location = 2) in vec2 a_local;
// L'heure de la flamme : ses secondes entières, puis leur fraction.
layout(location = 3) in vec2 a_clock;
// La graine, l'échelle, la force, et un pour une flamme que le brouillard prend.
layout(location = 4) in vec4 a_traits;
// LE RÉGLAGE DE L'ÉDITEUR : la demi-largeur en hauteurs de flamme, puis les
// facteurs d'agitation, de braises et de lueur ; puis le tour de teinte en
// degrés et la vivacité. Voir `mapedit::FlameLook`.
layout(location = 5) in vec4 a_look;
layout(location = 6) in vec2 a_tone;

uniform mat4 u_view_projection;

out vec2 v_local;
// Les secondes entières, puis les deux décalages de treillis tirés de la graine.
flat out ivec3 v_lattice;
// La fraction de seconde, la vigueur, la force, et la part de braises.
flat out vec4 v_traits;
// Le balancement d'ensemble, autour de zéro, puis le battement de la lueur,
// de zéro à un : ils ne dépendent que de l'heure. Puis la demi-largeur, et le
// facteur des braises.
flat out vec4 v_beat;
// Le cosinus et le sinus du tour de teinte, la vivacité, le facteur de lueur.
flat out vec4 v_tone;
out float v_fog_kept;

const float kRadiansPerDegree = 0.0174533;

// D'UNE GRAINE À L'AUTRE, le treillis du bruit se décale de ces pas.
const ivec2 kSeedStride = ivec2(7, 13);
const ivec2 kSeedStart = ivec2(3, 5);
// Le balancement change une fois par seconde, la lueur bat cinq fois, et
// chacun lit son propre coin du treillis.
const int kSwayRate = 1;
const int kFlickerRate = 5;
const ivec2 kSwayShift = ivec2(211, 17);
const ivec2 kFlickerShift = ivec2(307, 71);
// UNE PETITE FLAMME EST CALME : à l'échelle d'une bougie elle ne garde que
// cette part de l'agitation d'une grande.
const float kCalmVigor = 0.45;
const float kCalmScale = 0.08;
const float kLivelyScale = 0.8;
// ET ELLE NE LÂCHE PAS DE BRAISES : elles viennent entre ces deux échelles.
const float kNoSparkScale = 0.3;
const float kSparkScale = 0.6;

void main() {
    vec4 drawn = u_view_projection * vec4(a_position, 1.0);
    vec4 upright = u_view_projection * vec4(a_depth_position, 1.0);
    float z = upright.w > 0.0001 ? upright.z * drawn.w / upright.w : drawn.z;
    gl_Position = vec4(drawn.xy, z, drawn.w);
    v_local = a_local;
    int seed = int(a_traits.x + 0.5);
    v_lattice = ivec3(int(a_clock.x + 0.5), seed * kSeedStride + kSeedStart);
    float vigor = mix(kCalmVigor, 1.0, smoothstep(kCalmScale, kLivelyScale, a_traits.y)) *
                  a_look.y;
    float sparks = smoothstep(kNoSparkScale, kSparkScale, a_traits.y) * a_traits.z;
    v_traits = vec4(a_clock.y, vigor, a_traits.z, sparks);
    vec2 still = vec2(0.5, 0.0);
    v_beat = vec4(
        Rising(still, kSwayRate, v_lattice.yz + kSwayShift, v_lattice.x, a_clock.y),
        Rising(still, kFlickerRate, v_lattice.yz + kFlickerShift, v_lattice.x, a_clock.y) + 0.5,
        a_look.x, a_look.z);
    float turn = a_tone.x * kRadiansPerDegree;
    v_tone = vec4(cos(turn), sin(turn), a_tone.y, a_look.w);
    v_fog_kept = mix(1.0, FogKeptPart(drawn.w), a_traits.w);
}
)GLSL";

constexpr std::string_view kFragmentShader = R"GLSL(
in vec2 v_local;
flat in ivec3 v_lattice;
flat in vec4 v_traits;
flat in vec4 v_beat;
flat in vec4 v_tone;
in float v_fog_kept;

out vec4 frag_color;

// ── la boîte du corps : hors d'elle, seule la lueur se calcule. Elle tient
// au moins tant de demi-largeurs, pour une flamme réglée trapue ──────────────
const float kBodyHalfWidth = 0.8;
const float kBodyHalfWidths = 3.7;
const float kBodyBottom = -0.1;
const float kBodyTop = 1.55;

// ── une flamme qui prend : sa hauteur et sa largeur à force nulle, et la
// force à laquelle elle a fini de paraître ──────────────────────────────────
const float kKindleHeight = 0.3;
const float kKindleWidth = 0.55;
const float kKindleShown = 0.25;

// ── le fléchissement, qui monte avec le flux et grandit avec la hauteur ─────
const float kBendCells = 1.4;
const int kBendRate = 2;
const float kBendReach = 1.0;
const float kBendPower = 1.4;
// Le balancement d'ensemble, lui, arrive tout tiré du nuanceur de sommets.
const float kSwayReach = 0.4;
const float kLeanTop = 1.6;

// ── l'enveloppe : large au pied, ventrue juste au-dessus, puis effilée ──────
const float kBaseWidth = 0.85;
const float kBellyHeight = 0.12;
const float kTaperPower = 1.35;
// Le pied s'arrondit : son bord bas est une parabole, plus basse au milieu.
const float kFootRound = 0.10;
const float kFootDrop = 0.04;
const float kFootSoftness = 0.05;

// ── la turbulence : trois octaves qui ne montent pas à la même allure ───────
const float kGrainAcross = 1.6;
const float kGrainAlong = 2.2;
const int kOctaves = 3;
const int kOctaveRates[3] = int[3](3, 7, 15);
// La somme des poids des octaves : un demi, un quart, un huitième.
const float kOctaveWeights = 0.875;
const float kTurbulenceAtBase = 0.3;
const float kTurbulenceRise = 1.15;
const float kTurbulenceTop = 1.5;
// Les langues détachées s'éteignent entre ces deux hauteurs.
const float kTongueFadeFrom = 1.0;
const float kTongueFadeTo = 1.45;

// ── les veines : des stries plus sombres qui montent dans le corps, pleines
// à partir de la seconde hauteur ────────────────────────────────────────────
const float kStreakAcross = 3.0;
const float kStreakAlong = 1.3;
const int kStreakRate = 4;
const float kStreakDepth = 0.7;
const float kStreakFrom = 0.05;
const float kStreakFull = 0.5;

// ── chaque nappe de bruit lit son propre coin du treillis ───────────────────
const ivec2 kBendShift = ivec2(101, 0);
const ivec2 kOctaveShift = ivec2(31, 57);
const ivec2 kStreakShift = ivec2(401, 91);
const ivec2 kSparkShift = ivec2(0, 977);

// ── la chaleur, de zéro au bord à un dans le cœur ───────────────────────────
const float kEdgeSoftness = 0.09;
const float kHeatGain = 1.2;
// Elle retombe vers la pointe, entre ces deux hauteurs.
const float kCoolAtTop = 0.5;
const float kCoolFrom = 0.15;
const float kCoolTo = 1.1;
// Et le cœur bas la pousse, là où le champ passe ces deux seuils.
const float kCoreBoost = 0.2;
const float kCoreFrom = 0.35;
const float kCoreTo = 0.9;
// Le pied est plus sombre et plus transparent : le combustible n'y a pas pris.
const float kFootHeight = 0.10;
const float kFootHeat = 0.7;
const float kFootAlpha = 0.8;

// ── la couleur, par paliers de chaleur ──────────────────────────────────────
const vec3 kEmber = vec3(0.75, 0.12, 0.01);
const vec3 kRed = vec3(0.98, 0.32, 0.03);
const vec3 kOrange = vec3(1.0, 0.58, 0.08);
const vec3 kYellow = vec3(1.0, 0.82, 0.24);
const vec3 kPale = vec3(1.0, 0.97, 0.68);
const float kRedHeat = 0.18;
const float kOrangeHeat = 0.42;
const float kYellowHeat = 0.68;
// Ce que la flamme recouvre de ce qui est derrière elle : son cœur presque
// tout, son bord un peu moins, et le reste s'ajoute.
const float kCoverAtEdge = 0.75;
const float kCoverAtCore = 0.95;

// ── les braises : chaque place en lâche une par seconde, ou aucune ──────────
const int kSparkSlots = 3;
const int kSparkSlotStride = 11;
const float kSparkChance = 0.45;
const float kSparkSize = 0.014;
// Une braise ne tombe jamais sous cette part d'un pixel : elle scintillerait.
const float kSparkPixels = 0.7;
const vec3 kSparkColor = vec3(1.0, 0.72, 0.3);
const float kSparkHalfWidth = 0.6;
const float kSparkBirthHeight = 0.55;
// Où elle naît en travers, en demi-largeurs, et de combien elle s'écarte.
const float kSparkSpread = 1.2;
const float kSparkDrift = 0.7;
// Sa montée sur sa seconde de vie, tirée entre deux bornes, et qui s'accélère.
const float kSparkClimbLow = 0.55;
const float kSparkClimbSpan = 0.5;
const float kSparkClimbGain = 0.4;
// Elle ondule en montant, paraît vite et s'éteint en douceur.
const float kSparkWobble = 0.03;
const float kSparkWobbleTurns = 9.0;
const float kSparkAppears = 0.08;
const float kSparkFadePower = 1.5;
const float kFullTurn = 6.2832;

// ── la lueur : un disque large et un éclat serré, qui battent avec la flamme
const float kHaloCentre = 0.45;
const float kHaloRadius = 1.5;
const float kHaloKindled = 0.6;
const float kGleamRadius = 0.6;
const float kHaloStrength = 0.2;
const float kGleamStrength = 0.15;
const float kHaloSteady = 0.75;
const vec3 kHaloColor = vec3(1.0, 0.6, 0.2);

// Sous ce seuil, le fragment n'apporte rien : un sur deux cent cinquante-cinq.
const float kFaintest = 1.0 / 255.0;

// Le bruit qui monte, à l'heure de cette flamme et sur son treillis.
float Flowing(vec2 point, int rate, ivec2 shift) {
    return Rising(point, rate, v_lattice.yz + shift, v_lattice.x, v_traits.x);
}

// Ce qu'un bruit dont la case mesure `cell` hauteurs de flamme garde de son
// relief quand un pixel en couvre `pixel` : rien sous deux pixels par case.
float Kept(float cell, float pixel) {
    return clamp(cell / (2.0 * pixel) - 0.5, 0.0, 1.0);
}

vec3 ColorOfHeat(float heat) {
    vec3 color = mix(kEmber, kRed, clamp(heat / kRedHeat, 0.0, 1.0));
    color = mix(color, kOrange, clamp((heat - kRedHeat) / (kOrangeHeat - kRedHeat), 0.0, 1.0));
    color = mix(color, kYellow, clamp((heat - kOrangeHeat) / (kYellowHeat - kOrangeHeat), 0.0, 1.0));
    return mix(color, kPale, clamp((heat - kYellowHeat) / (1.0 - kYellowHeat), 0.0, 1.0));
}

// LA COULEUR TOURNÉE ET AVIVÉE DU RÉGLAGE : la teinte tourne autour de l'axe
// des gris, qui garde la clarté ; la vivacité s'éloigne ou se rapproche du gris
// de même clarté.
const float kThird = 1.0 / 3.0;
const float kRootThird = 0.57735;
const vec3 kLuma = vec3(0.299, 0.587, 0.114);

vec3 Toned(vec3 color) {
    float c = v_tone.x;
    float s = v_tone.y;
    float spread = kThird * (1.0 - c);
    float lead = c + spread;
    float ahead = spread + kRootThird * s;
    float behind = spread - kRootThird * s;
    vec3 turned = vec3(dot(color, vec3(lead, behind, ahead)), dot(color, vec3(ahead, lead, behind)),
                       dot(color, vec3(behind, ahead, lead)));
    float grey = dot(turned, kLuma);
    return max(mix(vec3(grey), turned, v_tone.z), vec3(0.0));
}

void main() {
    float vigor = v_traits.y;
    float strength = v_traits.z;
    ivec2 seed = v_lattice.yz;
    float half_width = v_beat.z;
    float body_half_width = max(kBodyHalfWidth, kBodyHalfWidths * half_width);
    // Ce qu'un pixel d'écran couvre, en hauteurs de flamme : de quoi effacer le
    // détail qu'il ne peut pas montrer, au lieu de le laisser fourmiller.
    float pixel = max(fwidth(v_local.y), 0.00001);
    float grown = mix(kKindleHeight, 1.0, strength);
    float wide = mix(kKindleWidth, 1.0, strength);

    vec3 color = vec3(0.0);
    float cover = 0.0;

    if (abs(v_local.x) < body_half_width && v_local.y > kBodyBottom && v_local.y < kBodyTop * grown) {
        float h = v_local.y / grown;
        float fine = pixel / grown;
        float lean = clamp(h, 0.0, kLeanTop);
        float bend = Flowing(vec2(0.5, h * kBendCells), kBendRate, kBendShift) * 2.0 *
                     half_width * kBendReach * pow(lean, kBendPower) * vigor;
        float sway = v_beat.x * 2.0 * half_width * kSwayReach * lean * lean;
        float x = v_local.x - bend - sway;
        float across = x / (half_width * wide);

        float tall = clamp(h, 0.0, 1.0);
        float envelope = (kBaseWidth + (1.0 - kBaseWidth) * smoothstep(0.0, kBellyHeight, h)) *
                         (1.0 - pow(tall, kTaperPower));

        vec2 grain = vec2(x / half_width * kGrainAcross, h * kGrainAlong);
        // La case du grain est plus étroite que haute : c'est sa largeur qui
        // décide de ce qu'un pixel peut en montrer.
        float grain_cell = min(1.0 / kGrainAlong, half_width / kGrainAcross);
        float turbulence = 0.0;
        float frequency = 1.0;
        float weight = 0.5;
        for (int octave = 0; octave < kOctaves; ++octave) {
            turbulence += Flowing(grain * frequency, kOctaveRates[octave], kOctaveShift * octave) *
                          weight * Kept(grain_cell / frequency, fine);
            frequency *= 2.0;
            weight *= 0.5;
        }
        turbulence /= kOctaveWeights;

        float field = envelope - abs(across) +
                      turbulence * 2.0 *
                          (kTurbulenceAtBase + kTurbulenceRise * clamp(h, 0.0, kTurbulenceTop)) *
                          vigor;
        float foot_line = kFootRound * across * across - kFootDrop;
        field *= smoothstep(0.0, kFootSoftness, h - foot_line) *
                 (1.0 - smoothstep(kTongueFadeFrom, kTongueFadeTo, h));

        float streak = Flowing(vec2(x / half_width * kStreakAcross, h * kStreakAlong),
                               kStreakRate, kStreakShift) + 0.5;
        float veined = 1.0 - kStreakDepth * Kept(half_width / kStreakAcross, fine) *
                                 (1.0 - streak) * smoothstep(kStreakFrom, kStreakFull, h);

        float heat = clamp(field * kHeatGain, 0.0, 1.0) *
                     (1.0 - kCoolAtTop * smoothstep(kCoolFrom, kCoolTo, h));
        heat = clamp(heat + kCoreBoost * smoothstep(kCoreFrom, kCoreTo, field) * (1.0 - tall),
                     0.0, 1.0);
        float foot = smoothstep(0.0, kFootHeight, h);
        heat *= veined * mix(kFootHeat, 1.0, foot);

        float alpha = smoothstep(0.0, kEdgeSoftness, field) *
                      smoothstep(0.0, kKindleShown, strength) * mix(kFootAlpha, 1.0, foot);
        cover = alpha * mix(kCoverAtEdge, kCoverAtCore, heat);
        color = ColorOfHeat(heat) * alpha;
    }

    if (v_traits.w > 0.0 && abs(v_local.x) < kSparkHalfWidth && v_local.y > kSparkBirthHeight) {
        for (int slot = 0; slot < kSparkSlots; ++slot) {
            // Chaque place bat sa seconde avec son propre retard.
            float late = Hash(seed + kSparkShift + ivec2(slot));
            float age = v_traits.x + late;
            ivec2 draw = ivec2(v_lattice.x + int(floor(age)), seed.y + slot * kSparkSlotStride);
            age = fract(age);
            if (Hash(draw + ivec2(0, 1)) > kSparkChance * v_beat.w) {
                continue;
            }
            float start = (Hash(draw + ivec2(0, 2)) - 0.5) * half_width * kSparkSpread;
            float drift = (Hash(draw + ivec2(0, 3)) - 0.5) * kSparkDrift;
            float climb = kSparkClimbLow + kSparkClimbSpan * Hash(draw + ivec2(0, 4));
            vec2 place = vec2(start + drift * age * age +
                                  kSparkWobble * sin(age * kSparkWobbleTurns + late * kFullTurn),
                              kSparkBirthHeight + climb * age * (1.0 + kSparkClimbGain * age));
            float size = max(kSparkSize, kSparkPixels * pixel);
            vec2 apart = v_local - place;
            color += kSparkColor * exp(-dot(apart, apart) / (size * size)) *
                     pow(1.0 - age, kSparkFadePower) * smoothstep(0.0, kSparkAppears, age) *
                     v_traits.w;
        }
    }

    float radius = length(vec2(v_local.x, v_local.y - kHaloCentre * grown));
    float halo = clamp(1.0 - radius / (kHaloRadius * mix(kHaloKindled, 1.0, strength)), 0.0, 1.0);
    float gleam = clamp(1.0 - radius / kGleamRadius, 0.0, 1.0);
    color += kHaloColor * (halo * halo * kHaloStrength + gleam * gleam * gleam * kGleamStrength) *
             (kHaloSteady + (1.0 - kHaloSteady) * v_beat.y) * strength * v_tone.w;
    color = Toned(color);

    // LE BROUILLARD L'ÉTEINT au lieu de la teindre : une flamme lointaine se
    // fond dans le brouillard déjà peint derrière elle.
    color *= v_fog_kept;
    cover *= v_fog_kept;
    if (max(max(color.r, color.g), max(color.b, cover)) < kFaintest) {
        discard;
    }
    frag_color = vec4(color, cover);
}
)GLSL";

constexpr std::size_t kVerticesPerFlame = 6;
// Les six sommets d'un panneau, pris dans ses quatre coins : deux triangles
// qui partagent la diagonale du premier au troisième.
constexpr std::array<std::size_t, kVerticesPerFlame> kPanelVertexOrder = {0, 1, 2, 0, 2, 3};

// LES SECONDES ENTIÈRES SE REPLIENT avant de passer par un flottant, qui ne
// compte exactement que jusqu'à seize millions : quarante-huit jours.
constexpr double kClockWrapSeconds = 4194304.0;

float SquaredDistance(const glm::vec3& left, const glm::vec3& right) {
  const glm::vec3 delta = left - right;
  return glm::dot(delta, delta);
}

}  // namespace

struct FlameRenderer::FlameVertex {
  glm::vec3 position;
  // D'où le sommet prend sa profondeur, et rien d'autre.
  glm::vec3 depth_position;
  glm::vec2 local;
  glm::vec2 clock;
  glm::vec4 traits;
  // Voir `a_look` et `a_tone`.
  glm::vec4 look;
  glm::vec2 tone;
};

FlameRenderer::FlameRenderer() = default;

FlameRenderer::FlameRenderer(FlameRenderer&& other) noexcept
    : program_(std::move(other.program_)),
      vertex_array_(other.vertex_array_),
      vertex_buffer_(other.vertex_buffer_),
      ordered_(std::move(other.ordered_)),
      vertices_(std::move(other.vertices_)) {
  other.vertex_array_ = 0;
  other.vertex_buffer_ = 0;
}

FlameRenderer& FlameRenderer::operator=(FlameRenderer&& other) noexcept {
  if (this != &other) {
    Release();
    program_ = std::move(other.program_);
    vertex_array_ = other.vertex_array_;
    vertex_buffer_ = other.vertex_buffer_;
    ordered_ = std::move(other.ordered_);
    vertices_ = std::move(other.vertices_);
    other.vertex_array_ = 0;
    other.vertex_buffer_ = 0;
  }
  return *this;
}

FlameRenderer::~FlameRenderer() { Release(); }

void FlameRenderer::Release() noexcept {
  if (vertex_buffer_ != 0) {
    glDeleteBuffers(1, &vertex_buffer_);
    vertex_buffer_ = 0;
  }
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<FlameRenderer> FlameRenderer::Create() {
  // Chaque nuanceur s'assemble de sa ligne de version, des morceaux qu'il
  // partage, puis de son propre corps.
  const std::string vertex = std::string(kVersion) + std::string(kFogVertexGlsl) +
                             std::string(kNoiseGlsl) + std::string(kVertexShader);
  const std::string fragment =
      std::string(kVersion) + std::string(kNoiseGlsl) + std::string(kFragmentShader);
  auto program = GlProgram::Link(vertex, fragment);
  if (!program) {
    return std::unexpected(program.error());
  }

  FlameRenderer renderer;
  renderer.program_ = std::move(*program);
  glGenVertexArrays(1, &renderer.vertex_array_);
  glGenBuffers(1, &renderer.vertex_buffer_);

  glBindVertexArray(renderer.vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, renderer.vertex_buffer_);
  const auto stride = static_cast<GLsizei>(sizeof(FlameVertex));
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, depth_position)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, local)));
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, clock)));
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, traits)));
  glEnableVertexAttribArray(5);
  glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, look)));
  glEnableVertexAttribArray(6);
  glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<void*>(offsetof(FlameVertex, tone)));
  glBindVertexArray(0);
  return renderer;
}

void FlameRenderer::Draw(const Camera& camera, std::span<const DrawnFlame> flames,
                         float aspect_ratio, const SceneFog& fog) {
  ordered_.clear();
  for (const DrawnFlame& flame : flames) {
    if (flame.strength > 0.0F && flame.scale > 0.0F) {
      ordered_.push_back(&flame);
    }
  }
  if (ordered_.empty() || vertex_array_ == 0) {
    return;
  }
  const BillboardBasis basis = MakeBillboardBasis(camera);
  const glm::vec3 eye = camera.Position();
  // De la plus LOINTAINE à la plus proche : elles se recouvrent à demi.
  std::ranges::stable_sort(ordered_, [&eye](const DrawnFlame* left, const DrawnFlame* right) {
    return SquaredDistance(left->anchor, eye) > SquaredDistance(right->anchor, eye);
  });

  vertices_.clear();
  for (const DrawnFlame* flame : ordered_) {
    const mapedit::FlameLook& look = flame->look;
    const std::array<glm::vec2, 4> locals = FlamePanelLocals(look);
    const std::array<glm::vec2, 4> pixels = FlamePanelPixels(flame->scale, look);
    const std::array<glm::vec3, 4> corners = BillboardCorners(pixels, flame->anchor, basis);
    const std::array<glm::vec3, 4> depth_corners =
        BillboardDepthCorners(pixels, flame->anchor, basis);
    const double whole_seconds = std::floor(flame->clock_seconds);
    const glm::vec2 clock{static_cast<float>(std::fmod(whole_seconds, kClockWrapSeconds)),
                          static_cast<float>(flame->clock_seconds - whole_seconds)};
    const glm::vec4 traits{static_cast<float>(flame->seed), flame->scale,
                           std::min(flame->strength, 1.0F), flame->fogged ? 1.0F : 0.0F};
    const glm::vec4 shape{FlameHalfWidthRatio(look), look.agitation, look.embers, look.halo};
    const glm::vec2 tone{look.hue_degrees, look.saturation};
    for (const std::size_t corner : kPanelVertexOrder) {
      vertices_.push_back(FlameVertex{corners[corner], depth_corners[corner], locals[corner], clock,
                                      traits, shape, tone});
    }
  }

  glBindVertexArray(vertex_array_);
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(FlameVertex)),
               vertices_.data(), GL_STREAM_DRAW);

  // ELLE ÉPROUVE LA PROFONDEUR SANS L'ÉCRIRE, et sa couleur arrive déjà
  // multipliée par son alpha : la part qu'elle recouvre et la part qu'elle
  // ajoute se règlent ainsi par fragment, d'un seul mélange.
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  program_.Use();
  program_.SetMatrix4("u_view_projection",
                      camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix());
  SetFogUniforms(program_, fog);
  glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));

  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glBindVertexArray(0);
}

}  // namespace ro::render
