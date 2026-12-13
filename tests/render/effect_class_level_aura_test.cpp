// LES AURAS DE COSTUME « NIVEAU 99 » ET « NIVEAU 160 » : chacun des
// quarante-six identifiants naît d'une des deux figures, teinte par sa recette,
// vit tant que son porteur est là, et le noir et le gris assombrissent.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ro/render/effect_class.h"
#include "ro/render/effect_dye.h"
#include "ro/render/level_aura.h"

using Catch::Approx;

namespace {

constexpr std::uint32_t kRed99 = 1164;
constexpr std::uint32_t kBlack99 = 1172;
constexpr std::uint32_t kRed160 = 1174;
constexpr std::uint32_t kShadowChaser160 = 1344;
constexpr std::uint32_t kSoulReaper99 = 2283;
constexpr std::uint32_t kSoulReaper160 = 2284;
// La place du porteur, dans le repère du client : trois unités au-dessus du
// zéro, donc trois unités plus HAUT dans le nôtre.
constexpr glm::vec3 kBearerClient{10.0F, -3.0F, 20.0F};
constexpr float kBearerHeight = 3.0F;
constexpr std::uint32_t kGroundRenderWord = 13;
// Deux halos, puis trois bandes de vingt et un segments peints.
constexpr std::size_t kLevel99Quads = 2 + 3 * 21;
// Huit anneaux de vingt et un segments peints, quatre ondes au sol, huit
// ondes debout.
constexpr std::size_t kLevel160Quads = 8 * 21 + 4 + 8;
// Au-delà de la vie qu'une classe reçoit faute de la sienne.
constexpr std::int32_t kLongAfterTicks = 600;

struct Ticking {
  ro::render::EffectClassView view;
  ro::render::EffectClassTick tick;
  Ticking() {
    tick.view = &view;
    tick.owner_position = kBearerClient;
  }
};

std::unique_ptr<ro::render::EffectClassInstance> Spawn(std::uint32_t effect_id) {
  ro::render::EffectClassBirth birth;
  birth.effect_id = effect_id;
  birth.position = kBearerClient;
  auto instance = ro::render::SpawnEffectClass(birth, ro::render::EffectClassView{});
  REQUIRE(instance != nullptr);
  return instance;
}

ro::render::EffectClassOutput AdvanceAndDraw(ro::render::EffectClassInstance& instance,
                                             Ticking& ticking, std::int32_t ticks = 1) {
  ro::render::EffectClassOutput events;
  for (std::int32_t tick_index = 0; tick_index < ticks; ++tick_index) {
    instance.Advance(ticking.tick, events);
  }
  ro::render::EffectClassOutput drawn;
  instance.Draw(ticking.view, drawn);
  return drawn;
}

float HighestCorner(const ro::render::EffectClassOutput& output, std::string_view texture) {
  float highest = -1.0e9F;
  for (const ro::render::EffectClassQuadDraw& quad : output.quads) {
    if (quad.texture == texture) {
      for (const glm::vec3& corner : quad.quad.corners) {
        highest = std::max(highest, corner.y);
      }
    }
  }
  return highest;
}

}  // namespace

TEST_CASE("Aura de costume : les quarante-six identifiants sont portés, et eux seuls",
          "[render][effect_class][level_aura]") {
  std::set<std::uint32_t> expected;
  for (std::uint32_t id = 1164; id <= 1183; ++id) {
    expected.insert(id);
  }
  for (std::uint32_t id = 1325; id <= 1346; ++id) {
    expected.insert(id);
  }
  for (std::uint32_t id = 2281; id <= 2284; ++id) {
    expected.insert(id);
  }
  std::set<std::uint32_t> listed;
  for (const ro::render::LevelAuraRecipe& recipe : ro::render::LevelAuraRecipes()) {
    listed.insert(recipe.effect_id);
    CHECK(ro::render::IsPortedEffectClass(recipe.effect_id));
  }
  CHECK(listed == expected);
  // Les voisins ne sont pas des auras.
  for (const std::uint32_t id : {1163U, 1184U, 1347U, 2280U, 2285U}) {
    CHECK(ro::render::LevelAuraRecipeFor(id) == nullptr);
  }
  const std::vector<std::uint32_t> ported = ro::render::PortedEffectClassIds();
  for (const std::uint32_t id : expected) {
    CHECK(std::ranges::binary_search(ported, id));
  }
}

TEST_CASE("Aura de costume 99 : deux halos et trois bandes, peints de leur couleur, au sol",
          "[render][effect_class][level_aura]") {
  Ticking ticking;
  auto instance = Spawn(kRed99);
  const ro::render::EffectClassOutput drawn = AdvanceAndDraw(*instance, ticking);
  REQUIRE(drawn.quads.size() == kLevel99Quads);
  // Tout se peint en alpha ; les bandes gardent la teinture neutre.
  const ro::render::EffectDye painted = ro::render::MakeEffectDye(0, 0, 0, true);
  for (const ro::render::EffectClassQuadDraw& quad : drawn.quads) {
    CHECK(quad.render_word == kGroundRenderWord);
    REQUIRE(quad.dye.has_value());
    CHECK(quad.dye->darken);
  }
  // Les halos sont COUCHÉS à une unité au-dessus du sol. Blancs, c'est leur
  // teinture qui les colore : leur bleu tourné vers le rouge, à sa saturation
  // pleine et à sa clarté moitié.
  const ro::render::EffectClassQuadDraw& halo = drawn.quads.front();
  CHECK(halo.texture == "effect\\pikapika2.bmp");
  CHECK(halo.quad.tint == std::array<std::uint8_t, 4>{255, 255, 255, 200});
  constexpr float kHaloTextureHue = 209.0F;
  constexpr float kHaloTextureLightness = 0.66F;
  constexpr float kRedLightness = 0.5F;
  CHECK(halo.dye->hue_degrees == Approx(0.0F - kHaloTextureHue));
  CHECK(halo.dye->saturation_scale == Approx(1.0F));
  CHECK(halo.dye->lightness_scale == Approx(kRedLightness / kHaloTextureLightness));
  for (const glm::vec3& corner : halo.quad.corners) {
    CHECK(corner.y == Approx(kBearerHeight + 1.0F).margin(1.0e-4));
  }
  // Les bandes, rouges. La plus haute s'élève de quinze fois le sinus de son
  // inclinaison de 55 degrés.
  const ro::render::EffectClassQuadDraw& band = drawn.quads.back();
  CHECK(band.texture == "effect\\ring_blue.tga");
  CHECK(band.quad.tint == std::array<std::uint8_t, 4>{255, 0, 0, 120});
  CHECK(*band.dye == painted);
  constexpr float kSin55 = 0.8191520F;
  constexpr float kWidestBand = 15.0F;
  CHECK(HighestCorner(drawn, "effect\\ring_blue.tga") ==
        Approx(kBearerHeight + kWidestBand * kSin55).margin(1.0e-3));
}

TEST_CASE("Aura de costume 99 : les bandes tournent, les halos pulsent",
          "[render][effect_class][level_aura]") {
  Ticking ticking;
  auto first = Spawn(kRed99);
  auto later = Spawn(kRed99);
  const ro::render::EffectClassOutput one = AdvanceAndDraw(*first, ticking);
  const ro::render::EffectClassOutput thirty = AdvanceAndDraw(*later, ticking, 30);
  // Le même segment, déplacé : la bande a tourné.
  CHECK(one.quads.back().quad.corners[0].x != Approx(thirty.quads.back().quad.corners[0].x));
  // Le halo a changé de taille.
  const float one_span = one.quads.front().quad.corners[1].x - one.quads.front().quad.corners[0].x;
  const float thirty_span =
      thirty.quads.front().quad.corners[1].x - thirty.quads.front().quad.corners[0].x;
  CHECK(one_span != Approx(thirty_span));
}

TEST_CASE("Aura de costume 160 : bulles, ondes au sol et ondes debout",
          "[render][effect_class][level_aura]") {
  Ticking ticking;
  auto instance = Spawn(kRed160);
  const ro::render::EffectClassOutput drawn = AdvanceAndDraw(*instance, ticking);
  REQUIRE(drawn.quads.size() == kLevel160Quads);
  // Après un tic, les bulles montrent leur deuxième image.
  CHECK(drawn.quads.front().texture == "effect\\W_bubble02.tga");
  CHECK(drawn.quads.front().quad.tint[0] == 255);
  CHECK(drawn.quads.front().quad.tint[1] == 0);
  std::size_t emp_shocks = 0;
  std::size_t circles = 0;
  for (const ro::render::EffectClassQuadDraw& quad : drawn.quads) {
    CHECK(quad.render_word == kGroundRenderWord);
    emp_shocks += quad.texture == "effect\\emp shock.tga" ? 1U : 0U;
    circles += quad.texture == "effect\\cir0002.tga" ? 1U : 0U;
  }
  CHECK(emp_shocks == 2 + 8);
  CHECK(circles == 2);
  const auto circle = std::ranges::find(drawn.quads, std::string_view("effect\\cir0002.tga"),
                                        &ro::render::EffectClassQuadDraw::texture);
  REQUIRE(circle != drawn.quads.end());
  CHECK(circle->quad.tint == std::array<std::uint8_t, 4>{255, 0, 0, 200});
}

TEST_CASE("Aura de costume 160 : la figure est resserrée à soixante-dix pour cent",
          "[render][effect_class][level_aura]") {
  Ticking ticking;
  auto instance = Spawn(kRed160);
  const ro::render::EffectClassOutput drawn = AdvanceAndDraw(*instance, ticking);
  // L'onde au sol la plus large : dix-huit, à sa première pulsation de trois
  // degrés. Couchée, son coin est à `taille × √2` du centre, resserré.
  constexpr float kWidestWave = 18.0F;
  constexpr float kPulseShare = 0.1F;
  constexpr float kBaseShare = 0.8F;
  constexpr float kFirstPulseSine = 0.0523360F;
  const float scale = kWidestWave * kPulseShare * kFirstPulseSine + 1.0F + kWidestWave * kBaseShare;
  const float expected = ro::render::kLevelAura160Spread * scale * std::sqrt(2.0F);
  const glm::vec3 bearer = ro::render::EffectClassFromClient(kBearerClient);
  float farthest = 0.0F;
  for (const ro::render::EffectClassQuadDraw& quad : drawn.quads) {
    if (quad.texture == "effect\\cir0002.tga") {
      for (const glm::vec3& corner : quad.quad.corners) {
        farthest = std::max(farthest, std::hypot(corner.x - bearer.x, corner.z - bearer.z));
      }
    }
  }
  CHECK(farthest == Approx(expected).epsilon(1.0e-3));
}

TEST_CASE("Aura de costume 160 : la première paire d'ondes debout monte à dix unités",
          "[render][effect_class][level_aura]") {
  Ticking ticking;
  auto instance = Spawn(kRed160);
  const ro::render::EffectClassOutput drawn = AdvanceAndDraw(*instance, ticking, 3);
  // La première paire s'est mise en place ; son centre est dix unités
  // au-dessus du porteur. L'onde au sol de même texture reste à une unité, et
  // les paires qui attendent leur tour aussi.
  constexpr float kAboveTheWaiting = 2.0F;
  const auto first_pair = std::ranges::find_if(drawn.quads, [](const auto& quad) {
    return quad.texture == "effect\\emp shock.tga" &&
           quad.quad.corners[0].y > kBearerHeight + kAboveTheWaiting;
  });
  REQUIRE(first_pair != drawn.quads.end());
  float middle = 0.0F;
  for (const glm::vec3& corner : first_pair->quad.corners) {
    middle += corner.y / 4.0F;
  }
  constexpr float kStandingHeight = 10.0F;
  CHECK(middle == Approx(kBearerHeight + kStandingHeight).margin(1.0e-3));
}

TEST_CASE("Aura de costume : elle vit tant que son porteur est là",
          "[render][effect_class][level_aura]") {
  for (const std::uint32_t id : {kRed99, kRed160}) {
    Ticking ticking;
    auto instance = Spawn(id);
    static_cast<void>(AdvanceAndDraw(*instance, ticking, kLongAfterTicks));
    CHECK(instance->Alive(ticking.tick));
    ticking.tick.owner_present = false;
    CHECK_FALSE(instance->Alive(ticking.tick));
  }
}

TEST_CASE("Aura de costume : le noir et le gris assombrissent, en blanc",
          "[render][effect_class][level_aura]") {
  constexpr int kDarken = -100;
  constexpr int kHalfGray = -50;
  const ro::render::EffectDye black = ro::render::MakeEffectDye(0, kDarken, kDarken, true);
  const ro::render::EffectDye gray = ro::render::MakeEffectDye(0, kDarken, kHalfGray, true);
  for (const auto& [id, dye] :
       std::array{std::pair{kBlack99, black}, std::pair{kShadowChaser160, black},
                  std::pair{kSoulReaper99, gray}, std::pair{kSoulReaper160, gray}}) {
    Ticking ticking;
    auto instance = Spawn(id);
    const ro::render::EffectClassOutput drawn = AdvanceAndDraw(*instance, ticking);
    REQUIRE_FALSE(drawn.quads.empty());
    for (const ro::render::EffectClassQuadDraw& quad : drawn.quads) {
      REQUIRE(quad.dye.has_value());
      CHECK(*quad.dye == dye);
      // Blanc : le texel garde toute sa force, qui devient son alpha.
      CHECK(quad.quad.tint[0] == 255);
      CHECK(quad.quad.tint[1] == 255);
      CHECK(quad.quad.tint[2] == 255);
    }
  }
}
