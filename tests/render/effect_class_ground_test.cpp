// LES CLASSES QUI FONT PLEUVOIR DES `.str` AUTOUR D'UN POINT, et le shuriken de
// Fuuma Shouaku : ce qu'elles montrent, et surtout QUAND elles sonnent.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/effect_class.h"

using Catch::Approx;

namespace {

constexpr std::uint32_t kViolentQuake = 1760;
constexpr std::uint32_t kAllBloom = 1798;
constexpr std::uint32_t kStarBurstGalaxy = 2348;
constexpr std::uint32_t kGalaxyStar = 2349;
constexpr std::uint32_t kStarCannon = 2350;
constexpr std::uint32_t kFuuma = 2352;
constexpr std::string_view kStarSound = "effect\\SKY_EMPEROR\\ske_star_cannon.wav";
constexpr std::string_view kFuumaSound = "effect\\SHINKIRO_SHIRANUI\\SS_FUUMASHOUAKU.wav";
constexpr std::int32_t kLongStr = 400;
constexpr float kMargin = 1e-3F;

// Un tic dont chaque `.str` a `last_frame` images, le porteur à `owner` ou absent.
ro::render::EffectClassTick TickWith(const ro::render::EffectClassView& view,
                                     std::optional<glm::vec3> owner, std::int32_t last_frame) {
  ro::render::EffectClassTick tick;
  tick.view = &view;
  tick.owner_position = owner;
  tick.owner_present = owner.has_value();
  tick.str_last_frame = [last_frame](std::string_view) {
    return std::optional<std::int32_t>(last_frame);
  };
  return tick;
}

std::unique_ptr<ro::render::EffectClassInstance> Born(std::uint32_t effect_id, glm::vec3 place,
                                                      std::int32_t level,
                                                      const ro::render::EffectClassView& view) {
  ro::render::EffectClassBirth birth;
  birth.effect_id = effect_id;
  birth.position = place;
  birth.level = level;
  return ro::render::SpawnEffectClass(birth, view);
}

std::vector<ro::render::EffectClassStrDraw> Drawn(const ro::render::EffectClassInstance& instance,
                                                  const ro::render::EffectClassView& view) {
  ro::render::EffectClassOutput drawn;
  instance.Draw(view, drawn);
  return drawn.strs;
}

// Les âges auxquels l'instance sonne `sound`, sur `ticks` tics.
std::vector<std::int32_t> SoundAges(ro::render::EffectClassInstance& instance,
                                    const ro::render::EffectClassTick& tick, std::int32_t ticks,
                                    std::string_view sound) {
  std::vector<std::int32_t> ages;
  for (std::int32_t at = 0; at < ticks; ++at) {
    ro::render::EffectClassOutput events;
    instance.Advance(tick, events);
    for (const ro::render::EffectClassSound& heard : events.sounds) {
      CHECK(heard.file == sound);
      ages.push_back(at);
    }
  }
  return ages;
}

}  // namespace

TEST_CASE("Violent Quake : une secousse tirée parmi trois, relevée de huit, et son bruit",
          "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kViolentQuake));
  const ro::render::EffectClassView view;
  constexpr glm::vec3 kCell{30.0F, -4.0F, 50.0F};
  constexpr std::int32_t kFrames = 5;
  const ro::render::EffectClassTick tick = TickWith(view, std::nullopt, kFrames);
  auto quake = Born(kViolentQuake, kCell, -1, view);
  REQUIRE(quake != nullptr);
  ro::render::EffectClassOutput events;
  quake->Advance(tick, events);
  REQUIRE(events.sounds.size() == 1);
  CHECK(events.sounds[0].file == "effect\\AG_VIOLENT_QUAKE.wav");
  const std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*quake, view);
  REQUIRE(strs.size() == 1);
  CHECK(strs[0].path.starts_with("violentquake\\violentquake\\violentquake_0"));
  CHECK_FALSE(strs[0].behind_actors);
  // Sous une caméra de face, le plan de l'écran est le plan vertical : huit
  // unités plus haut que la case, dans notre repère.
  CHECK(strs[0].ground_position.x == Approx(kCell.x));
  CHECK(strs[0].ground_position.y == Approx(-kCell.y + 8.0F));
  CHECK(strs[0].ground_position.z == Approx(-kCell.z));
  // Elle vit le temps de son fichier, puis s'en va, sans sonner de nouveau.
  std::int32_t ticks = 1;
  while (quake->Alive(tick) && ticks < kLongStr) {
    events = {};
    quake->Advance(tick, events);
    CHECK(events.sounds.empty());
    ++ticks;
  }
  CHECK(ticks == kFrames + 3);
}

TEST_CASE("All Bloom : un fond au sol et une bombe de la même variante, et son bruit",
          "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kAllBloom));
  const ro::render::EffectClassView view;
  const ro::render::EffectClassTick tick = TickWith(view, std::nullopt, kLongStr);
  auto bloom = Born(kAllBloom, {0.0F, 0.0F, 0.0F}, -1, view);
  REQUIRE(bloom != nullptr);
  ro::render::EffectClassOutput events;
  bloom->Advance(tick, events);
  REQUIRE(events.sounds.size() == 1);
  CHECK(events.sounds[0].file == "effect\\AG_ALL_BLOOM.wav");
  const std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*bloom, view);
  REQUIRE(strs.size() == 2);
  CHECK(strs[0].behind_actors);
  CHECK_FALSE(strs[1].behind_actors);
  const bool first = strs[1].path == "allbloom\\allbloom_bomb\\allbloom_bomb01.str";
  CHECK((first || strs[1].path == "allbloom\\allbloom_bomb\\allbloom_bomb02.str"));
  CHECK(strs[0].path == (first ? "allbloom\\allbloom_bomb\\allbloom_bomb01_bottom.str"
                               : "allbloom\\allbloom_bomb\\allbloom_bomb02_bottom.str"));
}

TEST_CASE(
    "Star Cannon : une paire d'étoiles tous les dix-huit tics, quinze plus haut, chacune "
    "sonnant au tic d'après",
    "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kStarCannon));
  const ro::render::EffectClassView view;
  constexpr glm::vec3 kUnit{100.0F, -2.0F, 200.0F};
  const ro::render::EffectClassTick tick = TickWith(view, kUnit, kLongStr);
  auto cannon = Born(kStarCannon, kUnit, 1, view);
  REQUIRE(cannon != nullptr);
  CHECK(SoundAges(*cannon, tick, 54, kStarSound) == std::vector<std::int32_t>{1, 19, 37});
  const std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*cannon, view);
  REQUIRE(strs.size() == 6);
  // Au niveau un, l'étendue vaut treize fois cinquante : un demi-côté de 32,5.
  constexpr float kHalfSideAtOne = 32.5F;
  for (std::size_t rank = 0; rank < strs.size(); ++rank) {
    const ro::render::EffectClassStrDraw& star = strs[rank];
    CHECK(star.behind_actors == (rank % 2 == 0));
    CHECK(star.path == (rank % 2 == 0 ? "SKY_EMPEROR\\SKE_STAR_CANNON\\star_cannon_bottom\\"
                                        "ske_star_cannon_bottom.str"
                                      : "SKY_EMPEROR\\SKE_STAR_CANNON\\star_cannon\\"
                                        "ske_star_cannon.str"));
    CHECK(std::abs(star.ground_position.x - kUnit.x) <= kHalfSideAtOne + kMargin);
    CHECK(std::abs(star.ground_position.z + kUnit.z) <= kHalfSideAtOne + kMargin);
    CHECK(star.ground_position.y == Approx(-kUnit.y + 15.0F));
  }
  // L'unité partie, plus rien ne naît ni ne sonne ; l'instance vit jusqu'à ce
  // que ses dernières étoiles finissent.
  const ro::render::EffectClassTick gone = TickWith(view, std::nullopt, kLongStr);
  CHECK(cannon->Alive(gone));
  CHECK(SoundAges(*cannon, gone, kLongStr + 2, kStarSound).empty());
  CHECK_FALSE(cannon->Alive(gone));
  // Au niveau zéro, rien ne naît.
  auto none = Born(kStarCannon, kUnit, 0, view);
  REQUIRE(none != nullptr);
  CHECK(SoundAges(*none, tick, 20, kStarSound).empty());
  CHECK(Drawn(*none, view).empty());
}

TEST_CASE("Twinkling Galaxy : la même pluie, de la quatrième étoile de la galaxie",
          "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kGalaxyStar));
  const ro::render::EffectClassView view;
  const ro::render::EffectClassTick tick = TickWith(view, glm::vec3{0.0F}, kLongStr);
  auto galaxy = Born(kGalaxyStar, {0.0F, 0.0F, 0.0F}, 5, view);
  REQUIRE(galaxy != nullptr);
  CHECK(SoundAges(*galaxy, tick, 20, kStarSound) == std::vector<std::int32_t>{1, 19});
  const std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*galaxy, view);
  REQUIRE(strs.size() == 4);
  CHECK(strs[1].path ==
        "SKY_EMPEROR\\SKE_TWINKLING_GALAXY\\twinkling_galaxy\\ske_twinkling_galaxy03.str");
}

TEST_CASE(
    "Star Burst : la galaxie suit son porteur, une étoile du cycle tous les quinze tics, "
    "chacune sonnant au tic d'après",
    "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kStarBurstGalaxy));
  const ro::render::EffectClassView view;
  constexpr glm::vec3 kBearer{10.0F, 0.0F, 20.0F};
  const ro::render::EffectClassTick tick = TickWith(view, kBearer, kLongStr);
  auto burst = Born(kStarBurstGalaxy, kBearer, -1, view);
  REQUIRE(burst != nullptr);
  CHECK(burst->reused_on_same_owner());
  CHECK(SoundAges(*burst, tick, 62, kStarSound) == std::vector<std::int32_t>{1, 16, 31, 46, 61});
  const std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*burst, view);
  REQUIRE(strs.size() == 10);
  constexpr std::string_view kCycle =
      "SKY_EMPEROR\\SKE_TWINKLING_GALAXY\\twinkling_galaxy\\ske_twinkling_galaxy0";
  for (std::size_t pair = 0; pair < 5; ++pair) {
    const ro::render::EffectClassStrDraw& star = strs[pair * 2 + 1];
    INFO("étoile " << pair);
    CHECK(star.path == std::string(kCycle) + static_cast<char>('0' + pair % 4) + ".str");
    // Relevée de treize et demi dans le plan de l'écran, poussée de deux dixièmes.
    CHECK(star.ground_position.x == Approx(kBearer.x + 0.2F));
    CHECK(star.ground_position.y == Approx(-kBearer.y + 13.5F));
  }
}

TEST_CASE(
    "Fuuma Shouaku : le shuriken vole du poseur à l'unité, et le tourbillon sonne à "
    "chacun de ses tours",
    "[render][effect_class]") {
  CHECK(ro::render::IsPortedEffectClass(kFuuma));
  const ro::render::EffectClassView view;
  constexpr glm::vec3 kCreator{0.0F, 0.0F, 0.0F};
  constexpr glm::vec3 kUnit{20.0F, 0.0F, 0.0F};
  constexpr std::int32_t kWhirlFrames = 9;
  ro::render::EffectClassBirth birth;
  birth.effect_id = kFuuma;
  birth.position = kCreator;
  birth.bound_position = kUnit;
  auto fuuma = ro::render::SpawnEffectClass(birth, view);
  REQUIRE(fuuma != nullptr);
  const ro::render::EffectClassTick tick = TickWith(view, kUnit, kWhirlFrames);
  // Vingt unités à deux par tic : dix tics de vol, le shuriken avançant
  // AVANT d'être montré.
  ro::render::EffectClassOutput events;
  fuuma->Advance(tick, events);
  std::vector<ro::render::EffectClassStrDraw> strs = Drawn(*fuuma, view);
  REQUIRE(strs.size() == 1);
  CHECK(strs[0].path == "SHINKIRO_SHIRANUI\\SS_FUUMASHOUAKU\\fuumashouaku\\fuumashouaku.str");
  CHECK(strs[0].ground_position.x == Approx(2.0F));
  for (std::int32_t age = 1; age < 10; ++age) {
    fuuma->Advance(tick, events);
  }
  CHECK(events.sounds.empty());
  strs = Drawn(*fuuma, view);
  REQUIRE(strs.size() == 1);
  CHECK(strs[0].ground_position.x == Approx(kUnit.x));
  // Au dixième tic, le tourbillon naît sur l'unité.
  fuuma->Advance(tick, events);
  strs = Drawn(*fuuma, view);
  REQUIRE(strs.size() == 1);
  CHECK(strs[0].path == "SHINKIRO_SHIRANUI\\SS_FUUMASHOUAKU\\fuumashouaku_00\\fuumashouaku_00.str");
  CHECK(strs[0].ground_position.x == Approx(kUnit.x));
  // Puis le bruit : deux tics de suite, puis une fois par tour du tourbillon,
  // dix images plus tard chaque fois.
  CHECK(SoundAges(*fuuma, tick, 30, kFuumaSound) == std::vector<std::int32_t>{0, 1, 11, 21});
  CHECK(fuuma->Alive(tick));
  CHECK_FALSE(fuuma->Alive(TickWith(view, std::nullopt, kWhirlFrames)));
}
