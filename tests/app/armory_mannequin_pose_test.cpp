// La pose d'un mannequin : debout, tourné, assis ou couché, selon les
// directions et les poses où ce qu'il porte se montre.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/formats/act.h"
#include "ro/formats/spr.h"
#include "ro/render/actor_layers.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/actor_vignette.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_frame.h"

#include "items/armory_mannequin_canvas.h"
#include "support/sprite_builder.h"

using moonclient::ArmoryMannequinPose;
using moonclient::ArmoryMannequinTurn;
using moonclient::kArmoryMannequinFacing;
using ro::render::ActorLook;

namespace {

// Un corps de joueur nu : la pose ne lit que ce qu'il tient en main.
[[nodiscard]] ActorLook Body() {
  ActorLook body;
  body.player = true;
  return body;
}

// LES IMAGES DE L'ACTION DE MORT des ACT d'essai : le corps tombe, puis gît.
constexpr std::size_t kDeathFrames = 3;

// LES IMAGES DU SPRITE D'UNE PIÈCE PORTÉE : un carré bleu qui déborde du
// corps, et un petit carré rouge, de la taille du corps, qu'une pièce plus
// large dessinée après lui couvre tout entier.
constexpr std::int32_t kSeenFrame = 0;
constexpr std::int32_t kCoveredFrame = 1;

// UN ACT dont chaque action tient une image, et `kDeathFrames` pour la mort ;
// son calque se dessine dans les animations `shown`, et reste vide
// (`frame_index` à -1) dans les autres, jusqu'à la mort comprise. Debout — au
// repos et en garde —, il ne se dessine que vers `standing_facing`, quand
// cette liste n'est pas vide, et il est couvert vers `covered_facing`.
[[nodiscard]] ro::formats::ActAnimation ActShowing(
    std::initializer_list<std::size_t> shown,
    std::initializer_list<std::size_t> standing_facing = {},
    std::initializer_list<std::size_t> covered_facing = {}) {
  ro::test_support::ActBuildOptions options;
  for (std::size_t animation = 0; animation <= ro::render::kAnimationDie; ++animation) {
    const bool standing =
        animation == ro::render::kAnimationIdle || animation == ro::render::kAnimationReady;
    const std::size_t frames = animation == ro::render::kAnimationDie ? kDeathFrames : 1;
    for (std::size_t direction = 0; direction < ro::render::kDirectionCount; ++direction) {
      const bool faced = !standing || standing_facing.size() == 0 ||
                         std::ranges::find(standing_facing, direction) != standing_facing.end();
      const bool drawn = faced && std::ranges::find(shown, animation) != shown.end();
      const bool covered =
          standing && std::ranges::find(covered_facing, direction) != covered_facing.end();
      ro::test_support::ActFrameSpec frame;
      frame.layers.push_back(ro::test_support::ActLayerSpec{
          .frame_index = !drawn ? -1 : (covered ? kCoveredFrame : kSeenFrame)});
      frame.anchors.emplace_back();
      options.actions.push_back(
          ro::test_support::ActActionSpec{.frames = std::vector(frames, frame)});
      options.speeds.push_back(4.0F);
    }
  }
  auto animation = ro::formats::ActAnimation::Parse(ro::test_support::BuildAct(options));
  REQUIRE(animation.has_value());
  return std::move(*animation);
}

[[nodiscard]] ro::formats::SprSprite SpriteOf(const ro::test_support::SprBuildOptions& options) {
  auto sprite = ro::formats::SprSprite::Parse(ro::test_support::BuildSpr(options));
  REQUIRE(sprite.has_value());
  return std::move(*sprite);
}

// LE VESTIAIRE D'ESSAI : un corps et une tête rouges, visibles partout, et les
// pièces portées, chacune avec son ACT : la première du sprite bleu, la
// suivante d'une barre verte plus large que lui et moins haute, pour que
// chacune garde des pixels que l'autre ne couvre pas. Il ne se copie pas :
// les tenues qu'il habille pointent dans ses sprites.
class Fittings {
 public:
  Fittings()
      : body_(SpriteOf({.indexed = {{2, 2, {1, 1, 1, 1}}}, .palette = {{0, 0, 0}, {255, 0, 0}}})),
        worn_(SpriteOf({.indexed = {{4, 4, std::vector<std::uint8_t>(16, 2)}, {2, 2, {1, 1, 1, 1}}},
                        .palette = {{0, 0, 0}, {255, 0, 0}, {0, 0, 255}}})),
        wide_(SpriteOf({.indexed = {{8, 2, std::vector<std::uint8_t>(16, 1)}, {2, 2, {2, 2, 2, 2}}},
                        .palette = {{0, 0, 0}, {0, 255, 0}, {255, 0, 0}}})),
        everywhere_(ActShowing({ro::render::kAnimationIdle, ro::render::kAnimationSit,
                                ro::render::kAnimationReady, ro::render::kAnimationDie})) {}
  Fittings(const Fittings&) = delete;
  Fittings& operator=(const Fittings&) = delete;

  using Worn = std::pair<const ro::formats::ActAnimation*, ro::render::ActorPart>;
  [[nodiscard]] ro::render::ActorOutfit Dress(std::initializer_list<Worn> worn) const {
    std::vector<ro::render::ActorPiece> pieces{
        {.sprite = &body_, .animation = &everywhere_, .part = ro::render::ActorPart::kBody},
        {.sprite = &body_,
         .animation = &everywhere_,
         .part = ro::render::ActorPart::kHead,
         .is_head = true}};
    for (const auto& [act, part] : worn) {
      const bool first = pieces.size() == kBareParts;
      pieces.push_back({.sprite = first ? &worn_ : &wide_, .animation = act, .part = part});
      // Une cape du dessus : dessinée après les coiffes, elle peut les couvrir.
      if (part == ro::render::ActorPart::kGarment) {
        pieces.back().layer_priority =
            ro::render::LayerPriority::Uniform(ro::render::kTopLayerGarmentPriority);
      }
    }
    return ro::render::ActorOutfit(std::move(pieces));
  }

  [[nodiscard]] const ro::formats::ActAnimation& everywhere() const noexcept { return everywhere_; }

 private:
  // Le corps et la tête.
  static constexpr std::size_t kBareParts = 2;
  ro::formats::SprSprite body_;
  ro::formats::SprSprite worn_;
  ro::formats::SprSprite wide_;
  ro::formats::ActAnimation everywhere_;
};

}  // namespace

TEST_CASE("Mannequins : un costume qui ne se montre qu'assis ou mort y met son mannequin",
          "[app][armory][mannequin]") {
  using ro::render::ActorPart;
  using ro::render::kAnimationDie;
  using ro::render::kAnimationIdle;
  using ro::render::kAnimationReady;
  using ro::render::kAnimationSit;
  const Fittings fittings;
  const ro::formats::ActAnimation seated_only = ActShowing({kAnimationSit});
  const ro::formats::ActAnimation dead_only = ActShowing({kAnimationDie});
  const ro::formats::ActAnimation seated_or_dead = ActShowing({kAnimationSit, kAnimationDie});
  const ro::formats::ActAnimation nowhere = ActShowing({});
  ActorLook armed = Body();
  armed.weapon = 1;

  // LA TENTE : rien debout, ni au repos ni en garde ; tout assis, de face
  // comme de dos, sur l'image zéro du regard droit.
  ro::render::ActorOutfit tent = fittings.Dress({{&seated_only, ActorPart::kHeadgearTop}});
  for (const ActorLook& look : {Body(), armed}) {
    const ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(tent, look);
    CHECK(pose.animation == kAnimationSit);
    CHECK(pose.direction == kArmoryMannequinFacing);
    CHECK(pose.held_frame == std::optional<std::size_t>(0));
  }
  constexpr std::size_t kBackDirection = 3;
  ro::render::ActorOutfit seat = fittings.Dress({{&seated_only, ActorPart::kGarment}});
  const ro::render::ActorVignette::Pose seated = ArmoryMannequinPose(seat, Body(), kBackDirection);
  CHECK(seated.animation == kAnimationSit);
  CHECK(seated.direction == kBackDirection);

  // LE GISANT : rien debout ni assis ; tout mort, sur l'image où le corps est à
  // terre. Montré assis comme mort, un costume s'assoit.
  ro::render::ActorOutfit lying = fittings.Dress({{&dead_only, ActorPart::kHeadgearTop}});
  for (const ActorLook& look : {Body(), armed}) {
    const ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(lying, look);
    CHECK(pose.animation == kAnimationDie);
    CHECK(pose.held_frame == std::optional<std::size_t>(kDeathFrames - 1));
  }
  ro::render::ActorOutfit both = fittings.Dress({{&seated_or_dead, ActorPart::kHeadgearTop}});
  CHECK(ArmoryMannequinPose(both, Body()).animation == kAnimationSit);

  // Une coiffe qui se montre debout, et une qui ne se montre nulle part,
  // laissent le mannequin debout, de face.
  ro::render::ActorOutfit cap = fittings.Dress({{&fittings.everywhere(), ActorPart::kHeadgearTop}});
  CHECK(ArmoryMannequinPose(cap, Body()).animation == kAnimationIdle);
  CHECK(ArmoryMannequinPose(cap, armed).animation == kAnimationReady);
  CHECK(ArmoryMannequinPose(cap, Body()).direction == kArmoryMannequinFacing);
  ro::render::ActorOutfit blank = fittings.Dress({{&nowhere, ActorPart::kHeadgearTop}});
  CHECK(ArmoryMannequinPose(blank, Body()).animation == kAnimationIdle);
  CHECK(ArmoryMannequinPose(blank, Body()).direction == kArmoryMannequinFacing);
}

TEST_CASE("Mannequins : un costume qui ne se voit debout que de dos ou de côté tourne le mannequin",
          "[app][armory][mannequin]") {
  using ro::render::ActorPart;
  using ro::render::kAnimationDie;
  using ro::render::kAnimationIdle;
  using ro::render::kAnimationReady;
  using ro::render::kAnimationSit;
  const Fittings fittings;
  constexpr std::size_t kFrontLeft = 1;
  constexpr std::size_t kBackLeft = 3;
  constexpr std::size_t kBack = 4;
  constexpr std::size_t kBackRight = 5;
  constexpr std::size_t kRight = 6;
  // LE RUBAN NOUÉ DERRIÈRE LA TÊTE : debout, il a un calque de trois quarts
  // face, mais ce qui est dessiné après lui le couvre ; il se voit de dos.
  // Assis et couché, partout.
  const ro::formats::ActAnimation ribbon_act =
      ActShowing({kAnimationIdle, kAnimationSit, kAnimationReady, kAnimationDie},
                 {kFrontLeft, kBackLeft, kBack, kBackRight}, {kFrontLeft});
  // L'ombre posée au sol à droite : debout, de ce côté-là seulement.
  const ro::formats::ActAnimation shadow_act =
      ActShowing({kAnimationIdle, kAnimationReady, kAnimationDie}, {kRight});
  const ro::formats::ActAnimation back_cape_act =
      ActShowing({kAnimationIdle, kAnimationReady}, {kBack});
  const ro::formats::ActAnimation seated_only = ActShowing({kAnimationSit});
  ActorLook armed = Body();
  armed.weapon = 1;

  // LE RUBAN, sous une cape vue partout, reste debout, au repos comme en
  // garde, tourné vers la première direction du tour où il se voit : trois
  // quarts dos, avant le dos plein ; trois quarts face, la cape, dessinée
  // après lui, couvre tout son calque.
  ro::render::ActorOutfit ribbon = fittings.Dress(
      {{&ribbon_act, ActorPart::kHeadgearTop}, {&fittings.everywhere(), ActorPart::kGarment}});
  const ro::render::ActorVignette::Pose resting = ArmoryMannequinPose(ribbon, Body());
  CHECK(resting.animation == kAnimationIdle);
  CHECK(resting.direction == kBackLeft);
  CHECK(resting.held_frame == std::optional<std::size_t>(0));
  const ro::render::ActorVignette::Pose guarding = ArmoryMannequinPose(ribbon, armed);
  CHECK(guarding.animation == kAnimationReady);
  CHECK(guarding.direction == kBackLeft);

  // L'OMBRE, debout, tournée vers sa droite plutôt que couchée de face.
  ro::render::ActorOutfit shadow = fittings.Dress({{&shadow_act, ActorPart::kHeadgearTop}});
  const ro::render::ActorVignette::Pose shadowed = ArmoryMannequinPose(shadow, Body());
  CHECK(shadowed.animation == kAnimationIdle);
  CHECK(shadowed.direction == kRight);

  // UN SET QUI PORTE DEUX COSTUMES DE CE GENRE se tourne vers la première
  // direction qui les montre tous deux : le dos plein, où le ruban et la cape
  // se voient, et non trois quarts dos, où seul le ruban se voit.
  ro::render::ActorOutfit pair = fittings.Dress(
      {{&ribbon_act, ActorPart::kHeadgearTop}, {&back_cape_act, ActorPart::kGarment}});
  const ro::render::ActorVignette::Pose paired = ArmoryMannequinPose(pair, Body());
  CHECK(paired.animation == kAnimationIdle);
  CHECK(paired.direction == kBack);

  // Le ruban et la tente : debout, aucune direction ne montre les deux ; assis
  // de face, si. Le set s'assoit, sans tourner.
  ro::render::ActorOutfit camp = fittings.Dress(
      {{&ribbon_act, ActorPart::kHeadgearMiddle}, {&seated_only, ActorPart::kHeadgearTop}});
  const ro::render::ActorVignette::Pose camped = ArmoryMannequinPose(camp, Body());
  CHECK(camped.animation == kAnimationSit);
  CHECK(camped.direction == kArmoryMannequinFacing);
}

TEST_CASE("Mannequins : l'ordre du tour part de la direction habituelle, et finit au dos",
          "[app][armory][mannequin]") {
  constexpr std::size_t kGarmentDirection = 3;
  std::vector<std::size_t> from_front;
  std::vector<std::size_t> from_garment;
  for (std::size_t step = 0; step < ro::render::kDirectionCount; ++step) {
    from_front.push_back(ArmoryMannequinTurn(kArmoryMannequinFacing, step));
    from_garment.push_back(ArmoryMannequinTurn(kGarmentDirection, step));
  }
  CHECK(from_front == std::vector<std::size_t>{0, 1, 7, 2, 6, 3, 5, 4});
  CHECK(from_garment == std::vector<std::size_t>{3, 4, 2, 5, 1, 6, 0, 7});
}
