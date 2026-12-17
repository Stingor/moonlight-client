// CE QUI MARQUE LA NEIGE : des pas qui alternent, des sorts qui fondent ou gèlent,
// et des marques qui s'effacent à leur heure.

#include "ro/render/ground_marks.h"

#include <cmath>
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "ro/render/terrain_mesh.h"

using ro::render::GroundMark;
using ro::render::GroundMarkKind;
using ro::render::GroundMarks;

namespace {

constexpr std::uint16_t kFireBolt = 19;
constexpr std::uint16_t kColdBolt = 14;
constexpr std::uint16_t kStormGust = 89;
constexpr std::uint16_t kUnnamedSkill = 7;

ro::render::ComposedActor Body(float lift_pixels) {
  constexpr float kHalfWidth = 20.0F;
  constexpr float kHeight = 60.0F;
  ro::render::SpriteQuad quad;
  quad.corners = {glm::vec2{-kHalfWidth, -kHeight - lift_pixels},
                  glm::vec2{kHalfWidth, -kHeight - lift_pixels},
                  glm::vec2{kHalfWidth, -lift_pixels}, glm::vec2{-kHalfWidth, -lift_pixels}};
  ro::render::ComposedActor body;
  body.quads = {quad};
  return body;
}

std::vector<GroundMark> StepsOf(const ro::render::ComposedActor& body, float speed,
                                const ro::vfs::Footprint& print = ro::vfs::Footprint()) {
  ro::render::StepTracker tracker;
  GroundMarks marks;
  for (std::uint32_t frame = 0; frame < 60; ++frame) {
    ro::render::DrawnActor drawn;
    drawn.actor = &body;
    drawn.ground_position = glm::vec3(static_cast<float>(frame) * speed, 0.0F, 0.0F);
    tracker.Update({&drawn, 1}, [&print](std::size_t) { return print; }, 1000 + frame * 16, marks);
  }
  return {marks.all().begin(), marks.all().end()};
}

}  // namespace

TEST_CASE("qui marche laisse un pied après l'autre ; qui vole ou attend, rien", "[ground_marks]") {
  const std::vector<GroundMark> steps = StepsOf(Body(0.0F), 0.5F);
  REQUIRE(steps.size() > 6);
  for (std::size_t rank = 1; rank < steps.size(); ++rank) {
    CAPTURE(rank);
    CHECK(steps[rank].place.x > steps[rank - 1].place.x);
    // D'un côté du chemin, puis de l'autre, tournés dans le sens de la marche.
    CHECK(steps[rank].place.y * steps[rank - 1].place.y < 0.0F);
    CHECK(std::abs(steps[rank].turn) < 0.01F);
  }
  CHECK(StepsOf(Body(30.0F), 0.5F).empty());
  CHECK(StepsOf(Body(0.0F), 0.0F).empty());
}

TEST_CASE("le feu fond, le froid pose, et un sort sans nom tasse", "[ground_marks]") {
  CHECK(ro::render::SkillGroundMarkOf(kFireBolt).kind == GroundMarkKind::kMelt);
  CHECK(ro::render::SkillGroundMarkOf(kColdBolt).kind == GroundMarkKind::kIce);
  CHECK(ro::render::SkillGroundMarkOf(kStormGust).kind == GroundMarkKind::kFrost);
  CHECK(ro::render::SkillGroundMarkOf(kUnnamedSkill).kind == GroundMarkKind::kPress);
  CHECK(ro::render::SkillGroundMarkOf(kUnnamedSkill).aimed_cells == 0.0F);
  CHECK(ro::render::GroundUnitBurns(0x7F));
  CHECK_FALSE(ro::render::GroundUnitBurns(0x8D));
}

TEST_CASE("un météore marque la case annoncée, à l'instant où il touche", "[ground_marks]") {
  constexpr std::uint16_t kMeteorStorm = 83;
  const ro::render::SkillGroundMark meteor = ro::render::SkillGroundMarkOf(kMeteorStorm);
  CHECK(meteor.kind == GroundMarkKind::kMelt);
  CHECK(meteor.aimed_cells > 0.0F);
  CHECK(meteor.aimed_delay_ms == 700);
  // La case suffit : rien de plus sous chaque cible touchée.
  CHECK(meteor.struck_cells == 0.0F);
}

TEST_CASE("Storm Gust pose sa neige et des glaçons, les mêmes à chaque lecture", "[ground_marks]") {
  const auto laid = [] {
    GroundMarks marks;
    const ro::render::SkillGroundMark storm = ro::render::SkillGroundMarkOf(kStormGust);
    ro::render::LaySkillMark(storm.kind, storm.aimed_cells, {100.0F, 50.0F}, 2000, 77, marks);
    return std::vector<GroundMark>(marks.all().begin(), marks.all().end());
  };
  const std::vector<GroundMark> marks = laid();
  REQUIRE(marks.size() > 8);
  CHECK(marks.front().kind == GroundMarkKind::kFrost);
  for (std::size_t rank = 1; rank < marks.size(); ++rank) {
    CHECK(marks[rank].kind == GroundMarkKind::kIce);
    CHECK(glm::distance(marks[rank].place, marks.front().place) < marks.front().half_size.x);
    CHECK(marks[rank].place == laid()[rank].place);
  }
}

TEST_CASE("une marque paraît, tient, s'efface, puis s'en va", "[ground_marks]") {
  GroundMarks marks;
  const GroundMark melted{.kind = GroundMarkKind::kMelt, .born_ms = 10000};
  marks.Add(melted);
  CHECK(ro::render::GroundMarkStrength(melted, 9000) == 0.0F);
  CHECK(ro::render::GroundMarkStrength(melted, 14000) == 1.0F);
  const std::uint32_t end = 10000 + ro::render::GroundMarkLifeMs(GroundMarkKind::kMelt);
  const float fading = ro::render::GroundMarkStrength(melted, end - 5000);
  CHECK(fading > 0.0F);
  CHECK(fading < 0.5F);
  marks.Expire(9000);
  CHECK(marks.all().size() == 1);
  CHECK_FALSE(marks.has_cold());
  marks.Expire(end);
  CHECK(marks.all().empty());
}

TEST_CASE("une marque née avant l'horloge du client s'efface à son heure", "[ground_marks]") {
  GroundMarks marks;
  const GroundMark old{.kind = GroundMarkKind::kMelt, .born_ms = -40000};
  marks.Add(old);
  CHECK(ro::render::GroundMarkStrength(old, 1000) > 0.0F);
  marks.Expire(ro::render::GroundMarkLifeMs(GroundMarkKind::kMelt) - 40000);
  CHECK(marks.all().empty());
}

TEST_CASE("un pas retenu pose deux pieds dans sa case, l'un devant l'autre", "[ground_marks]") {
  GroundMarks marks;
  ro::render::LayRememberedStep(ro::vfs::Footprint(), {10.0F, 20.0F}, {1.0F, 0.0F}, 500, marks);
  REQUIRE(marks.all().size() == 2);
  CHECK(marks.all()[0].place.x < 10.0F);
  CHECK(marks.all()[1].place.x > 10.0F);
  CHECK((marks.all()[0].place.y - 20.0F) * (marks.all()[1].place.y - 20.0F) < 0.0F);
  CHECK(glm::distance(marks.all()[0].place, marks.all()[1].place) < ro::render::kWorldUnitsPerCell);
}

TEST_CASE("chaque allure laisse sa trace", "[ground_marks]") {
  using ro::vfs::Footprint;
  using ro::vfs::Gait;
  const auto laid = [](Gait gait, float size) {
    return StepsOf(Body(0.0F), 0.5F, Footprint{.gait = gait, .size = size});
  };
  CHECK(laid(Gait::kNone, 1.0F).empty());
  const std::vector<GroundMark> feet = laid(Gait::kFeet, 1.0F);
  REQUIRE_FALSE(feet.empty());
  // Un pied deux fois plus grand, et des foulées plus longues.
  const std::vector<GroundMark> large = laid(Gait::kFeet, 2.0F);
  CHECK(large.front().half_size.y > feet.front().half_size.y * 1.9F);
  CHECK(large.size() < feet.size());
  // Quatre pattes : deux marques par foulée, de part et d'autre.
  const std::vector<GroundMark> paws = laid(Gait::kPaws, 1.0F);
  REQUIRE(paws.size() == feet.size() * 2);
  CHECK(paws[0].place.y * paws[1].place.y < 0.0F);
  CHECK(laid(Gait::kLegs, 1.0F).size() == feet.size() * 3);
  // Un bond laisse un rond sur le chemin ; une traînée ne se coupe pas.
  const std::vector<GroundMark> hops = laid(Gait::kHop, 1.0F);
  CHECK(hops.front().half_size.x == hops.front().half_size.y);
  CHECK(std::abs(hops.front().place.y) < 0.001F);
  const std::vector<GroundMark> trail = laid(Gait::kTrail, 1.0F);
  for (std::size_t rank = 1; rank < trail.size(); ++rank) {
    CHECK(trail[rank].place.x - trail[rank - 1].place.x < trail[rank].half_size.x * 2.0F);
  }
}

TEST_CASE("la pluie fond la neige et les glaçons d'un sort, pas les traces", "[ground_marks]") {
  constexpr std::uint32_t kBornMs = 1000;
  constexpr std::uint32_t kFrameMs = 16;
  // L'instant où une marque de cette sorte s'en va, sous une averse de cette force.
  const auto gone_after = [](GroundMarkKind kind, float rain) {
    GroundMarks marks;
    marks.Add({.kind = kind, .born_ms = kBornMs});
    std::uint32_t now_ms = kBornMs;
    while (!marks.all().empty()) {
      now_ms += kFrameMs;
      marks.MeltInRain(rain, now_ms);
      marks.Expire(now_ms);
    }
    return now_ms - kBornMs;
  };
  for (const GroundMarkKind cold : {GroundMarkKind::kFrost, GroundMarkKind::kIce}) {
    const std::uint32_t life_ms = ro::render::GroundMarkLifeMs(cold);
    CHECK(gone_after(cold, 0.0F) <= life_ms + kFrameMs);
    CHECK(gone_after(cold, 0.0F) >= life_ms);
    CHECK(gone_after(cold, 1.0F) <= life_ms / 4 + 2 * kFrameMs);
    CHECK(gone_after(cold, 1.0F) >= life_ms / 4 - 2 * kFrameMs);
  }
  CHECK(gone_after(GroundMarkKind::kPress, 1.0F) == gone_after(GroundMarkKind::kPress, 0.0F));

  // Une marque à venir n'a encore rien à fondre.
  GroundMarks waiting;
  waiting.Add({.kind = GroundMarkKind::kFrost, .born_ms = 5000});
  waiting.MeltInRain(1.0F, 1000);
  waiting.MeltInRain(1.0F, 2000);
  CHECK(waiting.all().front().born_ms == 5000);
}

TEST_CASE("une neige de sort redite par le serveur a fondu sous l'averse qu'elle a reçue",
          "[ground_marks]") {
  GroundMarks marks;
  marks.MeltInRain(0.0F, 9000);
  CHECK(marks.MeltedSince(1000) == 0);
  // Il pleut de 10000 à 20000.
  marks.MeltInRain(1.0F, 10000);
  marks.MeltInRain(1.0F, 20000);
  marks.MeltInRain(0.0F, 25000);
  CHECK(marks.MeltedSince(1000) == 30000);
  CHECK(marks.MeltedSince(15000) == 15000);
  CHECK(marks.MeltedSince(22000) == 0);

  // À l'arrivée, il pleuvait déjà, avant même que l'horloge ne parte.
  GroundMarks arrived;
  arrived.RecallRain(-4000);
  arrived.MeltInRain(1.0F, 1000);
  CHECK(arrived.MeltedSince(-2000) == 9000);
}

TEST_CASE("un feu fond la neige autour de lui, moins de haut, et sans vieillir", "[ground_marks]") {
  const auto melt = [](float scale, float height) {
    const auto found = ro::render::FireMelt({5.0F, 6.0F}, scale, height);
    return found.has_value() ? found->half_size.x : 0.0F;
  };
  CHECK(melt(1.0F, 0.0F) > ro::render::kWorldUnitsPerCell);
  CHECK(melt(2.0F, 0.0F) > melt(1.0F, 0.0F));
  CHECK(melt(1.0F, 15.0F) < melt(1.0F, 0.0F));
  // Une torche tout en haut d'une tour ne chauffe pas la rue.
  CHECK(melt(1.0F, 60.0F) == 0.0F);

  const std::vector<GroundMark> torch{*ro::render::FireMelt({5.0F, 6.0F}, 1.0F, 0.0F)};
  const auto warmth = [](const GroundMarks& marks) {
    float sum = 0.0F;
    marks.EachFire([&sum](const GroundMark&, float strength) { sum += strength; });
    return sum;
  };
  // Un feu déjà là à l'arrivée a tout fondu, et ne vieillit pas.
  GroundMarks marks;
  marks.WarmBy(torch, 1000);
  CHECK(warmth(marks) == 1.0F);
  marks.Expire(10000000);
  marks.WarmBy(torch, 10000000);
  CHECK(warmth(marks) == 1.0F);
  CHECK(marks.all().empty());
  CHECK_FALSE(marks.has_cold());
  // Éteint, la neige revient peu à peu ; rallumé, elle refond de même.
  marks.WarmBy({}, 10005000);
  const float cooling = warmth(marks);
  CHECK(cooling > 0.0F);
  CHECK(cooling < 1.0F);
  marks.WarmBy(torch, 10006000);
  CHECK(warmth(marks) > cooling);
  marks.WarmBy({}, 10100000);
  CHECK_FALSE(marks.has_fires());
  // Un feu qui prend plus tard commence froid.
  marks.WarmBy(torch, 10100100);
  CHECK(warmth(marks) < 0.1F);
}
