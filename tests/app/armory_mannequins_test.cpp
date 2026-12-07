// LES MANNEQUINS DES SETS : l'apparence qu'un set donne au personnage connecté,
// et le cache qui n'en repeint que ce qui a changé.
//
// 🔴 CE QUE CES ESSAIS TIENNENT :
//
//   · une place libre, une pièce disparue ou non identifiée laissent le corps
//     tel qu'il est ; l'étage Costume passe par-dessus l'étage Général ;
//   · la clé du cache est l'apparence : ce qui la change repeint, le reste non ;
//   · au plus `kPaintsPerFrame` peintures par image, et seulement des sets
//     dessinés ;
//   · une toile se libère avec son set, et toutes à la fermeture.

#include "items/armory_mannequins.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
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
#include "ro/render/sprite_vignette.h"
#include "ro/sim/armory.h"
#include "ro/sim/equip_location.h"
#include "ro/sim/hat_effect_items.h"
#include "ro/ui/armory_window.h"

#include "items/armory_mannequin_canvas.h"
#include "support/sprite_builder.h"

using moonclient::ArmoryMannequinCanvas;
using moonclient::ArmoryMannequinLook;
using moonclient::ArmoryMannequinLoopMs;
using moonclient::ArmoryMannequinPose;
using moonclient::ArmoryMannequins;
using moonclient::SameArmoryMannequinLook;
using ro::render::ActorLook;
using ro::sim::Armory;
using ro::sim::ArmoryPiece;
using ro::sim::ArmorySet;
using ro::sim::ArmorySetLayer;
using ro::sim::ArmorySetPlace;
using ro::sim::ArmoryWhere;

namespace {

// Les places d'un étage, numérotées comme celles d'un set.
constexpr std::uint8_t kLowPlace = 0;
constexpr std::uint8_t kWeaponPlace = 1;
constexpr std::uint8_t kGarmentPlace = 2;
constexpr std::uint8_t kArmorPlace = 4;
constexpr std::uint8_t kShieldPlace = 5;
constexpr std::uint8_t kTopPlace = 8;
constexpr std::uint8_t kMidPlace = 9;
// Les rangs de `ActorLook::headgears`.
constexpr std::size_t kLowRank = 0;
constexpr std::size_t kMidRank = 1;
constexpr std::size_t kTopRank = 2;

constexpr std::uint16_t kMaxPieces = 3000;
constexpr std::uint16_t kMaxSets = 60;

// Le corps du personnage connecté.
constexpr std::uint32_t kKnightJob = 7;
constexpr std::uint16_t kHair = 12;
constexpr std::int16_t kHairPalette = 3;
constexpr std::int16_t kBodyPalette = 2;

// Les pièces : leur numéro, leur objet et leur apparence.
constexpr std::uint32_t kCapNo = 1;
constexpr std::uint32_t kCap = 2220;
constexpr std::uint16_t kCapView = 16;
constexpr std::uint32_t kGlassesNo = 2;
constexpr std::uint16_t kGlassesView = 47;
constexpr std::uint32_t kPipeNo = 3;
constexpr std::uint16_t kPipeView = 54;
constexpr std::uint32_t kMantleNo = 4;
constexpr std::uint16_t kMantleView = 3;
constexpr std::uint32_t kSwordNo = 5;
constexpr std::uint32_t kSword = 1116;
constexpr std::uint32_t kGuardNo = 6;
constexpr std::uint32_t kGuard = 2101;
constexpr std::uint32_t kArmorNo = 7;
constexpr std::uint32_t kCostumeHatNo = 8;
constexpr std::uint16_t kCostumeHatView = 800;
constexpr std::uint32_t kCostumeCapeNo = 9;
constexpr std::uint16_t kCostumeCapeView = 30;
// Un costume qui ne porte qu'un effet : aucune apparence.
constexpr std::uint32_t kAuraNo = 10;
// Une coiffe qui tient les trois étages, que le serveur range à la place basse.
constexpr std::uint32_t kHelmNo = 11;
constexpr std::uint16_t kHelmView = 500;
constexpr std::uint32_t kUnknownNo = 12;
constexpr std::uint32_t kVeiledNo = 13;
// Une coiffe de costume haute qui tient aussi le milieu.
constexpr std::uint32_t kCostumeCrownNo = 14;
constexpr std::uint16_t kCostumeCrownView = 900;
// Une pièce que la liste ne connaît pas.
constexpr std::uint32_t kGoneNo = 99;

[[nodiscard]] ArmoryPiece Piece(std::uint32_t piece_no, std::uint32_t item_id,
                                std::uint32_t wearable_at, std::uint16_t view_id,
                                bool identified = true) {
  ArmoryPiece piece;
  piece.piece_no = piece_no;
  piece.wearable_here = true;
  piece.item.item_id = item_id;
  piece.item.amount = 1;
  piece.item.wearable_at = wearable_at;
  piece.item.view_id = view_id;
  piece.item.identified = identified;
  return piece;
}

[[nodiscard]] std::vector<ArmoryPiece> Pieces() {
  using namespace ro::sim;
  constexpr std::uint32_t kGlasses = 2201;
  constexpr std::uint32_t kPipe = 5066;
  constexpr std::uint32_t kMantle = 2502;
  constexpr std::uint32_t kArmor = 2301;
  constexpr std::uint32_t kCostumeHat = 19500;
  constexpr std::uint32_t kCostumeCape = 20500;
  constexpr std::uint32_t kAura = 19600;
  constexpr std::uint32_t kHelm = 5180;
  constexpr std::uint32_t kVeiled = 2230;
  constexpr std::uint32_t kCostumeCrown = 19700;
  return {
      Piece(kCapNo, kCap, kEquipHeadTop, kCapView),
      Piece(kGlassesNo, kGlasses, kEquipHeadMid, kGlassesView),
      Piece(kPipeNo, kPipe, kEquipHeadLow, kPipeView),
      Piece(kMantleNo, kMantle, kEquipGarment, kMantleView),
      Piece(kSwordNo, kSword, kEquipWeapon, 0),
      Piece(kGuardNo, kGuard, kEquipShield, 0),
      Piece(kArmorNo, kArmor, kEquipArmor, 0),
      Piece(kCostumeHatNo, kCostumeHat, kEquipCostumeHeadTop, kCostumeHatView),
      Piece(kCostumeCapeNo, kCostumeCape, kEquipCostumeGarment, kCostumeCapeView),
      Piece(kAuraNo, kAura, kEquipCostumeHeadMid, 0),
      Piece(kHelmNo, kHelm, kEquipHeadTop | kEquipHeadMid | kEquipHeadLow, kHelmView),
      Piece(kVeiledNo, kVeiled, kEquipHeadTop, kCapView, /*identified=*/false),
      Piece(kCostumeCrownNo, kCostumeCrown, kEquipCostumeHeadTop | kEquipCostumeHeadMid,
            kCostumeCrownView),
  };
}

[[nodiscard]] ArmorySetPlace General(std::uint8_t place, std::uint32_t piece_no) {
  return ArmorySetPlace{.layer = ArmorySetLayer::kGeneral, .place = place, .piece_no = piece_no};
}

[[nodiscard]] ArmorySetPlace Costume(std::uint8_t place, std::uint32_t piece_no) {
  return ArmorySetPlace{.layer = ArmorySetLayer::kCostume, .place = place, .piece_no = piece_no};
}

[[nodiscard]] ArmorySet SetOf(std::uint16_t set_no, std::vector<ArmorySetPlace> places) {
  ArmorySet set;
  set.set_no = set_no;
  set.name = "Set " + std::to_string(set_no);
  set.order = set_no;
  set.places = std::move(places);
  return set;
}

// Une armurerie tenue, avec ses pièces et ces sets.
[[nodiscard]] Armory Filled(std::vector<ArmorySet> sets) {
  Armory armory;
  const std::vector<ArmoryPiece> pieces = Pieces();
  const auto total = static_cast<std::uint16_t>(pieces.size());
  armory.BeginList(total, kMaxPieces, kMaxPieces, {});
  armory.ReceiveListChunk(pieces);
  armory.EndList(total);
  armory.ReceiveSetList(kMaxSets, std::move(sets));
  return armory;
}

[[nodiscard]] ActorLook Body() {
  ActorLook body;
  body.player = true;
  body.job = kKnightJob;
  body.sex = 1;
  body.hair = kHair;
  body.hair_palette = kHairPalette;
  body.body_palette = kBodyPalette;
  return body;
}

// UNE TOILE D'ESSAI : elle compte ses peintures et ses vivantes, et rend une
// image qui dit sa toile et l'apparence peinte.
struct CanvasCounts {
  int alive = 0;
  int made = 0;
  // Les toiles faites dorénavant s'animent sur ce tour : chaque `Animate`
  // rend une image neuve, et l'instant demandé se note.
  bool animate = false;
  std::uint32_t loop_ms = 1000000;
  std::vector<float> animated_ms;
};

class CountingCanvas final : public ArmoryMannequinCanvas {
 public:
  CountingCanvas(CanvasCounts& counts, int canvas_no)
      : counts_(counts), canvas_no_(canvas_no), animated_(counts.animate) {
    ++counts_.alive;
  }
  ~CountingCanvas() override { --counts_.alive; }
  CountingCanvas(const CountingCanvas&) = delete;
  CountingCanvas& operator=(const CountingCanvas&) = delete;
  CountingCanvas(CountingCanvas&&) = delete;
  CountingCanvas& operator=(CountingCanvas&&) = delete;

  [[nodiscard]] ro::ui::SkinImage Paint(const ActorLook& /*look*/) override {
    constexpr float kWidth = 96.0F;
    constexpr float kHeight = 128.0F;
    constexpr int kFramesPerCanvas = 100000;
    return ro::ui::SkinImage{
        .id = static_cast<ImTextureID>(canvas_no_ + kFramesPerCanvas * frames_),
        .width = kWidth,
        .height = kHeight};
  }
  [[nodiscard]] ro::ui::SkinImage Animate(float elapsed_ms) override {
    counts_.animated_ms.push_back(elapsed_ms);
    ++frames_;
    return Paint(ActorLook{});
  }
  [[nodiscard]] bool animated() const noexcept override { return animated_; }
  [[nodiscard]] std::uint32_t loop_ms() const noexcept override {
    return animated_ ? counts_.loop_ms : 0;
  }
  [[nodiscard]] ro::render::VignetteFraming framing() const noexcept override {
    return ro::render::VignetteFraming{.scale = 1.0F};
  }

 private:
  CanvasCounts& counts_;
  int canvas_no_ = 0;
  bool animated_ = false;
  int frames_ = 0;
};

[[nodiscard]] ArmoryMannequins Shelf(CanvasCounts& counts) {
  ArmoryMannequins mannequins;
  mannequins.SeeCanvasMaker([&counts]() -> std::unique_ptr<ArmoryMannequinCanvas> {
    ++counts.made;
    return std::make_unique<CountingCanvas>(counts, counts.made);
  });
  return mannequins;
}

}  // namespace

TEST_CASE("Mannequins : chaque pièce qui se voit habille le corps à sa place",
          "[app][armory][mannequin]") {
  const Armory armory = Filled({SetOf(
      1, {General(kTopPlace, kCapNo), General(kMidPlace, kGlassesNo), General(kLowPlace, kPipeNo),
          General(kGarmentPlace, kMantleNo), General(kWeaponPlace, kSwordNo),
          General(kShieldPlace, kGuardNo), General(kArmorPlace, kArmorNo)})});
  const ActorLook look = ArmoryMannequinLook(*armory.FindSet(1), armory, Body());
  CHECK(look.headgears[kTopRank] == kCapView);
  CHECK(look.headgears[kMidRank] == kGlassesView);
  CHECK(look.headgears[kLowRank] == kPipeView);
  CHECK(look.robe == kMantleView);
  // Les mains se disent par l'objet : la table des objets en donne le sprite.
  CHECK(look.weapon == kSword);
  CHECK(look.shield == kGuard);
  // Le corps reste celui du personnage connecté.
  CHECK(look.player);
  CHECK(look.job == kKnightJob);
  CHECK(look.sex == 1);
  CHECK(look.hair == kHair);
  CHECK(look.hair_palette == kHairPalette);
  CHECK(look.body_palette == kBodyPalette);
}

TEST_CASE("Mannequins : une place libre, une pièce disparue ou voilée laissent le corps nu",
          "[app][armory][mannequin]") {
  const Armory armory =
      Filled({SetOf(1, {}), SetOf(2, {General(kTopPlace, kGoneNo), General(kMidPlace, kGlassesNo)}),
              SetOf(3, {General(kTopPlace, kVeiledNo), General(kWeaponPlace, kUnknownNo)})});
  CHECK(SameArmoryMannequinLook(ArmoryMannequinLook(*armory.FindSet(1), armory, Body()), Body()));
  const ActorLook partial = ArmoryMannequinLook(*armory.FindSet(2), armory, Body());
  CHECK(partial.headgears[kTopRank] == 0);
  CHECK(partial.headgears[kMidRank] == kGlassesView);
  // Le serveur n'habille jamais une pièce non identifiée.
  CHECK(SameArmoryMannequinLook(ArmoryMannequinLook(*armory.FindSet(3), armory, Body()), Body()));
}

TEST_CASE("Mannequins : l'étage Costume passe par-dessus l'étage Général",
          "[app][armory][mannequin]") {
  const Armory armory =
      Filled({SetOf(1, {General(kTopPlace, kCapNo), General(kMidPlace, kGlassesNo),
                        General(kGarmentPlace, kMantleNo), Costume(kTopPlace, kCostumeHatNo),
                        Costume(kGarmentPlace, kCostumeCapeNo), Costume(kMidPlace, kAuraNo)}),
              SetOf(2, {General(kTopPlace, kCapNo), General(kMidPlace, kGlassesNo),
                        Costume(kTopPlace, kCostumeCrownNo)})});
  const ActorLook look = ArmoryMannequinLook(*armory.FindSet(1), armory, Body());
  CHECK(look.headgears[kTopRank] == kCostumeHatView);
  CHECK(look.robe == kCostumeCapeView);
  // Un costume sans apparence ne cache pas la pièce dessous.
  CHECK(look.headgears[kMidRank] == kGlassesView);

  // Une coiffe de costume qui tient deux étages vide celui du dessous.
  const ActorLook crowned = ArmoryMannequinLook(*armory.FindSet(2), armory, Body());
  CHECK(crowned.headgears[kTopRank] == kCostumeCrownView);
  CHECK(crowned.headgears[kMidRank] == 0);
}

TEST_CASE("Mannequins : une coiffe qui tient trois étages se dessine au plus haut",
          "[app][armory][mannequin]") {
  // Le serveur l'a rangée à sa première place, la coiffe basse.
  const Armory armory =
      Filled({SetOf(1, {General(kLowPlace, kHelmNo)}),
              SetOf(2, {General(kLowPlace, kHelmNo), General(kMidPlace, kGlassesNo)})});
  const ActorLook look = ArmoryMannequinLook(*armory.FindSet(1), armory, Body());
  CHECK(look.headgears[kTopRank] == kHelmView);
  CHECK(look.headgears[kMidRank] == 0);
  CHECK(look.headgears[kLowRank] == 0);
  // UN SET QUE LE JEU NE SAURAIT PAS PORTER montre ce que chaque place désigne :
  // les lunettes gardent le milieu, le casque se dessine en haut.
  const ActorLook mixed = ArmoryMannequinLook(*armory.FindSet(2), armory, Body());
  CHECK(mixed.headgears[kTopRank] == kHelmView);
  CHECK(mixed.headgears[kMidRank] == kGlassesView);
  CHECK(mixed.headgears[kLowRank] == 0);
}

TEST_CASE("Mannequins : la clé est l'apparence, et seul ce qui la change repeint",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  ArmoryMannequins mannequins = Shelf(counts);
  Armory armory = Filled({SetOf(1, {General(kTopPlace, kCapNo), General(kArmorPlace, kArmorNo)})});
  const std::vector<std::uint16_t> drawn = {1};
  ActorLook body = Body();
  mannequins.Refresh(armory, &body, drawn);
  REQUIRE(mannequins.paints() == 1);
  CHECK(mannequins.ImageOf(1).usable());
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 1);

  SECTION("ce qui ne la change pas") {
    // La coiffe sort : elle change d'endroit, pas d'apparence.
    ArmoryPiece moved = Pieces()[0];
    moved.where = ArmoryWhere::kOnMe;
    armory.ReceivePiece(moved);
    // Le set change de nom et de rang.
    ArmorySet renamed = *armory.FindSet(1);
    renamed.name = "Autre nom";
    renamed.order = 7;
    armory.ReceiveSet(renamed);
    // L'armure ne se voit pas.
    ArmoryPiece armor = Pieces()[6];
    armor.item.refine_level = 9;
    armory.ReceivePiece(armor);
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 1);
    CHECK(counts.made == 1);
  }
  SECTION("une pièce du set qui change d'apparence") {
    ArmoryPiece cap = Pieces()[0];
    cap.item.view_id = kGlassesView;
    armory.ReceivePiece(cap);
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 2);
    // La même toile se repeint : aucune texture neuve.
    CHECK(counts.made == 1);
  }
  SECTION("une pièce posée au set") {
    ArmorySet more = *armory.FindSet(1);
    more.places.push_back(General(kGarmentPlace, kMantleNo));
    armory.ReceiveSet(more);
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 2);
  }
  SECTION("le personnage change de coiffure, de couleurs ou de job") {
    body.hair = kHair + 1;
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 2);
    body.body_palette = kBodyPalette + 1;
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 3);
    body.job = kKnightJob + 1;
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() == 4);
  }
}

TEST_CASE("Mannequins : seuls les sets dessinés se peignent, un par image au plus",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  ArmoryMannequins mannequins = Shelf(counts);
  constexpr std::uint16_t kSets = 5;
  std::vector<ArmorySet> sets;
  for (std::uint16_t set_no = 1; set_no <= kSets; ++set_no) {
    sets.push_back(SetOf(set_no, {General(kTopPlace, kCapNo)}));
  }
  const Armory armory = Filled(std::move(sets));
  const ActorLook body = Body();
  STATIC_REQUIRE(ArmoryMannequins::kPaintsPerFrame == 1);

  // Rien de dessiné : rien ne se peint.
  mannequins.Refresh(armory, &body, {});
  CHECK(mannequins.paints() == 0);

  // Trois sets dessinés : un par image, dans l'ordre du dessin.
  const std::vector<std::uint16_t> drawn = {4, 2, 5};
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 1);
  CHECK(mannequins.ImageOf(4).usable());
  CHECK_FALSE(mannequins.ImageOf(2).usable());
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 2);
  CHECK(mannequins.ImageOf(2).usable());
  CHECK_FALSE(mannequins.ImageOf(5).usable());
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 3);
  CHECK(mannequins.ImageOf(5).usable());
  // Tout est à jour : plus rien ne se peint, et les sets jamais dessinés non
  // plus.
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 3);
  CHECK_FALSE(mannequins.ImageOf(1).usable());
  CHECK_FALSE(mannequins.ImageOf(3).usable());
  CHECK(mannequins.held() == 3);
  // Un numéro qui n'est pas un set ne coûte rien.
  const std::vector<std::uint16_t> stray = {77, 3};
  mannequins.Refresh(armory, &body, stray);
  CHECK(mannequins.paints() == 4);
  CHECK(mannequins.ImageOf(3).usable());
}

TEST_CASE("Mannequins : soixante sets s'ouvrent en soixante images, sans en geler une",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  ArmoryMannequins mannequins = Shelf(counts);
  std::vector<ArmorySet> sets;
  std::vector<std::uint16_t> drawn;
  for (std::uint16_t set_no = 1; set_no <= kMaxSets; ++set_no) {
    sets.push_back(SetOf(set_no, {General(kTopPlace, kCapNo)}));
    drawn.push_back(set_no);
  }
  const Armory armory = Filled(std::move(sets));
  const ActorLook body = Body();
  constexpr int kFramesForAll = kMaxSets / static_cast<int>(ArmoryMannequins::kPaintsPerFrame);
  for (int frame = 0; frame < kFramesForAll; ++frame) {
    const std::size_t before = mannequins.paints();
    mannequins.Refresh(armory, &body, drawn);
    CHECK(mannequins.paints() - before == ArmoryMannequins::kPaintsPerFrame);
  }
  CHECK(mannequins.held() == static_cast<std::size_t>(kMaxSets));
  CHECK(counts.alive == kMaxSets);
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == static_cast<std::size_t>(kMaxSets));
}

TEST_CASE("Mannequins : une toile se libère avec son set, et toutes à la fermeture",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  ArmoryMannequins mannequins = Shelf(counts);
  Armory armory = Filled({SetOf(1, {General(kTopPlace, kCapNo)}), SetOf(2, {})});
  const std::vector<std::uint16_t> drawn = {1, 2};
  const ActorLook body = Body();
  mannequins.Refresh(armory, &body, drawn);
  mannequins.Refresh(armory, &body, drawn);
  REQUIRE(counts.alive == 2);

  armory.ReceiveSetGone(1);
  mannequins.Refresh(armory, &body, drawn);
  CHECK(counts.alive == 1);
  CHECK(mannequins.held() == 1);
  CHECK_FALSE(mannequins.ImageOf(1).usable());
  CHECK(mannequins.ImageOf(2).usable());

  SECTION("la fenêtre se ferme") { mannequins.Release(); }
  SECTION("le personnage n'est plus là") {
    mannequins.Refresh(armory, &body, {});
    REQUIRE(counts.alive == 1);
    mannequins.Refresh(armory, nullptr, drawn);
  }
  CHECK(counts.alive == 0);
  CHECK(mannequins.held() == 0);
  CHECK_FALSE(mannequins.ImageOf(2).usable());
}

namespace {

// LES IMAGES DE L'ACTION DE MORT des ACT d'essai : le corps tombe, puis gît.
constexpr std::size_t kDeathFrames = 3;

// UN ACT dont chaque action tient une image, et `kDeathFrames` pour la mort ;
// son calque se dessine dans les animations `shown`, et reste vide
// (`frame_index` à -1) dans les autres, jusqu'à la mort comprise.
[[nodiscard]] ro::formats::ActAnimation ActShowing(std::initializer_list<std::size_t> shown) {
  ro::test_support::ActBuildOptions options;
  for (std::size_t animation = 0; animation <= ro::render::kAnimationDie; ++animation) {
    const bool drawn = std::ranges::find(shown, animation) != shown.end();
    const std::size_t frames = animation == ro::render::kAnimationDie ? kDeathFrames : 1;
    for (std::size_t direction = 0; direction < ro::render::kDirectionCount; ++direction) {
      ro::test_support::ActFrameSpec frame;
      frame.layers.push_back(ro::test_support::ActLayerSpec{.frame_index = drawn ? 0 : -1});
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

}  // namespace

TEST_CASE("Mannequins : un costume qui ne se montre qu'assis ou mort y met son mannequin",
          "[app][armory][mannequin]") {
  using ro::render::ActorPart;
  using ro::render::ActorPiece;
  using ro::render::kAnimationDie;
  using ro::render::kAnimationIdle;
  using ro::render::kAnimationReady;
  using ro::render::kAnimationSit;
  ro::test_support::SprBuildOptions square;
  square.indexed = {{2, 2, {1, 1, 1, 1}}};
  square.palette = {{0, 0, 0}, {255, 0, 0}};
  auto sprite = ro::formats::SprSprite::Parse(ro::test_support::BuildSpr(square));
  REQUIRE(sprite.has_value());
  const ro::formats::ActAnimation everywhere =
      ActShowing({kAnimationIdle, kAnimationSit, kAnimationReady, kAnimationDie});
  const ro::formats::ActAnimation seated_only = ActShowing({kAnimationSit});
  const ro::formats::ActAnimation dead_only = ActShowing({kAnimationDie});
  const ro::formats::ActAnimation seated_or_dead = ActShowing({kAnimationSit, kAnimationDie});
  const ro::formats::ActAnimation nowhere = ActShowing({});
  const auto outfit = [&sprite, &everywhere](const ro::formats::ActAnimation& worn,
                                             ActorPart part) {
    return ro::render::ActorOutfit(std::vector<ActorPiece>{
        {.sprite = &*sprite, .animation = &everywhere, .part = ActorPart::kBody},
        {.sprite = &*sprite, .animation = &everywhere, .part = ActorPart::kHead, .is_head = true},
        {.sprite = &*sprite, .animation = &worn, .part = part}});
  };
  ActorLook armed = Body();
  armed.weapon = 1;

  // LA TENTE : rien debout, ni au repos ni en garde ; tout assis, de face
  // comme de dos, sur l'image zéro du regard droit.
  const ro::render::ActorOutfit tent = outfit(seated_only, ActorPart::kHeadgearTop);
  for (const ActorLook& look : {Body(), armed}) {
    const ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(tent, look);
    CHECK(pose.animation == kAnimationSit);
    CHECK(pose.held_frame == std::optional<std::size_t>(0));
  }
  constexpr std::size_t kBackDirection = 3;
  const ro::render::ActorOutfit seat = outfit(seated_only, ActorPart::kGarment);
  CHECK(ArmoryMannequinPose(seat, Body(), kBackDirection).animation == kAnimationSit);

  // Une coiffe qui se montre debout, et une qui ne se montre nulle part,
  // laissent le mannequin debout.
  // LE GISANT : rien debout ni assis ; tout mort, sur l'image où le corps est à
  // terre. Montré assis comme mort, un costume s'assoit.
  const ro::render::ActorOutfit lying = outfit(dead_only, ActorPart::kHeadgearTop);
  for (const ActorLook& look : {Body(), armed}) {
    const ro::render::ActorVignette::Pose pose = ArmoryMannequinPose(lying, look);
    CHECK(pose.animation == kAnimationDie);
    CHECK(pose.held_frame == std::optional<std::size_t>(kDeathFrames - 1));
  }
  const ro::render::ActorOutfit both = outfit(seated_or_dead, ActorPart::kHeadgearTop);
  CHECK(ArmoryMannequinPose(both, Body()).animation == kAnimationSit);

  const ro::render::ActorOutfit cap = outfit(everywhere, ActorPart::kHeadgearTop);
  CHECK(ArmoryMannequinPose(cap, Body()).animation == kAnimationIdle);
  CHECK(ArmoryMannequinPose(cap, armed).animation == kAnimationReady);
  const ro::render::ActorOutfit blank = outfit(nowhere, ActorPart::kHeadgearTop);
  CHECK(ArmoryMannequinPose(blank, Body()).animation == kAnimationIdle);
}

TEST_CASE("Mannequins : en garde quand le set tient quelque chose, au repos sinon",
          "[app][armory][mannequin]") {
  const Armory armory =
      Filled({SetOf(1, {General(kTopPlace, kCapNo)}), SetOf(2, {General(kShieldPlace, kGuardNo)})});
  const ro::render::ActorVignette::Pose bare =
      ArmoryMannequinPose(ArmoryMannequinLook(*armory.FindSet(1), armory, Body()));
  // Le jeu ne montre l'arme et le bouclier qu'en garde.
  CHECK(bare.animation == ro::render::kAnimationIdle);
  const ro::render::ActorVignette::Pose guarded =
      ArmoryMannequinPose(ArmoryMannequinLook(*armory.FindSet(2), armory, Body()));
  CHECK(guarded.animation == ro::render::kAnimationReady);
  // De face, figé, à l'échelle un dans la boîte de la fenêtre.
  for (const ro::render::ActorVignette::Pose& pose : {bare, guarded}) {
    CHECK(pose.direction == 0);
    CHECK_FALSE(pose.animated);
    CHECK(pose.held_frame == std::optional<std::size_t>(0));
    CHECK(pose.box.width == static_cast<std::int32_t>(ro::ui::kArmoryMannequinWidthPixels));
    CHECK(pose.box.height == static_cast<std::int32_t>(ro::ui::kArmoryMannequinHeightPixels));
    CHECK(pose.box.scale == 1.0F);
    CHECK(pose.box.fit == ro::render::VignetteFit::kStanding);
  }
}

TEST_CASE("Mannequins : le tour des horloges propres est leur plus petit commun multiple",
          "[app][armory][mannequin]") {
  using ro::render::AlternateClock;
  // Un tic d'ACT vaut 24 ms : 4 tics sur 3 images, 288 ms ; 5 tics sur 2, 240.
  constexpr AlternateClock kHat{.cadence_units = 4, .multiple = 3};
  constexpr AlternateClock kCape{.cadence_units = 5, .multiple = 2};
  constexpr std::uint32_t kHatLoopMs = 288;
  constexpr std::uint32_t kBothLoopMs = 1440;
  CHECK(ArmoryMannequinLoopMs({}) == 0);
  CHECK(ArmoryMannequinLoopMs(std::vector{kHat}) == kHatLoopMs);
  CHECK(ArmoryMannequinLoopMs(std::vector{kHat, kCape}) == kBothLoopMs);
  // Une horloge sans tour ne compte pas.
  CHECK(ArmoryMannequinLoopMs(std::vector{kHat, AlternateClock{.multiple = 3}}) == kHatLoopMs);

  // AU-DELÀ DE LA BORNE, le plus grand multiple du plus long tour qui y tient.
  std::vector<AlternateClock> coprime;
  for (const std::int32_t cadence : {7, 11, 13, 17, 19, 23}) {
    coprime.push_back(AlternateClock{.cadence_units = cadence, .multiple = 1});
  }
  constexpr std::uint32_t kLongestCycleMs = 23 * 24;
  const std::uint32_t capped_ms = ArmoryMannequinLoopMs(coprime);
  CHECK(capped_ms <= moonclient::kLongestArmoryMannequinLoopMs);
  CHECK(capped_ms % kLongestCycleMs == 0);
  CHECK(capped_ms + kLongestCycleMs > moonclient::kLongestArmoryMannequinLoopMs);

  // Un tour plus long que la borne à lui seul ne bouge pas.
  constexpr std::int32_t kAberrantCadence = 1000000;
  CHECK(ArmoryMannequinLoopMs(std::vector{
            kHat, AlternateClock{.cadence_units = kAberrantCadence, .multiple = 1}}) == 0);
}

// LES EFFETS DE CHAPEAU des objets de `Pieces` : la casquette, le chapeau de
// costume, l'aura sans apparence, la cape de costume, et la coiffe voilée.
constexpr ro::sim::HatEffectId kCapEffect = 3;
constexpr ro::sim::HatEffectId kAuraEffect = 5;
constexpr ro::sim::HatEffectId kCapeEffect = 9;
constexpr ro::sim::HatEffectId kVeiledEffect = 7;

[[nodiscard]] ro::sim::HatEffectItems HatEffects() {
  constexpr std::uint32_t kCostumeHat = 19500;
  constexpr std::uint32_t kAura = 19600;
  constexpr std::uint32_t kCostumeCape = 20500;
  constexpr std::uint32_t kVeiled = 2230;
  ro::sim::HatEffectItems hats;
  hats.Tell(kCap, kCapEffect);
  hats.Tell(kCostumeHat, kAuraEffect);
  hats.Tell(kAura, kAuraEffect);
  hats.Tell(kCostumeCape, kCapeEffect);
  hats.Tell(kVeiled, kVeiledEffect);
  return hats;
}

[[nodiscard]] moonclient::ArmoryWornEffects WornOf(
    std::initializer_list<ro::sim::HatEffectId> effects) {
  moonclient::ArmoryWornEffects worn;
  for (const ro::sim::HatEffectId effect : effects) {
    worn.Add(effect);
  }
  return worn;
}

TEST_CASE("Mannequins : un set allume les effets de toutes ses pièces portées",
          "[app][armory][mannequin]") {
  // La casquette est couverte par le chapeau de costume : son effet s'allume
  // quand même. L'aura n'a aucune apparence. La coiffe voilée, non
  // identifiée, et la pièce disparue n'allument rien.
  const Armory armory =
      Filled({SetOf(1, {General(kTopPlace, kCapNo), Costume(kTopPlace, kCostumeHatNo),
                        Costume(kMidPlace, kAuraNo), Costume(kGarmentPlace, kCostumeCapeNo),
                        General(kMidPlace, kVeiledNo), General(kWeaponPlace, kGoneNo)})});
  const ro::sim::HatEffectItems hats = HatEffects();
  const ArmorySet& set = armory.sets().front();
  // Rangés, et l'effet que l'aura partage avec le chapeau une seule fois.
  CHECK(moonclient::ArmorySetEffects(set, armory, &hats) ==
        WornOf({kCapEffect, kAuraEffect, kCapeEffect}));
  CHECK(moonclient::ArmorySetEffects(set, armory, nullptr).empty());
}

TEST_CASE("Mannequins : l'effet d'un mannequin posé suit son cadrage, une fois peint",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  ArmoryMannequins mannequins = Shelf(counts);
  const Armory armory =
      Filled({SetOf(1, {Costume(kMidPlace, kAuraNo)}), SetOf(2, {General(kMidPlace, kGlassesNo)})});
  const ro::sim::HatEffectItems hats = HatEffects();
  const ActorLook body = Body();
  // La carte et la fiche du set 1, et la carte du set 2, sans effet.
  const std::vector<std::uint16_t> drawn = {1, 2, 1};
  moonclient::ArmorySetEffectsDrawn composed;

  // PAS ENCORE PEINT : le mannequin se réduit déjà, l'effet attend son cadrage.
  moonclient::ComposeArmorySetEffects(armory, mannequins, &hats, drawn, composed);
  CHECK(composed.with_effects == std::vector<std::uint16_t>{1});
  CHECK(composed.drawn.empty());

  mannequins.Refresh(armory, &body, drawn);
  REQUIRE(mannequins.ImageOf(1).usable());
  moonclient::ComposeArmorySetEffects(armory, mannequins, &hats, drawn, composed);
  CHECK(composed.with_effects == std::vector<std::uint16_t>{1});
  REQUIRE(composed.drawn.size() == 1);
  const moonclient::ArmoryLookEffects::Drawn& aura = composed.drawn.front();
  CHECK(aura.key == 1);
  CHECK(aura.pose.effects == WornOf({kAuraEffect}));
  CHECK(aura.pose.framing.usable());
  CHECK(aura.pose.direction == moonclient::kArmoryMannequinFacing);
  CHECK(aura.pose.margin_boxes == ro::ui::kArmoryLookEffectMarginBoxes);

  // Sans la table des effets, rien ne s'allume.
  moonclient::ComposeArmorySetEffects(armory, mannequins, nullptr, drawn, composed);
  CHECK(composed.with_effects.empty());
  CHECK(composed.drawn.empty());
}

TEST_CASE("Mannequins : les mannequins posés s'animent, décalés, à tour de rôle",
          "[app][armory][mannequin]") {
  CanvasCounts counts;
  counts.animate = true;
  ArmoryMannequins mannequins = Shelf(counts);
  constexpr std::size_t kBeyondCap = 2;
  constexpr std::size_t kSets = moonclient::kArmoryAnimatedRepaintsPerFrame + kBeyondCap;
  std::vector<ArmorySet> sets;
  std::vector<std::uint16_t> drawn;
  for (std::size_t rank = 1; rank <= kSets; ++rank) {
    sets.push_back(SetOf(static_cast<std::uint16_t>(rank), {}));
    drawn.push_back(static_cast<std::uint16_t>(rank));
  }
  const Armory armory = Filled(std::move(sets));
  const ActorLook body = Body();
  for (std::size_t frame = 0; frame < kSets; ++frame) {
    mannequins.Refresh(armory, &body, drawn);
  }
  REQUIRE(std::ranges::all_of(
      drawn, [&mannequins](std::uint16_t set_no) { return mannequins.ImageOf(set_no).usable(); }));

  // DEUX IMAGES : la limite à chacune, et chaque mannequin à son tour, sur
  // son horloge décalée selon son numéro de set.
  constexpr std::uint32_t kNowMs = 1000;
  std::vector<std::uint16_t> animated_sets;
  for (std::uint32_t step_ms = 0; step_ms < 2; ++step_ms) {
    counts.animated_ms.clear();
    mannequins.Refresh(armory, &body, drawn, kNowMs + step_ms);
    CHECK(mannequins.animated_last_frame() == moonclient::kArmoryAnimatedRepaintsPerFrame);
    for (const float elapsed_ms : counts.animated_ms) {
      const auto shift_ms = static_cast<std::uint32_t>(elapsed_ms) - kNowMs - step_ms;
      CHECK(shift_ms % moonclient::kArmoryAnimationPhaseMsPerRank == 0);
      animated_sets.push_back(
          static_cast<std::uint16_t>(shift_ms / moonclient::kArmoryAnimationPhaseMsPerRank));
    }
  }
  CHECK(std::ranges::all_of(drawn, [&animated_sets](std::uint16_t set_no) {
    return std::ranges::find(animated_sets, set_no) != animated_sets.end();
  }));

  // SEUL CE QUI SE VOIT S'ANIME.
  mannequins.Refresh(armory, &body, std::span(drawn.data(), 1), kNowMs);
  CHECK(mannequins.animated_last_frame() == 1);
}

TEST_CASE("Mannequins : sans toile, aucun set ne se repeint en boucle",
          "[app][armory][mannequin]") {
  ArmoryMannequins mannequins;
  const Armory armory = Filled({SetOf(1, {General(kTopPlace, kCapNo)})});
  const ActorLook body = Body();
  const std::vector<std::uint16_t> drawn = {1};
  mannequins.Refresh(armory, &body, drawn);
  mannequins.Refresh(armory, &body, drawn);
  CHECK(mannequins.paints() == 1);
  CHECK_FALSE(mannequins.ImageOf(1).usable());
}
