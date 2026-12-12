#include "ro/render/actor_layers.h"

#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/formats/imf.h"

#include "support/imf_builder.h"

using ro::formats::ParseImf;
using ro::render::ActorPart;
using ro::render::GarmentPlacement;
using ro::render::HeadDrawsBehind;
using ro::render::IsBackView;
using ro::render::kTopLayerGarmentPriority;
using ro::render::kUndrawnPriority;
using ro::render::LayerPriority;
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

// Une priorité par partie de `AllParts()`, aucune donnée.
std::vector<std::optional<LayerPriority>> NoPriorities() {
  return std::vector<std::optional<LayerPriority>>(AllParts().size());
}

// La priorité de `part` dans une suite alignée sur `AllParts()`.
std::optional<LayerPriority>& PriorityOf(std::vector<std::optional<LayerPriority>>& priorities,
                                         ActorPart part) {
  return priorities[RankOf(AllParts(), part)];
}

// La cape passe devant : le cas ordinaire.
constexpr bool kGarmentOnTop = false;
constexpr bool kGarmentBehind = true;
constexpr std::size_t kFront = 0;
constexpr std::size_t kBack = 3;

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
  CHECK(RankOf(PartDrawOrder(AllParts(), kFront, kGarmentOnTop), ActorPart::kHead) >
        RankOf(PartDrawOrder(AllParts(), kFront, kGarmentOnTop), ActorPart::kBody));
  CHECK(RankOf(PartDrawOrder(AllParts(), kBack, kGarmentOnTop), ActorPart::kHead) >
        RankOf(PartDrawOrder(AllParts(), kBack, kGarmentOnTop), ActorPart::kBody));
}

TEST_CASE("Ordre : le bouclier est la seule pièce qui change de camp", "[render][layers]") {
  // De face il passe devant le corps ; de dos il passe DERRIÈRE, le
  // personnage le portant de l'autre côté. Aucune autre partie ne bouge.
  const std::vector<ActorPart> front = PartDrawOrder(AllParts(), kFront, kGarmentOnTop);
  const std::vector<ActorPart> back = PartDrawOrder(AllParts(), kBack, kGarmentOnTop);

  CHECK(RankOf(front, ActorPart::kShield) > RankOf(front, ActorPart::kBody));
  CHECK(RankOf(back, ActorPart::kShield) < RankOf(back, ActorPart::kBody));
}

TEST_CASE("Ordre : les coiffes s'empilent milieu, haute, basse, au-dessus du reste",
          "[render][layers]") {
  const std::vector<ActorPart> order = PartDrawOrder(AllParts(), kBack, kGarmentOnTop);
  CHECK(RankOf(order, ActorPart::kHeadgearMiddle) < RankOf(order, ActorPart::kHeadgearTop));
  CHECK(RankOf(order, ActorPart::kHeadgearTop) < RankOf(order, ActorPart::kHeadgearLow));
  // De dos, au-dessus de l'arme : leur priorité dépasse toute clé d'émission.
  CHECK(RankOf(order, ActorPart::kHeadgearMiddle) > RankOf(order, ActorPart::kWeapon));
  CHECK(RankOf(order, ActorPart::kHeadgearMiddle) > RankOf(order, ActorPart::kWeaponTrail));
}

TEST_CASE("Ordre : la cape ordinaire suit le corps, sous la tête ; celle du dessus monte",
          "[render][layers]") {
  for (const std::size_t direction : {kFront, kBack}) {
    const std::vector<ActorPart> order = PartDrawOrder(AllParts(), direction, kGarmentOnTop);
    CHECK(RankOf(order, ActorPart::kGarment) == RankOf(order, ActorPart::kBody) + 1);
    CHECK(RankOf(order, ActorPart::kGarment) < RankOf(order, ActorPart::kHead));
  }

  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  PriorityOf(priorities, ActorPart::kGarment) = LayerPriority::Uniform(kTopLayerGarmentPriority);
  // Une coiffe que la table met à 404 passe encore au-dessus.
  PriorityOf(priorities, ActorPart::kHeadgearMiddle) = LayerPriority::Uniform(404);
  const std::vector<ActorPart> top =
      PartDrawOrder(AllParts(), kBack, kGarmentOnTop, false, priorities);
  CHECK(RankOf(top, ActorPart::kGarment) > RankOf(top, ActorPart::kHeadgearLow));
  CHECK(RankOf(top, ActorPart::kGarment) > RankOf(top, ActorPart::kWeapon));
  CHECK(RankOf(top, ActorPart::kGarment) < RankOf(top, ActorPart::kHeadgearMiddle));
}

TEST_CASE("Ordre : de face, ce que les mains tiennent passe devant toute priorité",
          "[render][layers]") {
  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  PriorityOf(priorities, ActorPart::kGarment) = LayerPriority::Uniform(kTopLayerGarmentPriority);
  PriorityOf(priorities, ActorPart::kHeadgearTop) = LayerPriority::Uniform(404);
  for (const std::size_t direction :
       {std::size_t{0}, std::size_t{1}, std::size_t{6}, std::size_t{7}}) {
    const std::vector<ActorPart> order =
        PartDrawOrder(AllParts(), direction, kGarmentOnTop, false, priorities);
    CHECK(RankOf(order, ActorPart::kWeapon) > RankOf(order, ActorPart::kHeadgearTop));
    CHECK(RankOf(order, ActorPart::kWeapon) > RankOf(order, ActorPart::kGarment));
    CHECK(RankOf(order, ActorPart::kShield) > RankOf(order, ActorPart::kWeapon));
    // Une traînée reste sous les coiffes.
    CHECK(RankOf(order, ActorPart::kWeaponTrail) < RankOf(order, ActorPart::kHeadgearLow));

    // La seconde arme d'un ambidextre, elle, monte entre l'arme et le bouclier.
    const std::vector<ActorPart> dual =
        PartDrawOrder(AllParts(), direction, kGarmentOnTop, /*off_hand_weapon=*/true, priorities);
    CHECK(RankOf(dual, ActorPart::kWeaponTrail) > RankOf(dual, ActorPart::kWeapon));
    CHECK(RankOf(dual, ActorPart::kWeaponTrail) < RankOf(dual, ActorPart::kShield));
  }
}

TEST_CASE("Ordre : la priorité d'une coiffe vaut direction par direction", "[render][layers]") {
  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  // La coiffe du milieu à 304, mais à -100 de face : sous le corps lui-même.
  LayerPriority turned = LayerPriority::Uniform(304);
  turned.by_direction[0] = -100;
  PriorityOf(priorities, ActorPart::kHeadgearMiddle) = turned;

  const std::vector<ActorPart> front =
      PartDrawOrder(AllParts(), kFront, kGarmentOnTop, false, priorities);
  REQUIRE_FALSE(front.empty());
  CHECK(front.front() == ActorPart::kHeadgearMiddle);

  const std::vector<ActorPart> back =
      PartDrawOrder(AllParts(), kBack, kGarmentOnTop, false, priorities);
  CHECK(RankOf(back, ActorPart::kHeadgearMiddle) > RankOf(back, ActorPart::kHeadgearLow));

  // Plus bas encore que la cape mise derrière.
  const std::vector<ActorPart> behind =
      PartDrawOrder(AllParts(), kFront, kGarmentBehind, false, priorities);
  REQUIRE(behind.size() >= 2);
  CHECK(behind[0] == ActorPart::kHeadgearMiddle);
  CHECK(behind[1] == ActorPart::kGarment);
}

TEST_CASE("Ordre : deux priorités égales gardent l'ordre d'émission", "[render][layers]") {
  // La coiffe haute rangée au défaut de la basse : les deux se dessinent, la
  // basse, émise la première, dessous.
  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  PriorityOf(priorities, ActorPart::kHeadgearTop) = LayerPriority::Uniform(300);
  const std::vector<ActorPart> order =
      PartDrawOrder(AllParts(), kBack, kGarmentOnTop, false, priorities);
  CHECK(order.size() == AllParts().size());
  CHECK(RankOf(order, ActorPart::kHeadgearLow) + 1 == RankOf(order, ActorPart::kHeadgearTop));
}

TEST_CASE("Ordre : une priorité de -1 ne se dessine pas", "[render][layers]") {
  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  PriorityOf(priorities, ActorPart::kHeadgearLow) = LayerPriority::Uniform(kUndrawnPriority);
  const std::vector<ActorPart> order =
      PartDrawOrder(AllParts(), kFront, kGarmentOnTop, false, priorities);
  CHECK(order.size() == AllParts().size() - 1);
  CHECK(RankOf(order, ActorPart::kHeadgearLow) == order.size());
}

TEST_CASE("Ordre : mise derrière, la cape précède tout, bouclier compris", "[render][layers]") {
  // Le jeu la dessine alors dans une passe à part, avant l'acteur entier — de
  // dos aussi, où le bouclier passe pourtant derrière le corps.
  std::vector<std::optional<LayerPriority>> priorities = NoPriorities();
  PriorityOf(priorities, ActorPart::kGarment) = LayerPriority::Uniform(kTopLayerGarmentPriority);
  for (const std::size_t direction : {kFront, kBack}) {
    const std::vector<ActorPart> behind =
        PartDrawOrder(AllParts(), direction, kGarmentBehind, false, priorities);
    REQUIRE_FALSE(behind.empty());
    CHECK(behind.front() == ActorPart::kGarment);
    // Le reste garde son ordre.
    CHECK(WithoutGarment(behind) ==
          WithoutGarment(PartDrawOrder(AllParts(), direction, kGarmentOnTop)));
  }
  // Sans cape, la consigne n'invente rien.
  const std::vector<ActorPart> present = {ActorPart::kBody, ActorPart::kHead};
  CHECK(PartDrawOrder(present, kFront, kGarmentBehind) ==
        PartDrawOrder(present, kFront, kGarmentOnTop));
}

TEST_CASE("Ordre : les parties absentes ne sont pas inventées", "[render][layers]") {
  // Un personnage sans arme ni bouclier ne doit pas se voir attribuer un rang
  // pour elles : l'appelant boucle sur ce que rend cette fonction.
  const std::vector<ActorPart> present = {ActorPart::kBody, ActorPart::kHead};
  const std::vector<ActorPart> order = PartDrawOrder(present, kFront, kGarmentOnTop);
  REQUIRE(order.size() == 2);
  CHECK(order[0] == ActorPart::kBody);
  CHECK(order[1] == ActorPart::kHead);
}

TEST_CASE("Ordre : aucune partie donne une liste vide", "[render][layers]") {
  CHECK(PartDrawOrder({}, kFront, kGarmentOnTop).empty());
}

TEST_CASE("Ordre : la tête mise derrière passe avant le corps, que la cape suit",
          "[render][layers]") {
  for (const std::size_t direction : {kFront, kBack}) {
    const std::vector<ActorPart> usual = PartDrawOrder(AllParts(), direction, kGarmentOnTop);
    const std::vector<ActorPart> behind =
        PartDrawOrder(AllParts(), direction, kGarmentOnTop, false, {}, /*head_behind=*/true);
    CHECK(RankOf(behind, ActorPart::kHead) == RankOf(usual, ActorPart::kBody));
    CHECK(RankOf(behind, ActorPart::kBody) == RankOf(usual, ActorPart::kBody) + 1);
    CHECK(RankOf(behind, ActorPart::kGarment) == RankOf(behind, ActorPart::kBody) + 1);
    for (const ActorPart part : AllParts()) {
      if (part != ActorPart::kBody && part != ActorPart::kHead && part != ActorPart::kGarment) {
        CHECK(RankOf(behind, part) == RankOf(usual, part));
      }
    }
  }
  // Avec la cape mise derrière, elle reste la première.
  const std::vector<ActorPart> both =
      PartDrawOrder(AllParts(), kFront, kGarmentBehind, false, {}, /*head_behind=*/true);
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
