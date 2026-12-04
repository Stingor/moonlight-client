#include "ro/render/foliage_wind.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <numbers>

#include "ro/core/ascii.h"

namespace ro::render {
namespace {

using namespace foliage_wind;

// LES MOTS D'UN FEUILLAGE, en CP949 : arbre, feuille d'arbre, buisson (deux
// graphies), liane, herbe, fleur, mauvaise herbe, palmier, conifère, roseau.
constexpr std::array<std::string_view, 11> kSwayingWords = {
    "\xB3\xAA\xB9\xAB",          // 나무
    "\xB3\xAA\xB9\xB5\xC0\xD9",  // 나뭇잎
    "\xB4\xFD\xBA\xD2",          // 덤불
    "\xB4\xFD\xBA\xED",          // 덤블
    "\xB3\xD5\xC4\xF0",          // 넝쿨
    "\xC7\xAE",                  // 풀
    "\xB2\xC9",                  // 꽃
    "\xC0\xE2\xC3\xCA",          // 잡초
    "\xBE\xDF\xC0\xDA",          // 야자
    "\xC4\xA7\xBF\xB1\xBC\xF6",  // 침엽수
    "\xB0\xA5\xB4\xEB",          // 갈대
};
// Et en lettres latines, comparées en minuscules.
constexpr std::array<std::string_view, 9> kSwayingLatinWords = {
    "tree", "bush", "grass", "flower", "leaf", "vine", "palm", "plant", "reed"};

// CE QUE LE BOIS FAIT SANS FEUILLES : pilier, socle, caisse, clôture, pièce,
// souche, chaise, porte, pont, maison, mur, planche, tonneau ou rondin,
// étagère, table, lampadaire, bol, hache, scie, pierre précieuse, entrée, pied
// de tronc, support (graphie fautive), habitation, grand champignon. 🔴 나무 DIT
// AUSSI « BOIS » : sans eux, un ponton ou un tonneau de bois ondulerait comme un
// arbre.
constexpr std::array<std::string_view, 25> kStillWords = {
    "\xB1\xE2\xB5\xD5",          // 기둥
    "\xB9\xDE\xC4\xA7",          // 받침
    "\xBB\xF3\xC0\xDA",          // 상자
    "\xBF\xEF\xC5\xB8\xB8\xAE",  // 울타리
    "\xC1\xB6\xB0\xA2",          // 조각
    "\xB5\xEE\xB0\xC9",          // 등걸
    "\xC0\xC7\xC0\xDA",          // 의자
    "\xB9\xAE",                  // 문
    "\xB4\xD9\xB8\xAE",          // 다리
    "\xC1\xFD",                  // 집
    "\xBA\xAE",                  // 벽
    "\xC6\xC7",                  // 판
    "\xC5\xEB",                  // 통
    "\xBC\xB1\xB9\xDD",          // 선반
    "\xBD\xC4\xC5\xB9",          // 식탁
    "\xB0\xA1\xB7\xCE\xB5\xEE",  // 가로등
    "\xB1\xD7\xB8\xA9",          // 그릇
    "\xB5\xB5\xB3\xA2",          // 도끼
    "\xC5\xE9",                  // 톱
    "\xBA\xB8\xBC\xAE",          // 보석
    "\xC0\xD4\xB1\xB8",          // 입구
    "\xB9\xD8\xB5\xD5",          // 밑둥
    "\xB9\xD9\xC4\xA7",          // 바침
    "\xB9\xCE\xB0\xA1",          // 민가
    "\xC5\xAB\xB9\xF6\xBC\xB8",  // 큰버섯
};
constexpr std::array<std::string_view, 4> kStillLatinWords = {"pillar", "box", "fence", "stump"};

// Le premier octet d'un caractère CP949 sur deux octets.
constexpr unsigned char kFirstLeadByte = 0x81;

// La longueur du caractère CP949 qui commence à `at`.
std::size_t CharacterLength(std::string_view text, std::size_t at) {
  const bool lead = static_cast<unsigned char>(text[at]) >= kFirstLeadByte;
  return lead && at + 1 < text.size() ? 2 : 1;
}

// LE NOM SANS SON DOSSIER. Le second octet d'un caractère CP949 ne vaut jamais
// une barre oblique : la dernière sépare bien le dossier du nom.
std::string_view FileNameOf(std::string_view path) {
  const std::size_t separator = path.find_last_of("\\/");
  return separator == std::string_view::npos ? path : path.substr(separator + 1);
}

// Vrai quand `word` commence à une frontière de caractère de `name` : le second
// octet d'un caractère suivi du premier du suivant peut former un mot qui
// n'est pas dans le nom.
bool HasWord(std::string_view name, std::string_view word) {
  for (std::size_t at = 0; at < name.size(); at += CharacterLength(name, at)) {
    if (name.substr(at, word.size()) == word) {
      return true;
    }
  }
  return false;
}

template <std::size_t kCount>
bool HasAny(std::string_view name, const std::array<std::string_view, kCount>& words) {
  for (const std::string_view word : words) {
    if (HasWord(name, word)) {
      return true;
    }
  }
  return false;
}

constexpr float kTurn = 2.0F * std::numbers::pi_v<float>;

std::string Glsl(float value) { return std::format("{:#.9g}", value); }

// LE CALCUL, tel que le nuanceur l'écrit. Le témoin plus bas en est la copie,
// ligne pour ligne : une retouche de l'un se reporte dans l'autre.
constexpr std::string_view kWindBody = R"GLSL(
uniform float u_wind;
uniform float u_wind_seconds;

vec3 FoliageWindOffset(vec3 world) {
    vec2 direction = vec2(kDirectionX, kDirectionZ);
    float along = dot(world.xz, direction);
    float gust = sin(kTurn * u_wind_seconds / kGustPeriodSeconds - along * kGustRadiansPerUnit);
    float flutter = sin(kTurn * u_wind_seconds / kFlutterPeriodSeconds +
                        world.x * kFlutterRadiansPerUnitX + world.z * kFlutterRadiansPerUnitZ);
    vec2 sway = direction * (kGustUnits * gust + kFlutterUnits * flutter) * u_wind;
    return vec3(sway.x, 0.0, sway.y);
}

float FoliageSwayShare(float height_share) {
    return smoothstep(kRootedShare, 1.0, height_share);
}
)GLSL";

}  // namespace

bool ModelSwaysInWind(std::string_view rsm_file) {
  const std::string_view name = FileNameOf(rsm_file);
  const std::string lowered = core::AsciiLower(name);
  const bool leafy = HasAny(name, kSwayingWords) || HasAny(lowered, kSwayingLatinWords);
  const bool bare = HasAny(name, kStillWords) || HasAny(lowered, kStillLatinWords);
  return leafy && !bare;
}

bool TextureHasHoles(const formats::Image& image) {
  constexpr std::size_t kBytesPerPixel = 4;
  constexpr std::size_t kAlphaOffset = 3;
  for (std::size_t offset = kAlphaOffset; offset < image.pixels.size(); offset += kBytesPerPixel) {
    if (image.pixels[offset] == 0) {
      return true;
    }
  }
  return false;
}

float FoliageWindSeconds(std::uint64_t now_ms) {
  constexpr std::uint64_t kMillisecondsPerSecond = 1000;
  const auto wrap_ms = static_cast<std::uint64_t>(kClockWrapSeconds) * kMillisecondsPerSecond;
  return static_cast<float>(now_ms % wrap_ms) / static_cast<float>(kMillisecondsPerSecond);
}

std::string FoliageWindGlsl() {
  std::string text;
  text += std::format("const float kTurn = {};\n", Glsl(kTurn));
  text += std::format("const float kDirectionX = {};\n", Glsl(kDirectionX));
  text += std::format("const float kDirectionZ = {};\n", Glsl(kDirectionZ));
  text += std::format("const float kGustUnits = {};\n", Glsl(kGustUnits));
  text += std::format("const float kGustPeriodSeconds = {};\n", Glsl(kGustPeriodSeconds));
  text += std::format("const float kGustRadiansPerUnit = {};\n", Glsl(kGustRadiansPerUnit));
  text += std::format("const float kFlutterUnits = {};\n", Glsl(kFlutterUnits));
  text += std::format("const float kFlutterPeriodSeconds = {};\n", Glsl(kFlutterPeriodSeconds));
  text += std::format("const float kFlutterRadiansPerUnitX = {};\n", Glsl(kFlutterRadiansPerUnitX));
  text += std::format("const float kFlutterRadiansPerUnitZ = {};\n", Glsl(kFlutterRadiansPerUnitZ));
  text += std::format("const float kRootedShare = {};\n", Glsl(kRootedShare));
  text += kWindBody;
  return text;
}

glm::vec3 FoliageWindOffset(const glm::vec3& world, float wind_seconds, float strength) {
  const glm::vec2 direction(kDirectionX, kDirectionZ);
  const float along = glm::dot(glm::vec2(world.x, world.z), direction);
  const float gust =
      std::sin(kTurn * wind_seconds / kGustPeriodSeconds - along * kGustRadiansPerUnit);
  const float flutter =
      std::sin(kTurn * wind_seconds / kFlutterPeriodSeconds + world.x * kFlutterRadiansPerUnitX +
               world.z * kFlutterRadiansPerUnitZ);
  const glm::vec2 sway = direction * (kGustUnits * gust + kFlutterUnits * flutter) * strength;
  return {sway.x, 0.0F, sway.y};
}

float FoliageSwayShare(float height_share) {
  const float share = std::clamp((height_share - kRootedShare) / (1.0F - kRootedShare), 0.0F, 1.0F);
  return share * share * (3.0F - 2.0F * share);
}

bool StandsUpsideDown(const glm::mat4& instance) {
  return (instance * glm::vec4(0.0F, 1.0F, 0.0F, 0.0F)).y < 0.0F;
}

float ModelHeightShare(float model_y, float low_y, float high_y, bool upside_down) {
  if (!(high_y > low_y)) {
    return 0.0F;
  }
  const float share = std::clamp((model_y - low_y) / (high_y - low_y), 0.0F, 1.0F);
  return upside_down ? 1.0F - share : share;
}

}  // namespace ro::render
