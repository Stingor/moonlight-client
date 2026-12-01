// LA FLAMME CALCULÉE, hors de toute carte graphique : l'empreinte de son
// panneau, sa graine, et sa vie d'une image à l'autre.

#include "ro/render/flame.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

namespace {

using ro::render::BurningFlame;
using ro::render::DrawnFlame;
using ro::render::LitFlames;

// L'échelle des torches d'in_sphinx1, la plus répandue des cartes.
constexpr float kSphinxScale = 0.6F;

// Où tombe, en pixels de sprite autour du point du nœud, un point du repère de
// la flamme : le panneau est un rectangle, et ses coins disent la règle.
glm::vec2 PixelsOfLocal(glm::vec2 local, float scale) {
  const std::array<glm::vec2, 4> pixels = ro::render::FlamePanelPixels(scale);
  const std::array<glm::vec2, 4> locals = ro::render::FlamePanelLocals();
  const float across = (local.x - locals[0].x) / (locals[1].x - locals[0].x);
  const float down = (local.y - locals[0].y) / (locals[3].y - locals[0].y);
  return {pixels[0].x + across * (pixels[1].x - pixels[0].x),
          pixels[0].y + down * (pixels[3].y - pixels[0].y)};
}

BurningFlame TorchAt(glm::vec3 anchor, std::uint32_t bearer_id = 0) {
  return BurningFlame{.anchor = anchor, .scale = kSphinxScale, .bearer_id = bearer_id};
}

// Une flamme posée à l'origine, nourrie jusqu'à sa pleine force.
LitFlames FullyLit(std::uint32_t until_ms) {
  LitFlames lit;
  const std::array<BurningFlame, 1> burning = {TorchAt({0.0F, 0.0F, 0.0F})};
  lit.Step(burning, 0);
  lit.Step(burning, until_ms);
  return lit;
}

}  // namespace

TEST_CASE("seul l'effet des torches se dessine en flamme calculée", "[flame]") {
  CHECK(ro::render::EffectIsDrawnAsFlame(ro::render::kTorchEffect));
  // Les lucioles et la fumée des cheminées gardent leur dessin.
  CHECK_FALSE(ro::render::EffectIsDrawnAsFlame(45));
  CHECK_FALSE(ro::render::EffectIsDrawnAsFlame(44));
}

TEST_CASE("la base de la flamme tombe cinq pixels sous le nœud, son axe six à gauche", "[flame]") {
  // 🔴 C'EST L'EMPREINTE POUR LAQUELLE LES CARTES ONT POSÉ LEURS TORCHES : une
  // base ailleurs, et la flamme quitte sa vasque.
  const glm::vec2 base = PixelsOfLocal({0.0F, 0.0F}, 1.0F);
  CHECK(base.x == Catch::Approx(-6.0F));
  CHECK(base.y == Catch::Approx(5.0F));
  // La pointe au repos, une hauteur de flamme plus haut : l'ordonnée DESCEND.
  const glm::vec2 tip = PixelsOfLocal({0.0F, 1.0F}, 1.0F);
  CHECK(tip.x == Catch::Approx(-6.0F));
  CHECK(tip.y == Catch::Approx(5.0F - 112.0F));
}

TEST_CASE("l'échelle du nœud grandit tout le panneau autour du nœud", "[flame]") {
  const std::array<glm::vec2, 4> whole = ro::render::FlamePanelPixels(1.0F);
  const std::array<glm::vec2, 4> sphinx = ro::render::FlamePanelPixels(kSphinxScale);
  for (std::size_t corner = 0; corner < whole.size(); ++corner) {
    CHECK(sphinx[corner].x == Catch::Approx(whole[corner].x * kSphinxScale));
    CHECK(sphinx[corner].y == Catch::Approx(whole[corner].y * kSphinxScale));
  }
  // Le panneau déborde la flamme : il porte sa lueur.
  CHECK(whole[1].x - whole[0].x > 2.0F * ro::render::kFlameHalfWidthPixels);
  CHECK(whole[3].y - whole[0].y > ro::render::kFlameHeightPixels);
}

TEST_CASE("deux torches voisines n'ont pas la même graine, un même point toujours", "[flame]") {
  const glm::vec3 here{120.0F, 30.0F, -45.0F};
  CHECK(ro::render::FlameSeedAt(here) == ro::render::FlameSeedAt(here));
  // Une case plus loin, à la même hauteur : le pas des torches d'un couloir.
  CHECK(ro::render::FlameSeedAt(here) !=
        ro::render::FlameSeedAt(here + glm::vec3{5.0F, 0.0F, 0.0F}));
  CHECK(ro::render::FlameSeedAt(here) !=
        ro::render::FlameSeedAt(here + glm::vec3{0.0F, 0.0F, 5.0F}));
  // Le nuanceur la reçoit dans un flottant, qui la porte exactement.
  CHECK(ro::render::FlameSeedAt({-1999.75F, 512.5F, 1999.75F}) < 65536U);
}

TEST_CASE("une petite flamme bat plus vite qu'une grande", "[flame]") {
  CHECK(ro::render::FlamePace(1.0F) == Catch::Approx(1.0F));
  CHECK(ro::render::FlamePace(1.7F) == Catch::Approx(1.0F));
  CHECK(ro::render::FlamePace(0.04F) > ro::render::FlamePace(kSphinxScale));
  CHECK(ro::render::FlamePace(kSphinxScale) > ro::render::FlamePace(1.0F));
}

TEST_CASE("une flamme naît éteinte, et prend", "[flame]") {
  LitFlames lit;
  const std::array<BurningFlame, 1> burning = {TorchAt({10.0F, 4.0F, -3.0F})};
  lit.Step(burning, 1000);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].strength == 0.0F);
  CHECK(lit.drawn()[0].anchor == glm::vec3{10.0F, 4.0F, -3.0F});
  CHECK(lit.drawn()[0].scale == kSphinxScale);

  // À mi-chemin de sa prise.
  lit.Step(burning, 1175);
  CHECK(lit.drawn()[0].strength == Catch::Approx(0.5F).margin(0.01F));
  lit.Step(burning, 2000);
  CHECK(lit.drawn()[0].strength == 1.0F);
}

TEST_CASE("deux nœuds au même point ne font qu'une flamme", "[flame]") {
  // 🔴 LE SEMIS SUIVANT NAÎT AVANT QUE LE PRÉCÉDENT NE MEURE : la torche d'une
  // carte porte presque toujours deux nœuds à la fois. Deux flammes au même
  // endroit doubleraient son éclat.
  LitFlames lit;
  const std::array<BurningFlame, 2> burning = {TorchAt({1.0F, 2.0F, 3.0F}),
                                               TorchAt({1.0F, 2.0F, 3.0F})};
  lit.Step(burning, 0);
  CHECK(lit.drawn().size() == 1);
  // Et la voisine reste la sienne.
  const std::array<BurningFlame, 2> apart = {TorchAt({1.0F, 2.0F, 3.0F}),
                                             TorchAt({6.0F, 2.0F, 3.0F})};
  lit.Step(apart, 16);
  CHECK(lit.drawn().size() == 2);
}

TEST_CASE("une flamme posée tient entre deux semis, puis meurt", "[flame]") {
  // 🔴 LA TORCHE SEMÉE TOUS LES 280 PAS POUR UNE VIE DE 250 TICS reste une
  // demi-seconde sans nœud à chaque tour : elle ne doit pas ciller.
  LitFlames lit = FullyLit(1000);
  REQUIRE(lit.drawn()[0].strength == 1.0F);
  lit.Step({}, 1480);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].strength == 1.0F);
  // Le semis suivant la reprend là où elle en est.
  const std::array<BurningFlame, 1> burning = {TorchAt({0.0F, 0.0F, 0.0F})};
  lit.Step(burning, 1500);
  CHECK(lit.drawn()[0].strength == 1.0F);

  // Sans plus aucun nœud, elle tient son délai, baisse, puis disparaît.
  lit.Step({}, 1500 + ro::render::kFlameLingerMs);
  CHECK(lit.drawn()[0].strength == 1.0F);
  lit.Step({}, 1500 + ro::render::kFlameLingerMs + 300);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].strength == Catch::Approx(0.5F).margin(0.02F));
  lit.Step({}, 1500 + ro::render::kFlameLingerMs + 1000);
  CHECK(lit.drawn().empty());
}

TEST_CASE("une flamme portée suit son porteur et ne tient pas sans lui", "[flame]") {
  constexpr std::uint32_t kBearer = 2000042;
  LitFlames lit;
  const std::array<BurningFlame, 1> first = {TorchAt({0.0F, 0.0F, 0.0F}, kBearer)};
  lit.Step(first, 0);
  lit.Step(first, 1000);
  const std::uint32_t seed = lit.drawn()[0].seed;
  // Le porteur marche : c'est la MÊME flamme, à sa nouvelle place.
  const std::array<BurningFlame, 1> walked = {TorchAt({12.0F, 0.0F, 4.0F}, kBearer)};
  lit.Step(walked, 1016);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].anchor == glm::vec3{12.0F, 0.0F, 4.0F});
  CHECK(lit.drawn()[0].strength == 1.0F);
  CHECK(lit.drawn()[0].seed == seed);
  // ⚠ SANS DÉLAI : restée en l'air derrière un porteur parti, elle mentirait.
  lit.Step({}, 1316);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].strength == Catch::Approx(0.5F).margin(0.02F));
}

TEST_CASE("l'heure d'une flamme avance avec l'instant, à son allure", "[flame]") {
  LitFlames lit = FullyLit(4000);
  CHECK(lit.drawn()[0].clock_seconds ==
        Catch::Approx(4.0 * static_cast<double>(ro::render::FlamePace(kSphinxScale))));
}

TEST_CASE("les flammes posées se déplacent avec le monde, et s'oublient d'un coup", "[flame]") {
  LitFlames lit = FullyLit(1000);
  lit.Shift({100.0F, 0.0F, -50.0F});
  CHECK(lit.drawn()[0].anchor == glm::vec3{100.0F, 0.0F, -50.0F});
  // Le nœud, déplacé de même, retrouve SA flamme au lieu d'en allumer une autre.
  const std::array<BurningFlame, 1> burning = {TorchAt({100.0F, 0.0F, -50.0F})};
  lit.Step(burning, 1016);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].strength == 1.0F);

  lit.Clear();
  CHECK(lit.drawn().empty());
  lit.Step({}, 2000);
  CHECK(lit.drawn().empty());
}

TEST_CASE("une flamme élancée grandit vers le haut et garde sa base", "[flame]") {
  // 🔴 LA BASE NE BOUGE PAS : une flamme réglée plus haute resterait sinon
  // suspendue au-dessus de sa vasque.
  const ro::mapedit::FlameLook tall{.height = 2.0F};
  const glm::vec2 base = PixelsOfLocal({0.0F, 0.0F}, 1.0F);
  const std::array<glm::vec2, 4> plain = ro::render::FlamePanelPixels(1.0F);
  const std::array<glm::vec2, 4> grown = ro::render::FlamePanelPixels(1.0F, tall);
  // Le haut du panneau monte de deux fois sa hauteur au-dessus de la base.
  CHECK(base.y - grown[0].y == Catch::Approx(2.0F * (base.y - plain[0].y)));
  // Et la demi-largeur, comptée en hauteurs, s'amincit de moitié.
  CHECK(ro::render::FlameHalfWidthRatio(tall) ==
        Catch::Approx(ro::render::FlameHalfWidthRatio({}) / 2.0F));
}

TEST_CASE("une flamme trapue élargit son panneau au lieu d'en sortir", "[flame]") {
  const ro::mapedit::FlameLook squat{.height = 0.5F, .width = 3.0F};
  const std::array<glm::vec2, 4> locals = ro::render::FlamePanelLocals(squat);
  // Le panneau tient plusieurs demi-largeurs de flamme, de part et d'autre.
  CHECK(locals[1].x >= ro::render::kFlamePanelHalfWidths * ro::render::FlameHalfWidthRatio(squat));
  CHECK(locals[1].x > ro::render::kFlamePanelHalfWidth);
  // Une flamme ordinaire garde le panneau de toujours.
  CHECK(ro::render::FlamePanelLocals()[1].x == Catch::Approx(ro::render::kFlamePanelHalfWidth));
}

TEST_CASE("une flamme garde le réglage que son nœud lui donne", "[flame]") {
  LitFlames lit;
  const ro::mapedit::FlameLook green{.hue_degrees = 120.0F};
  BurningFlame asked = TorchAt({0.0F, 0.0F, 0.0F});
  asked.look = green;
  const std::array<BurningFlame, 1> burning = {asked};
  lit.Step(burning, 0);
  REQUIRE(lit.drawn().size() == 1);
  CHECK(lit.drawn()[0].look == green);
}
