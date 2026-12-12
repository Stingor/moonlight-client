// LA COIFFE QUI GARDE SA HAUTEUR À PIED : sur un joueur en selle, à l'arrêt,
// en marche, assis ou mort, une coiffe que headgear_layers.yml marque
// `ignore_riding` se pose en hauteur sur l'ancre du corps À PIED de son métier,
// et non plus sur la tête. Son écart horizontal ne change pas, et toute autre
// action, toute autre coiffe, tout joueur à pied gardent la règle ordinaire.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/formats/act.h"
#include "ro/formats/spr.h"
#include "ro/render/actor_layers.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_catalog.h"
#include "ro/render/sprite_frame.h"
#include "ro/vfs/vfs.h"

#include "support/actor_client.h"
#include "support/grf_builder.h"
#include "support/sprite_builder.h"
#include "support/sprite_tables.h"
#include "support/temp_directory.h"

using ro::formats::ActAnimation;
using ro::formats::SprSprite;
using ro::render::ActorLook;
using ro::render::ActorPart;
using ro::render::ActorPiece;
using ro::render::ActorPieceFiles;
using ro::render::AttachTo;
using ro::render::ComposeActor;
using ro::render::ComposedActor;
using ro::render::FootBody;
using ro::render::kDirectionCount;
using ro::render::SpriteCatalog;
using ro::render::SpriteTableFile;
using ro::test_support::ActActionSpec;
using ro::test_support::ActAnchorSpec;
using ro::test_support::ActBuildOptions;
using ro::test_support::ActFrameSpec;
using ro::test_support::ActLayerSpec;
using ro::test_support::BuildAct;
using ro::test_support::SpriteTablesFrom;
using ro::test_support::TempDirectory;

namespace {

// Les rangs d'animation d'un joueur : attente, marche, assis, ramassage, garde,
// blessure, mort, attaque. Le .act d'essai en porte onze, l'attaque comprise.
constexpr std::size_t kIdle = 0;
constexpr std::size_t kWalk = 1;
constexpr std::size_t kSit = 2;
constexpr std::size_t kPickup = 3;
constexpr std::size_t kReady = 4;
constexpr std::size_t kHurt = 6;
constexpr std::size_t kDead = 8;
constexpr std::size_t kAttack = 10;
constexpr std::size_t kRanks = 11;

// Les ancres : le corps monté, la tête, la coiffe et le corps à pied.
constexpr ActAnchorSpec kMountedAnchor{.x = 0, .y = -10};
constexpr ActAnchorSpec kHeadAnchor{.x = 2, .y = 3};
constexpr ActAnchorSpec kHatAnchor{.x = 1, .y = 5};
constexpr ActAnchorSpec kFootAnchor{.x = 7, .y = -30};
// Un point d'attache que la tête ne porte pas.
constexpr std::int32_t kOtherAttribute = 1;

// L'écart de la coiffe au corps monté, dans les deux règles :
//   ordinaire : (tête − corps monté) + (coiffe − tête), soit l'ancre du corps
//               monté moins celle de la coiffe ;
//   à pied    : l'écart horizontal ordinaire, et en hauteur le corps À PIED
//               moins la coiffe.
const glm::vec2 kFollowsHead{kMountedAnchor.x - kHatAnchor.x, kMountedAnchor.y - kHatAnchor.y};
const glm::vec2 kKeepsFootHeight{kMountedAnchor.x - kHatAnchor.x, kFootAnchor.y - kHatAnchor.y};
// Sans ancre du corps à pied, la coiffe ne garde que son écart à la tête.
const glm::vec2 kLosesHeadLift{kMountedAnchor.x - kHatAnchor.x, kHeadAnchor.y - kHatAnchor.y};

SprSprite TinySprite() {
  ro::test_support::SprBuildOptions options;
  options.indexed = {{2, 2, {1, 1, 1, 1}}};
  options.palette = {{0, 0, 0}, {255, 0, 0}};
  auto sprite = SprSprite::Parse(ro::test_support::BuildSpr(options));
  REQUIRE(sprite.has_value());
  return std::move(*sprite);
}

// Une animation de `kRanks` rangs, `frames` images par action, toutes à la même
// ancre.
ActAnimation AnimationWithAnchor(ActAnchorSpec anchor, std::size_t frames = 1) {
  ActFrameSpec frame{.layers = {ActLayerSpec{.frame_index = 0}}};
  frame.anchors = {anchor};
  ActActionSpec action;
  action.frames.assign(frames, frame);
  ActBuildOptions options;
  options.actions.assign(kRanks * kDirectionCount, action);
  options.speeds.assign(kRanks * kDirectionCount, 4.0F);
  auto animation = ActAnimation::Parse(BuildAct(options));
  REQUIRE(animation.has_value());
  return std::move(*animation);
}

// Un cavalier : corps monté, tête, et une coiffe haute.
struct Rider {
  SprSprite sprite = TinySprite();
  ActAnimation body = AnimationWithAnchor(kMountedAnchor);
  ActAnimation head = AnimationWithAnchor(kHeadAnchor);
  ActAnimation hat = AnimationWithAnchor(kHatAnchor);
  ActAnimation foot = AnimationWithAnchor(kFootAnchor);

  [[nodiscard]] std::vector<ActorPiece> Attachments(bool ignores_riding) const {
    ActorPiece head_piece{.sprite = &sprite, .animation = &head, .part = ActorPart::kHead};
    head_piece.is_head = true;
    ActorPiece hat_piece{.sprite = &sprite, .animation = &hat, .part = ActorPart::kHeadgearTop};
    hat_piece.attach = AttachTo::kHead;
    hat_piece.ignores_riding = ignores_riding;
    return {head_piece, hat_piece};
  }
};

// L'écart du premier quad de `part` à celui du corps : toutes les pièces
// portent la même image au même endroit de leur calque.
glm::vec2 OffsetOf(const ComposedActor& composed, ActorPart part) {
  std::optional<glm::vec2> body;
  std::optional<glm::vec2> piece;
  for (std::size_t index = 0; index < composed.quads.size(); ++index) {
    const glm::vec2 corner = composed.quads[index].corners[0];
    if (composed.parts[index] == ActorPart::kBody && !body.has_value()) {
      body = corner;
    } else if (composed.parts[index] == part && !piece.has_value()) {
      piece = corner;
    }
  }
  REQUIRE(body.has_value());
  REQUIRE(piece.has_value());
  return *piece - *body;
}

glm::vec2 HatOffset(const Rider& rider, std::size_t rank, std::size_t direction, FootBody foot,
                    bool ignores_riding = true, std::size_t frame = 0) {
  const ActorPiece body{.sprite = &rider.sprite, .animation = &rider.body};
  const std::vector<ActorPiece> attachments = rider.Attachments(ignores_riding);
  const ComposedActor composed = ComposeActor(body, attachments, rank * kDirectionCount + direction,
                                              frame, false, {}, false, foot);
  return OffsetOf(composed, ActorPart::kHeadgearTop);
}

}  // namespace

TEST_CASE("Coiffe à pied : en selle, attente, marche, assise et mort la posent sur le corps à pied",
          "[render][riding_headgear]") {
  const Rider rider;
  const FootBody mounted{.mounted = true, .animation = &rider.foot};
  for (const std::size_t rank : {kIdle, kWalk, kSit, kDead}) {
    for (std::size_t direction = 0; direction < kDirectionCount; ++direction) {
      INFO("rang " << rank << ", direction " << direction);
      CHECK(HatOffset(rider, rank, direction, mounted) == kKeepsFootHeight);
    }
  }
}

TEST_CASE("Coiffe à pied : toute autre action suit la tête", "[render][riding_headgear]") {
  const Rider rider;
  const FootBody mounted{.mounted = true, .animation = &rider.foot};
  for (const std::size_t rank : {kPickup, kReady, kHurt, kAttack}) {
    INFO("rang " << rank);
    CHECK(HatOffset(rider, rank, 0, mounted) == kFollowsHead);
  }
}

TEST_CASE("Coiffe à pied : une coiffe non marquée, ou un joueur à pied, suivent la tête",
          "[render][riding_headgear]") {
  const Rider rider;
  const FootBody mounted{.mounted = true, .animation = &rider.foot};
  CHECK(HatOffset(rider, kIdle, 0, mounted, false) == kFollowsHead);
  CHECK(HatOffset(rider, kIdle, 0, FootBody{}) == kFollowsHead);
  // Le corps à pied ne compte que pour qui est en selle.
  CHECK(HatOffset(rider, kIdle, 0, FootBody{.mounted = false, .animation = &rider.foot}) ==
        kFollowsHead);
}

TEST_CASE("Coiffe à pied : sans ancre du corps à pied, l'écart tête-corps tombe",
          "[render][riding_headgear]") {
  const Rider rider;
  // Le .act à pied manque.
  CHECK(HatOffset(rider, kIdle, 0, FootBody{.mounted = true}) == kLosesHeadLift);
  // Son ancre n'est pas le point d'attache de la tête.
  const ActAnimation stranger = AnimationWithAnchor(
      ActAnchorSpec{.x = kFootAnchor.x, .y = kFootAnchor.y, .attribute = kOtherAttribute});
  CHECK(HatOffset(rider, kIdle, 0, FootBody{.mounted = true, .animation = &stranger}) ==
        kLosesHeadLift);
}

TEST_CASE("Coiffe à pied : une image que le corps à pied n'a pas retombe sur la première",
          "[render][riding_headgear]") {
  Rider rider;
  constexpr std::size_t kFrames = 2;
  rider.body = AnimationWithAnchor(kMountedAnchor, kFrames);
  rider.head = AnimationWithAnchor(kHeadAnchor, kFrames);
  rider.hat = AnimationWithAnchor(kHatAnchor, kFrames);
  const FootBody mounted{.mounted = true, .animation = &rider.foot};
  CHECK(HatOffset(rider, kWalk, 0, mounted, true, kFrames - 1) == kKeepsFootHeight);
}

namespace {

constexpr std::uint16_t kGoggles = 1;
constexpr std::uint16_t kRibbon = 2;
constexpr std::uint16_t kAngelicLong = 2328;
constexpr std::uint8_t kMale = 1;
constexpr std::uint32_t kNovice = 0;
constexpr std::uint32_t kKnight = 7;
constexpr std::uint32_t kPecoKnight = 13;
constexpr std::uint32_t kGenetic = 4071;
constexpr std::uint32_t kGeneticTrans = 4078;
constexpr std::uint32_t kStarGladiator = 4047;
constexpr std::uint32_t kStarGladiatorUnion = 4048;
constexpr std::uint32_t kWedding = 22;
constexpr std::uint32_t kPoring = 1002;

constexpr std::string_view kHeadgears =
    "version: 1\nheadgears:\n"
    "  1: {symbol: \"ACCESSORY_GOGGLES\", sprite: \"_고글\"}\n"
    "  2: {symbol: \"ACCESSORY_RIBBON\", sprite: \"_리본\"}\n"
    "  2328: {symbol: \"ACCESSORY_C_Angelic_Long_BD\", sprite: \"_C_Angelic_Long_BD\"}\n";
constexpr std::string_view kLayers =
    "version: 1\nheadgears:\n  1: {ignore_riding: true}\n  2328: {ignore_riding: true}\n";

SpriteCatalog Catalog() {
  return SpriteCatalog{SpriteTablesFrom(
      {{SpriteTableFile::kHeadgears, kHeadgears}, {SpriteTableFile::kHeadgearLayers, kLayers}})};
}

ActorLook Player(std::uint32_t job, bool cash_mount = false) {
  ActorLook look;
  look.player = true;
  look.job = job;
  look.sex = kMale;
  look.cash_mount = cash_mount;
  return look;
}

std::optional<std::uint32_t> FootJob(const ActorLook& look) {
  const std::optional<ActorLook> on_foot = ro::render::RidingFootLook(look);
  if (!on_foot.has_value()) {
    return std::nullopt;
  }
  CHECK_FALSE(on_foot->cash_mount);
  return on_foot->job;
}

}  // namespace

TEST_CASE("Coiffe à pied : le drapeau vient de headgear_layers.yml", "[render][riding_headgear]") {
  const SpriteCatalog catalog = Catalog();
  CHECK(ro::render::IgnoresRiding(catalog.tables, kGoggles));
  CHECK_FALSE(ro::render::IgnoresRiding(catalog.tables, kRibbon));

  ActorLook look = Player(kPecoKnight);
  look.headgears = {kRibbon, 0, kGoggles};
  std::vector<bool> flags;
  for (const ActorPieceFiles& files : ro::render::ActorFiles(catalog, look)) {
    if (files.part == ActorPart::kHeadgearLow || files.part == ActorPart::kHeadgearTop) {
      flags.push_back(files.ignores_riding);
    }
  }
  CHECK(flags == std::vector<bool>{false, true});

  // La cape-coiffe le lit sous son numéro de cape.
  look.robe = kAngelicLong;
  const std::optional<ActorPieceFiles> helm = ro::render::GarmentFiles(catalog, look);
  REQUIRE(helm.has_value());
  CHECK(helm->ignores_riding);
}

TEST_CASE("Coiffe à pied : l'apparence à pied d'un joueur en selle", "[render][riding_headgear]") {
  // Le chevalier sur son Peco descend au chevalier.
  CHECK(FootJob(Player(kPecoKnight)) == kKnight);
  // La monture du shop met en selle ; le Genetic transcendé sur la sienne
  // retombe sur le Genetic, comme la monture le dit.
  CHECK(FootJob(Player(kNovice, true)) == kNovice);
  CHECK(FootJob(Player(kGeneticTrans, true)) == kGenetic);
  // La lévitation de l'union n'est pas une monture, mais sous celle du shop
  // le corps à pied est celui de la Star Gladiator, sans lévitation.
  CHECK(FootJob(Player(kStarGladiatorUnion, true)) == kStarGladiator);
  CHECK_FALSE(FootJob(Player(kStarGladiatorUnion)).has_value());
  // Un costume sur la monture du shop reste lui-même, mais en selle.
  CHECK(FootJob(Player(kWedding, true)) == kWedding);
  // À pied, ou pour qui n'est pas joueur, il n'y a rien à reprendre.
  CHECK_FALSE(FootJob(Player(kKnight)).has_value());
  CHECK_FALSE(FootJob(Player(kWedding)).has_value());
  ActorLook creature = Player(kPoring, true);
  creature.player = false;
  CHECK_FALSE(FootJob(creature).has_value());
}

namespace {

using ro::test_support::Entry;

// Un client où le novice monté sur sa monture du shop, le novice à pied, la
// tête et les lunettes portent chacun l'ancre de son rôle.
void MakeRidingClient(const TempDirectory& client, bool goggles_ignore_riding) {
  ro::test_support::MakeClient(client);
  client.WriteText("data/yaml_files/headgear_layers.yml",
                   goggles_ignore_riding ? "version: 1\nheadgears:\n  1: {ignore_riding: true}\n"
                                         : "version: 1\nheadgears:\n  1: {priority: 200}\n");
  const std::array<std::pair<std::string_view, ActAnchorSpec>, 4> pieces = {{
      {"data\\sprite\\인간족\\몸통\\남\\노비스포링_남", kMountedAnchor},
      {"data\\sprite\\인간족\\몸통\\남\\초보자_남", kFootAnchor},
      {"data\\sprite\\인간족\\머리통\\남\\2_남", kHeadAnchor},
      {"data\\sprite\\악세사리\\남\\남_고글", kHatAnchor},
  }};
  std::vector<ro::test_support::GrfFileSpec> files;
  for (const auto& [base, anchor] : pieces) {
    files.push_back(Entry(std::string(base) + ".spr", ro::test_support::SpriteBytes()));
    ActFrameSpec frame{.layers = {ActLayerSpec{.frame_index = 0}}};
    frame.anchors = {anchor};
    ActActionSpec action;
    action.frames = {frame};
    ActBuildOptions options;
    options.actions.assign(kRanks * kDirectionCount, action);
    options.speeds.assign(kRanks * kDirectionCount, ro::test_support::kFrameSpeed);
    files.push_back(Entry(std::string(base) + ".act", BuildAct(options)));
  }
  client.WriteFile("sprites.grf", ro::test_support::BuildGrf(files));
}

glm::vec2 WornGogglesOffset(bool goggles_ignore_riding, bool cash_mount, std::size_t rank) {
  TempDirectory client;
  MakeRidingClient(client, goggles_ignore_riding);
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"sprites.grf"}});
  REQUIRE(vfs.has_value());
  auto catalog = ro::render::LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  ro::render::ActorWardrobe wardrobe(*vfs, std::move(*catalog));
  ActorLook look = ro::test_support::Novice();
  look.cash_mount = cash_mount;
  look.headgears = {0, 0, kGoggles};
  ro::render::ActorOutfit* outfit = wardrobe.OutfitFor(look);
  REQUIRE(outfit != nullptr);
  CHECK(wardrobe.missing().empty());
  return OffsetOf(outfit->Composed(rank, 0, 0.0F), ActorPart::kHeadgearTop);
}

}  // namespace

TEST_CASE("Garde-robe : en selle, la coiffe marquée se pose sur le corps à pied",
          "[render][riding_headgear]") {
  CHECK(WornGogglesOffset(true, true, kIdle) == kKeepsFootHeight);
  CHECK(WornGogglesOffset(true, true, kAttack) == kFollowsHead);
  CHECK(WornGogglesOffset(false, true, kIdle) == kFollowsHead);
}

TEST_CASE("Garde-robe : à pied, la coiffe marquée suit la tête", "[render][riding_headgear]") {
  // Le corps à pied du client d'essai porte l'ancre « à pied » : sur lui, la
  // coiffe suit la tête par la règle ordinaire.
  const glm::vec2 on_foot{kFootAnchor.x - kHatAnchor.x, kFootAnchor.y - kHatAnchor.y};
  CHECK(WornGogglesOffset(true, false, kIdle) == on_foot);
}
