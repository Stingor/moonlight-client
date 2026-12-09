#include "ro/render/actor_layers.h"

#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/formats/imf.h"

#include "support/imf_builder.h"

using ro::formats::ParseImf;
using ro::render::ActorPart;
using ro::render::GarmentPlacement;
using ro::render::HeadDrawsBehind;
using ro::render::IsBackView;
using ro::render::LayerRank;
using ro::render::PartDrawOrder;
using ro::test_support::BuildImf;
using ro::test_support::ImfSpec;

namespace {

// Un acteur complet : les neuf parties du client.
std::vector<ActorPart> AllParts() {
  return {ActorPart::kBody,           ActorPart::kHead,        ActorPart::kHeadgearLow,
          ActorPart::kHeadgearMiddle, ActorPart::kHeadgearTop, ActorPart::kWeapon,
          ActorPart::kWeaponTrail,    ActorPart::kShield,      ActorPart::kGarment};
}

// Le rang de dessin d'une partie, ou la taille de la liste si elle est absente.
std::size_t RankOf(const std::vector<ActorPart>& order, ActorPart part) {
  for (std::size_t index = 0; index < order.size(); ++index) {
    if (order[index] == part) {
      return index;
    }
  }
  return order.size();
}

// L'ordre sans la cape.
std::vector<ActorPart> WithoutGarment(const std::vector<ActorPart>& order) {
  std::vector<ActorPart> rest;
  for (const ActorPart part : order) {
    if (part != ActorPart::kGarment) {
      rest.push_back(part);
    }
  }
  return rest;
}

// La cape passe devant : le cas ordinaire.
constexpr bool kGarmentOnTop = false;
constexpr bool kGarmentBehind = true;

}  // namespace

TEST_CASE("Direction : seules les directions 2 à 5 montrent le dos", "[render][layers]") {
  CHECK_FALSE(IsBackView(0));
  CHECK_FALSE(IsBackView(1));
  CHECK(IsBackView(2));
  CHECK(IsBackView(5));
  CHECK_FALSE(IsBackView(6));
  CHECK_FALSE(IsBackView(7));
  // Une direction hors bornes revient dans le groupe.
  CHECK(IsBackView(10));
}

TEST_CASE("Ordre : la tête se dessine PAR-DESSUS le corps", "[render][layers]") {
  // De face comme de dos : le corps porte la base du cou, et l'émettre après
  // la tête lui recouvrirait le bas du visage.
  CHECK(RankOf(PartDrawOrder(AllParts(), 0, kGarmentOnTop), ActorPart::kHead) >
        RankOf(PartDrawOrder(AllParts(), 0, kGarmentOnTop), ActorPart::kBody));
  CHECK(RankOf(PartDrawOrder(AllParts(), 3, kGarmentOnTop), ActorPart::kHead) >
        RankOf(PartDrawOrder(AllParts(), 3, kGarmentOnTop), ActorPart::kBody));
}

TEST_CASE("Ordre : le bouclier est la seule pièce qui change de camp", "[render][layers]") {
  // De face il passe devant le corps ; de dos il passe DERRIÈRE, le
  // personnage le portant de l'autre côté. Aucune autre partie ne bouge.
  const std::vector<ActorPart> front = PartDrawOrder(AllParts(), 0, kGarmentOnTop);
  const std::vector<ActorPart> back = PartDrawOrder(AllParts(), 3, kGarmentOnTop);

  CHECK(RankOf(front, ActorPart::kShield) > RankOf(front, ActorPart::kBody));
  CHECK(RankOf(back, ActorPart::kShield) < RankOf(back, ActorPart::kBody));
}

TEST_CASE("Ordre : de dos, coiffes et cape passent au-dessus de l'arme", "[render][layers]") {
  // C'est l'effet du retri : elles reçoivent une clé bien supérieure à celle
  // des autres parties.
  const std::vector<ActorPart> order = PartDrawOrder(AllParts(), 3, kGarmentOnTop);
  CHECK(RankOf(order, ActorPart::kHeadgearLow) > RankOf(order, ActorPart::kWeapon));
  CHECK(RankOf(order, ActorPart::kGarment) > RankOf(order, ActorPart::kWeapon));
}

TEST_CASE("Ordre : de face, ce que les mains tiennent passe devant coiffes et cape",
          "[render][layers]") {
  for (const std::size_t direction :
       {std::size_t{0}, std::size_t{1}, std::size_t{6}, std::size_t{7}}) {
    const std::vector<ActorPart> order = PartDrawOrder(AllParts(), direction, kGarmentOnTop);
    CHECK(RankOf(order, ActorPart::kWeapon) > RankOf(order, ActorPart::kHeadgearTop));
    CHECK(RankOf(order, ActorPart::kWeapon) > RankOf(order, ActorPart::kGarment));
    CHECK(RankOf(order, ActorPart::kShield) > RankOf(order, ActorPart::kWeapon));
    // Une traînée reste sous les coiffes.
    CHECK(RankOf(order, ActorPart::kWeaponTrail) < RankOf(order, ActorPart::kHeadgearLow));

    // La seconde arme d'un ambidextre, elle, monte entre l'arme et le bouclier.
    const std::vector<ActorPart> dual =
        PartDrawOrder(AllParts(), direction, kGarmentOnTop, /*off_hand_weapon=*/true);
    CHECK(RankOf(dual, ActorPart::kWeaponTrail) > RankOf(dual, ActorPart::kWeapon));
    CHECK(RankOf(dual, ActorPart::kWeaponTrail) < RankOf(dual, ActorPart::kShield));
  }
}

TEST_CASE("Ordre : les coiffes s'empilent bas, milieu, haut", "[render][layers]") {
  const std::vector<ActorPart> order = PartDrawOrder(AllParts(), 0, kGarmentOnTop);
  CHECK(RankOf(order, ActorPart::kHeadgearLow) < RankOf(order, ActorPart::kHeadgearMiddle));
  CHECK(RankOf(order, ActorPart::kHeadgearMiddle) < RankOf(order, ActorPart::kHeadgearTop));
  // La cape passe au-dessus des trois.
  CHECK(RankOf(order, ActorPart::kGarment) > RankOf(order, ActorPart::kHeadgearTop));
}

TEST_CASE("Ordre : une coiffe à qui la table donne un rang quitte celui de son emplacement",
          "[render][layers]") {
  const std::vector<ActorPart> parts = AllParts();
  // Un rang par partie présente ; seul celui de la coiffe du milieu est donné.
  std::vector<LayerRank> ranks(parts.size());
  ranks[RankOf(parts, ActorPart::kHeadgearMiddle)] = LayerRank{.front = 350, .back = 150};

  const std::vector<ActorPart> front = PartDrawOrder(parts, 0, kGarmentOnTop, false, ranks);
  // De face, au-dessus de la coiffe haute et sous la cape.
  CHECK(RankOf(front, ActorPart::kHeadgearMiddle) > RankOf(front, ActorPart::kHeadgearTop));
  CHECK(RankOf(front, ActorPart::kHeadgearMiddle) < RankOf(front, ActorPart::kGarment));
  // Ce que les mains tiennent reste devant.
  CHECK(RankOf(front, ActorPart::kHeadgearMiddle) < RankOf(front, ActorPart::kWeapon));

  // De dos, son rang de dos : entre la coiffe basse et la haute.
  const std::vector<ActorPart> back = PartDrawOrder(parts, 3, kGarmentOnTop, false, ranks);
  CHECK(RankOf(back, ActorPart::kHeadgearMiddle) > RankOf(back, ActorPart::kHeadgearLow));
  CHECK(RankOf(back, ActorPart::kHeadgearMiddle) < RankOf(back, ActorPart::kHeadgearTop));

  // Un rang posé sur une autre partie qu'une coiffe ne la déplace pas.
  std::vector<LayerRank> on_head(parts.size());
  on_head[RankOf(parts, ActorPart::kHead)] = LayerRank{.front = 450};
  CHECK(PartDrawOrder(parts, 0, kGarmentOnTop, false, on_head) ==
        PartDrawOrder(parts, 0, kGarmentOnTop));
  // Sans rang, rien ne change.
  CHECK(PartDrawOrder(parts, 0, kGarmentOnTop, false, std::vector<LayerRank>(parts.size())) ==
        PartDrawOrder(parts, 0, kGarmentOnTop));
}

TEST_CASE("Ordre : mise derrière, la cape précède tout, bouclier compris", "[render][layers]") {
  // Le jeu la dessine alors dans une passe à part, avant l'acteur entier — de
  // dos aussi, où le bouclier passe pourtant derrière le corps.
  for (const std::size_t direction : {std::size_t{0}, std::size_t{3}}) {
    const std::vector<ActorPart> behind = PartDrawOrder(AllParts(), direction, kGarmentBehind);
    REQUIRE_FALSE(behind.empty());
    CHECK(behind.front() == ActorPart::kGarment);
    // Le reste garde son ordre.
    CHECK(WithoutGarment(behind) ==
          WithoutGarment(PartDrawOrder(AllParts(), direction, kGarmentOnTop)));
  }
  // Sans cape, la consigne n'invente rien.
  const std::vector<ActorPart> present = {ActorPart::kBody, ActorPart::kHead};
  CHECK(PartDrawOrder(present, 0, kGarmentBehind) == PartDrawOrder(present, 0, kGarmentOnTop));
}

TEST_CASE("Ordre : les parties absentes ne sont pas inventées", "[render][layers]") {
  // Un personnage sans arme ni bouclier ne doit pas se voir attribuer un rang
  // pour elles : l'appelant boucle sur ce que rend cette fonction.
  const std::vector<ActorPart> present = {ActorPart::kBody, ActorPart::kHead};
  const std::vector<ActorPart> order = PartDrawOrder(present, 0, kGarmentOnTop);
  REQUIRE(order.size() == 2);
  CHECK(order[0] == ActorPart::kBody);
  CHECK(order[1] == ActorPart::kHead);
}

TEST_CASE("Ordre : aucune partie donne une liste vide", "[render][layers]") {
  CHECK(PartDrawOrder({}, 0, kGarmentOnTop).empty());
}

TEST_CASE("Ordre : la tête mise derrière prend la place du corps, et lui seul bouge",
          "[render][layers]") {
  for (const std::size_t direction : {std::size_t{0}, std::size_t{3}}) {
    const std::vector<ActorPart> usual = PartDrawOrder(AllParts(), direction, kGarmentOnTop);
    const std::vector<ActorPart> behind =
        PartDrawOrder(AllParts(), direction, kGarmentOnTop, false, {}, /*head_behind=*/true);
    CHECK(RankOf(behind, ActorPart::kHead) == RankOf(usual, ActorPart::kBody));
    CHECK(RankOf(behind, ActorPart::kBody) == RankOf(usual, ActorPart::kHead));
    for (const ActorPart part : AllParts()) {
      if (part != ActorPart::kBody && part != ActorPart::kHead) {
        CHECK(RankOf(behind, part) == RankOf(usual, part));
      }
    }
  }
  // Avec la cape mise derrière, elle reste la première.
  const std::vector<ActorPart> both =
      PartDrawOrder(AllParts(), 0, kGarmentBehind, false, {}, /*head_behind=*/true);
  REQUIRE(both.size() == AllParts().size());
  CHECK(both[0] == ActorPart::kGarment);
  CHECK(both[1] == ActorPart::kHead);
  CHECK(both[2] == ActorPart::kBody);
}

TEST_CASE("Imf : la tête passe derrière quand c'est elle que le jeu tire en premier",
          "[render][layers]") {
  // Action zéro : trois images. Le corps est tiré d'abord sur la première, la
  // tête sur la deuxième ; la troisième n'existe que pour le corps.
  const ImfSpec layers = {
      {{{1, 0, 0}, {0, 0, 0}, {0, 0, 0}}},
      {{{0, 0, 0}, {1, 0, 0}}},
  };
  auto imf = ParseImf(BuildImf(layers));
  REQUIRE(imf.has_value());
  CHECK_FALSE(HeadDrawsBehind(*imf, 0, 0));
  CHECK(HeadDrawsBehind(*imf, 0, 1));
  // Une image ou une action absente garde l'ordre ordinaire.
  CHECK_FALSE(HeadDrawsBehind(*imf, 0, 2));
  CHECK_FALSE(HeadDrawsBehind(*imf, 1, 0));

  // Deux calques de rang un : le corps, qui vient le premier, est tiré d'abord.
  auto tie = ParseImf(BuildImf({{{{1, 0, 0}}}, {{{1, 0, 0}}}}));
  REQUIRE(tie.has_value());
  CHECK_FALSE(HeadDrawsBehind(*tie, 0, 0));
}

TEST_CASE("Placement : la cape passe derrière pour les images listées, devant sinon",
          "[render][layers]") {
  GarmentPlacement placement;
  placement.behind_frames[0] = {0, 1};
  placement.behind_frames[8] = {3};
  CHECK(placement.DrawsBehind(0, 0));
  CHECK(placement.DrawsBehind(0, 1));
  CHECK_FALSE(placement.DrawsBehind(0, 2));
  CHECK(placement.DrawsBehind(8, 3));
  CHECK_FALSE(placement.DrawsBehind(8, 0));
  CHECK_FALSE(placement.DrawsBehind(1, 0));
  // Sans table, devant, toujours.
  CHECK_FALSE(GarmentPlacement{}.DrawsBehind(0, 0));
}
