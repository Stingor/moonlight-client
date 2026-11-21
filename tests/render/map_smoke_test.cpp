#include "ro/render/map_smoke.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/camera.h"
#include "ro/render/map_effect_math.h"
#include "ro/render/sprite_billboard.h"

using Catch::Approx;
using ro::render::ChimneySmokeLook;
using ro::render::EffectWorldQuad;
using ro::render::MapChimney;
using ro::render::MapEffectFrame;

namespace {

constexpr glm::vec3 kChimneyPlace{0.0F, -90.0F, 0.0F};
constexpr glm::vec3 kPlayerNear{0.0F, 0.0F, 0.0F};
constexpr glm::vec3 kPlayerFar{1000.0F, 0.0F, 0.0F};
constexpr MapEffectFrame kFrame{200, 200};
// Le premier pas où les bouffées renaissent : leur âge atteint cinquante.
constexpr int kFirstBirthTick = ro::render::kChimneyCycleSteps + 1;
// Le cycle le plus long : le repos le plus long qui se tire.
constexpr int kLongestCycleSteps =
    ro::render::kChimneyCycleSteps + ro::render::kChimneyRestSpreadSteps - 1;
// Le porteur d'une cheminée de la carte : aucun.
constexpr std::uint32_t kNoOwner = 0;
constexpr int kOpaque = 255;

// L'image du sprite des cheminées : un calque neutre, 64 × 64.
ChimneySmokeLook Look() {
  ChimneySmokeLook look;
  look.image.width = 64;
  look.image.height = 64;
  look.image.pixels.assign(static_cast<std::size_t>(64 * 64 * 4), 255);
  return look;
}

ro::render::BillboardBasis Basis() {
  ro::render::Camera camera;
  camera.pitch_degrees = 50.0F;
  camera.look_at = kFrame.ToWorld(kChimneyPlace);
  return ro::render::MakeBillboardBasis(camera);
}

std::vector<EffectWorldQuad> QuadsOf(const MapChimney& chimney) {
  std::vector<EffectWorldQuad> quads;
  chimney.AppendQuads(kFrame, Basis(), Look(), quads);
  return quads;
}

void Tick(MapChimney& chimney, std::uint32_t& draws, int ticks, glm::vec3 player = kPlayerNear) {
  for (int tick = 0; tick < ticks; ++tick) {
    chimney.Tick(player, draws);
  }
}

// L'alpha des bouffées peintes — elles ont toutes le même âge —, ou rien tant
// que la cheminée ne montre rien.
std::optional<int> AlphaOf(const MapChimney& chimney) {
  const std::vector<EffectWorldQuad> quads = QuadsOf(chimney);
  if (quads.empty()) {
    return std::nullopt;
  }
  return static_cast<int>(quads.front().tint[3]);
}

// Vrai au pas d'une renaissance : l'alpha des bouffées y remonte d'un coup à
// l'opaque.
bool BornBetween(std::optional<int> alpha_before, std::optional<int> alpha_after) {
  return alpha_after == kOpaque && alpha_before.value_or(0) < kOpaque;
}

// UN CYCLE : combien de pas jusqu'à la renaissance suivante, et l'alpha que les
// bouffées avaient au pas d'avant.
struct Cycle {
  int steps = 0;
  int last_alpha = 0;
};

// Mène la cheminée jusqu'à sa prochaine renaissance. Sans renaissance au bout
// du cycle le plus long, le compte de pas le dépasse.
Cycle TickToNextBirth(MapChimney& chimney, std::uint32_t& draws) {
  Cycle cycle;
  std::optional<int> alpha = AlphaOf(chimney);
  while (cycle.steps <= kLongestCycleSteps) {
    chimney.Tick(kPlayerNear, draws);
    ++cycle.steps;
    const std::optional<int> next = AlphaOf(chimney);
    if (BornBetween(alpha, next)) {
      cycle.last_alpha = alpha.value_or(0);
      return cycle;
    }
    alpha = next;
  }
  return cycle;
}

// L'angle, sur l'écran, du bord supérieur d'un quad : de son premier coin au
// second, mesuré de la droite de la caméra vers son bas.
float TopEdgeDegrees(const EffectWorldQuad& quad, const ro::render::BillboardBasis& basis) {
  const glm::vec3 edge = quad.corners[1] - quad.corners[0];
  return std::atan2(glm::dot(edge, -basis.up), glm::dot(edge, basis.right)) * 180.0F / 3.14159265F;
}

}  // namespace

TEST_CASE("une cheminée ne montre rien avant la renaissance du pas cinquante") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick - 1);
  CHECK(QuadsOf(chimney).empty());
  Tick(chimney, draws, 1);
  const std::size_t shown = QuadsOf(chimney).size();
  CHECK(shown >= 1);
  CHECK(shown <= ro::render::kChimneyPuffs);
}

TEST_CASE("le nombre de bouffées peintes est tiré entre une et quatre") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  std::set<std::size_t> seen;
  Tick(chimney, draws, kFirstBirthTick);
  for (int cycle = 0; cycle < 40; ++cycle) {
    const std::size_t shown = QuadsOf(chimney).size();
    CHECK(shown >= 1);
    CHECK(shown <= ro::render::kChimneyPuffs);
    seen.insert(shown);
    TickToNextBirth(chimney, draws);
  }
  CHECK(seen.size() >= 2);
}

TEST_CASE("une phase avance la première renaissance d'autant de pas") {
  constexpr std::int32_t kPhaseSteps = 20;
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace, kNoOwner, kPhaseSteps);
  Tick(chimney, draws, kFirstBirthTick - kPhaseSteps - 1);
  CHECK(QuadsOf(chimney).empty());
  Tick(chimney, draws, 1);
  CHECK_FALSE(QuadsOf(chimney).empty());
}

TEST_CASE(
    "un cycle dure de cinquante pas à son repos le plus long, et change d'un cycle à l'autre") {
  // L'alpha d'une bouffée au bout de cinquante pas : quinze retraits de quinze,
  // de l'âge trente-cinq au quarante-neuvième.
  constexpr int kFadedAlpha = 30;
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick);
  std::set<int> lengths;
  for (int cycle = 0; cycle < 40; ++cycle) {
    const Cycle next = TickToNextBirth(chimney, draws);
    CHECK(next.steps >= ro::render::kChimneyCycleSteps);
    CHECK(next.steps <= kLongestCycleSteps);
    // LE REPOS NE COUPE PAS UNE BOUFFÉE : elle a fini de s'effacer avant de
    // renaître.
    CHECK(next.last_alpha <= kFadedAlpha);
    lengths.insert(next.steps);
  }
  CHECK(lengths.size() >= 2);
}

TEST_CASE("une bouffée est large de soixante-quatre pixels à un septième, fois 1,5") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick);
  const std::vector<EffectWorldQuad> quads = QuadsOf(chimney);
  REQUIRE_FALSE(quads.empty());
  const float width = glm::length(quads.front().corners[1] - quads.front().corners[0]);
  CHECK(width == Approx(64.0F / 7.0F * 1.5F));
}

TEST_CASE("l'image est centrée sur son ancre, neuf unités au-dessus de l'objet") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick);
  const std::vector<EffectWorldQuad> quads = QuadsOf(chimney);
  REQUIRE_FALSE(quads.empty());
  const ro::render::BillboardBasis basis = Basis();
  // Au pas de la renaissance, l'écart est nul : l'ancre est le CENTRE de
  // l'image, neuf unités au-dessus de l'objet. Le chargeur du client retranche
  // la demi-image du décalage du calque, que le dessin rajoute.
  const glm::vec3 anchor = kFrame.ToWorld(kChimneyPlace + glm::vec3{0.0F, -9.0F, 0.0F});
  const glm::vec3 centre = (quads.front().corners[0] + quads.front().corners[1] +
                            quads.front().corners[2] + quads.front().corners[3]) *
                           0.25F;
  CHECK(glm::length(centre - (anchor + basis.forward)) <= 1e-3F);
  // Et l'image est à l'endroit : son haut au-dessus de son bas.
  float image_top = 0.0F;
  float image_bottom = 0.0F;
  for (std::size_t corner = 0; corner < 4; ++corner) {
    if (quads.front().texture_uv[corner] == glm::vec2{0.0F, 0.0F}) {
      image_top = quads.front().corners[corner].y;
    }
    if (quads.front().texture_uv[corner] == glm::vec2{0.0F, 1.0F}) {
      image_bottom = quads.front().corners[corner].y;
    }
  }
  CHECK(image_top > image_bottom);
}

TEST_CASE("le roulis tourne l'image sur place, il ne la promène pas") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick);
  // Quatre renaissances : le roulis a tourné d'au moins 147 degrés sans jamais
  // repartir de zéro. Si l'image n'était pas centrée sur son ancre, son centre
  // décrirait un cercle large comme elle.
  const ro::render::BillboardBasis basis = Basis();
  for (int cycle = 0; cycle < 4; ++cycle) {
    const std::vector<EffectWorldQuad> quads = QuadsOf(chimney);
    REQUIRE_FALSE(quads.empty());
    const glm::vec3 anchor = kFrame.ToWorld(kChimneyPlace + glm::vec3{0.0F, -9.0F, 0.0F});
    const glm::vec3 centre = (quads.front().corners[0] + quads.front().corners[1] +
                              quads.front().corners[2] + quads.front().corners[3]) *
                             0.25F;
    CHECK(glm::length(centre - (anchor + basis.forward)) <= 1e-3F);
    TickToNextBirth(chimney, draws);
  }
}

TEST_CASE("une bouffée monte, tourne de trois quarts de degré, s'efface passé trente-quatre") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, kFirstBirthTick);
  const ro::render::BillboardBasis basis = Basis();
  const EffectWorldQuad born = QuadsOf(chimney).front();
  CHECK(born.tint[3] == 255);

  Tick(chimney, draws, 1);
  const EffectWorldQuad next = QuadsOf(chimney).front();
  CHECK(TopEdgeDegrees(next, basis) - TopEdgeDegrees(born, basis) == Approx(0.75F).margin(1e-2));

  // Dix pas de 0,3 à 0,5 unité, penchés de 75 à 104 degrés : elle monte.
  Tick(chimney, draws, 9);
  const EffectWorldQuad risen = QuadsOf(chimney).front();
  const float climb = risen.corners[0].y - born.corners[0].y;
  CHECK(climb > 10.0F * 0.3F * 0.96F - 0.5F);
  CHECK(climb < 10.0F * 0.5F + 0.5F);
  CHECK(risen.tint[3] == 255);

  // L'âge trente-quatre garde l'alpha plein, le trente-cinquième retire quinze.
  Tick(chimney, draws, 24);
  CHECK(QuadsOf(chimney).front().tint[3] == 255);
  Tick(chimney, draws, 1);
  CHECK(QuadsOf(chimney).front().tint[3] == 240);
}

TEST_CASE("loin du joueur, une cheminée se fige et ne se peint pas") {
  std::uint32_t draws = 1;
  MapChimney chimney(kChimneyPlace);
  Tick(chimney, draws, 200, kPlayerFar);
  CHECK_FALSE(chimney.drawn());
  CHECK(QuadsOf(chimney).empty());
  // Figée : ses bouffées n'ont pas vieilli, la première renaissance est encore
  // à cinquante pas.
  Tick(chimney, draws, kFirstBirthTick - 1);
  CHECK(QuadsOf(chimney).empty());
  Tick(chimney, draws, 1);
  CHECK_FALSE(QuadsOf(chimney).empty());
}
