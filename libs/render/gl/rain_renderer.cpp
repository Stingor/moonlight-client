#include "ro/render/rain_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

#include <glad/glad.h>

namespace ro::render {
namespace {

constexpr std::string_view kVersion = "#version 330 core\n";

// Le plus de gouttes et d'éclaboussures à la fois, en pleine averse.
constexpr float kMostDrops = 9000.0F;
constexpr float kMostSplashes = 4200.0F;
constexpr int kVerticesPerQuad = 6;

// L'HORLOGE SE REPLIE avant de passer par un flottant : une heure, en
// millisecondes, garde la milliseconde exacte.
constexpr std::uint32_t kClockWrapMs = 3600000;

constexpr int kCoverUnit = 0;

// CE QUE LES DEUX NUANCEURS PARTAGENT : le carré où il pleut, et le tirage.
constexpr std::string_view kShared = R"GLSL(
uniform mat4 u_view_projection;
uniform vec3 u_eye;
uniform vec3 u_look_at;
uniform float u_seconds;
uniform float u_water_height;

// Le côté du carré où il pleut, en unités du monde.
const float kRainSide = 420.0;

const vec2 kCorners[6] = vec2[6](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
                                 vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

// Trois tirages de zéro à un, d'un rang et d'un tour.
vec3 Draw3(uint rank, uint turn) {
    uint state = rank * 747796405u + turn * 2891336453u + 277803737u;
    vec3 drawn;
    for (int index = 0; index < 3; ++index) {
        state = state * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        drawn[index] = float((word >> 22u) ^ word) / 4294967295.0;
    }
    return drawn;
}

// LE POINT DU CARRÉ le plus proche de la caméra parmi tous ceux que ce tirage
// répète d'un carré à l'autre : la caméra avance, la goutte reste.
vec2 PlaceInSquare(vec2 drawn) {
    vec2 start = u_look_at.xz - kRainSide * 0.5;
    return start + mod(drawn * kRainSide - start, kRainSide);
}

// Elle s'efface vers le bord du carré, qui ne se voit donc pas.
float FadeToEdge(vec2 place) {
    vec2 from_center = abs(place - u_look_at.xz) / (kRainSide * 0.5);
    return 1.0 - smoothstep(0.7, 1.0, max(from_center.x, from_center.y));
}

// Où tombe ce qui tombe là : ce que le ciel voit, ou la nappe au-dessus.
float LandingHeight(vec2 place) {
    return max(SkyCoverHeight(place), u_water_height);
}
)GLSL";

constexpr std::string_view kDropVertexShader = R"GLSL(
uniform float u_pixel_angle;

out float v_alpha;
out vec2 v_across;

const float kFallHeight = 230.0;
// En unités du monde par seconde, et ce qu'une goutte laisse voir de sa chute.
const float kFallSpeed = 420.0;
const float kStreakLength = 11.0;
const float kHalfWidth = 0.028;
// Un filet ne passe pas sous cette largeur à l'écran : il scintillerait.
const float kHalfPixels = 0.55;
const vec3 kWind = vec3(0.10, -1.0, 0.04);

void main() {
    uint rank = uint(gl_InstanceID);
    vec3 fixed_draw = Draw3(rank, 0u);
    float speed = mix(0.85, 1.15, fixed_draw.y);
    float fall = u_seconds * kFallSpeed * speed / kFallHeight + fixed_draw.x;
    vec3 drawn = Draw3(rank, uint(floor(fall)) + 1u);
    float fallen = fract(fall) * kFallHeight;

    vec3 way = normalize(kWind);
    vec2 landing = PlaceInSquare(drawn.xy);
    float ground = LandingHeight(landing);
    // LA CHUTE SE COMPTE DEPUIS LE SOL DE SA PLACE, et le vent l'y mène droit.
    float above = kFallHeight - fallen;
    vec3 foot = vec3(landing.x, ground, landing.y) - kWind * above;
    vec3 head = foot - way * min(kStreakLength, kFallHeight - above + 0.01);

    vec2 corner = kCorners[gl_VertexID];
    vec3 place = mix(foot, head, corner.y);
    vec3 toward_eye = u_eye - place;
    float distance_to_eye = length(toward_eye);
    vec3 side = normalize(cross(way, toward_eye));
    float seen_half = kHalfPixels * u_pixel_angle * distance_to_eye;
    float half_width = max(kHalfWidth, seen_half);
    v_across = corner;
    // Un filet élargi à l'écran pâlit d'autant.
    v_alpha = FadeToEdge(landing) * clamp(kHalfWidth / half_width, 0.55, 1.0);
    gl_Position = u_view_projection * vec4(place + side * corner.x * half_width, 1.0);
}
)GLSL";

constexpr std::string_view kDropFragmentShader = R"GLSL(
in float v_alpha;
in vec2 v_across;
uniform vec3 u_color;
out vec4 frag_color;

void main() {
    // Plein à la pointe, effacé vers la queue et vers les bords.
    float shape = (1.0 - v_across.y) * (1.0 - v_across.x * v_across.x * 0.6);
    frag_color = vec4(u_color, v_alpha * shape * 0.55);
}
)GLSL";

constexpr std::string_view kSplashVertexShader = R"GLSL(
out vec2 v_plane;
out float v_age;
out float v_alpha;
flat out int v_kind;

const float kLifeSeconds = 0.42;
// Une éclaboussure sur deux est une COURONNE debout, l'autre un ROND couché.
// Sur l'eau, toutes sont des ronds, plus larges et plus longs.
const int kRing = 0;
const int kCrown = 1;

void main() {
    uint rank = uint(gl_InstanceID);
    vec3 fixed_draw = Draw3(rank, 7u);
    float beat = u_seconds / kLifeSeconds + fixed_draw.x;
    vec3 drawn = Draw3(rank, uint(floor(beat)) + 11u);
    v_age = fract(beat);
    vec2 landing = PlaceInSquare(drawn.xy);
    float cover = SkyCoverHeight(landing);
    bool on_water = u_water_height > cover;
    v_kind = on_water || (rank & 1u) == 0u ? kRing : kCrown;
    float size = mix(0.7, 1.3, drawn.z);

    vec2 corner = kCorners[gl_VertexID];
    vec3 place = vec3(landing.x, max(cover, u_water_height) + 0.25, landing.y);
    if (v_kind == kRing) {
        v_plane = vec2(corner.x, corner.y * 2.0 - 1.0);
        float radius = size * (on_water ? 2.0 : 1.1);
        place.xz += v_plane * radius;
    } else {
        v_plane = corner;
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), u_eye - place));
        place += right * corner.x * size * 1.1 + vec3(0.0, corner.y * size * 1.9, 0.0);
    }
    v_alpha = FadeToEdge(landing) * (on_water ? 0.22 : 0.6);
    gl_Position = u_view_projection * vec4(place, 1.0);
}
)GLSL";

constexpr std::string_view kSplashFragmentShader = R"GLSL(
in vec2 v_plane;
in float v_age;
in float v_alpha;
flat in int v_kind;
uniform vec3 u_color;
out vec4 frag_color;

void main() {
    float shape;
    if (v_kind == 0) {
        // LE ROND s'élargit et s'amincit.
        float from_rim = abs(length(v_plane) - mix(0.15, 0.9, sqrt(v_age)));
        shape = 1.0 - smoothstep(0.0, mix(0.22, 0.08, v_age), from_rim);
    } else {
        // LA COURONNE : quelques gouttes qui partent du pied, montent et retombent.
        shape = 0.0;
        for (int jet = -2; jet <= 2; ++jet) {
            float lean = float(jet) * 0.42;
            float lift = (1.0 - 0.18 * abs(float(jet))) * 4.0 * v_age * (1.0 - v_age) * 0.85;
            vec2 bead = vec2(lean * v_age * 1.8, lift);
            shape += 1.0 - smoothstep(0.03, 0.13, length(v_plane - bead));
        }
        shape = min(shape, 1.0);
    }
    frag_color = vec4(u_color, v_alpha * shape * (1.0 - v_age));
}
)GLSL";

// La couleur de l'eau qui tombe, sous un ciel plein.
constexpr glm::vec3 kRainColor{0.78F, 0.85F, 0.93F};
// Plus bas que toute carte : il n'y a pas de nappe.
constexpr float kNoWater = -1.0e9F;

}  // namespace

RainRenderer::RainRenderer(RainRenderer&& other) noexcept { *this = std::move(other); }

RainRenderer& RainRenderer::operator=(RainRenderer&& other) noexcept {
  if (this != &other) {
    Release();
    drops_ = std::move(other.drops_);
    splashes_ = std::move(other.splashes_);
    vertex_array_ = std::exchange(other.vertex_array_, 0);
  }
  return *this;
}

RainRenderer::~RainRenderer() { Release(); }

void RainRenderer::Release() noexcept {
  if (vertex_array_ != 0) {
    glDeleteVertexArrays(1, &vertex_array_);
    vertex_array_ = 0;
  }
}

core::Result<RainRenderer> RainRenderer::Create() {
  const std::string shared =
      std::string(kVersion) + std::string(kSkyCoverGlsl) + std::string(kShared);
  auto drops = GlProgram::Link(shared + std::string(kDropVertexShader),
                               std::string(kVersion) + std::string(kDropFragmentShader));
  if (!drops) {
    return std::unexpected(drops.error());
  }
  auto splashes = GlProgram::Link(shared + std::string(kSplashVertexShader),
                                  std::string(kVersion) + std::string(kSplashFragmentShader));
  if (!splashes) {
    return std::unexpected(splashes.error());
  }
  RainRenderer renderer;
  renderer.drops_ = std::move(*drops);
  renderer.splashes_ = std::move(*splashes);
  glGenVertexArrays(1, &renderer.vertex_array_);
  return renderer;
}

void RainRenderer::Draw(const Camera& camera, float aspect_ratio, const SkyCoverMap& cover,
                        float strength, std::optional<float> water_height,
                        const glm::vec3& sky_light, std::uint32_t now_ms) const {
  if (strength <= 0.0F || vertex_array_ == 0 || camera.orthographic()) {
    return;
  }
  std::array<GLint, 4> viewport{};
  glGetIntegerv(GL_VIEWPORT, viewport.data());
  const float pixel_angle = 2.0F * std::tan(glm::radians(camera.fov_degrees) / 2.0F) /
                            static_cast<float>(std::max(viewport[3], 1));
  const glm::mat4 view_projection = camera.ProjectionMatrix(aspect_ratio) * camera.ViewMatrix();

  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
  glBindVertexArray(vertex_array_);
  const auto paint = [&](const GlProgram& program, float most) {
    program.Use();
    program.SetMatrix4("u_view_projection", view_projection);
    program.SetVector3("u_eye", camera.Position());
    program.SetVector3("u_look_at", camera.look_at);
    program.SetFloat("u_seconds", static_cast<float>(now_ms % kClockWrapMs) / 1000.0F);
    program.SetFloat("u_water_height", water_height.value_or(kNoWater));
    program.SetFloat("u_pixel_angle", pixel_angle);
    program.SetVector3("u_color", kRainColor * sky_light);
    cover.SetUniforms(program, kCoverUnit);
    glDrawArraysInstanced(GL_TRIANGLES, 0, kVerticesPerQuad,
                          static_cast<GLsizei>(most * std::min(strength, 1.0F)));
  };
  paint(splashes_, kMostSplashes);
  paint(drops_, kMostDrops);

  glBindVertexArray(0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
}

}  // namespace ro::render
