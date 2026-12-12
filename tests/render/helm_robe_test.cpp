// LA CAPE-COIFFE : un costume équipé dans l'emplacement de la cape dont
// l'apparence est celle d'une coiffe. Il se dessine en coiffe — le sprite de
// l'accessoire, ancré à la tête —, sans passer derrière le corps et sans les
// exclusions de la cape.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/actor_layers.h"
#include "ro/render/actor_sprite.h"
#include "ro/render/actor_wardrobe.h"
#include "ro/render/sprite_catalog.h"
#include "ro/vfs/vfs.h"

#include "support/actor_client.h"
#include "support/sprite_tables.h"
#include "support/temp_directory.h"

using ro::render::ActorLook;
using ro::render::ActorOutfit;
using ro::render::ActorPart;
using ro::render::ActorPiece;
using ro::render::ActorPieceFiles;
using ro::render::ActorWardrobe;
using ro::render::AttachTo;
using ro::render::GarmentFiles;
using ro::render::GarmentPlacementFor;
using ro::render::IsHelmRobe;
using ro::render::kAnimationIdle;
using ro::render::SpriteCatalog;
using ro::render::SpriteTableFile;
using ro::test_support::SpriteTablesFrom;
using ro::test_support::TempDirectory;

namespace {

constexpr std::uint16_t kWings = 1;
constexpr std::uint16_t kAngelicLong = 2328;
constexpr std::uint16_t kUnknown = 9999;
constexpr std::uint8_t kFemale = 0;
constexpr std::uint8_t kMale = 1;
constexpr std::uint32_t kNovice = 0;
constexpr std::uint32_t kMadogear = 4086;
constexpr std::uint32_t kSummoner = 4218;

// La coiffe 1 et la cape 1 portent le même numéro : la table des capes l'emporte.
constexpr std::string_view kHeadgears =
    "version: 1\nheadgears:\n"
    "  1: {symbol: \"ACCESSORY_GOGGLES\", sprite: \"_고글\"}\n"
    "  2328: {symbol: \"ACCESSORY_C_Angelic_Long_BD\", sprite: \"_C_Angelic_Long_BD\"}\n";
constexpr std::string_view kGarments =
    "version: 1\ngarments:\n  1: {symbol: \"ROBE_WINGS\", sprite: \"ailes\"}\n";
// La table de couches met la cape du novice derrière lui, de face, à l'arrêt.
constexpr std::string_view kLayers = "version: 1\nbig_male:\n  0: {0: [0]}\n";

SpriteCatalog Catalog() {
  return SpriteCatalog{SpriteTablesFrom({{SpriteTableFile::kHeadgears, kHeadgears},
                                         {SpriteTableFile::kGarments, kGarments},
                                         {SpriteTableFile::kLayers, kLayers}})};
}

ActorLook Caped(std::uint32_t job, std::uint8_t sex, std::uint16_t robe) {
  ActorLook look;
  look.player = true;
  look.job = job;
  look.sex = sex;
  look.robe = robe;
  return look;
}

}  // namespace

TEST_CASE("Cape-coiffe : une apparence que seule la table des coiffes nomme", "[helm_robe]") {
  const SpriteCatalog catalog = Catalog();
  CHECK(IsHelmRobe(catalog, kAngelicLong));
  CHECK_FALSE(IsHelmRobe(catalog, kWings));
  CHECK_FALSE(IsHelmRobe(catalog, kUnknown));
  CHECK_FALSE(IsHelmRobe(catalog, 0));
}

TEST_CASE("Cape-coiffe : le sprite de la coiffe, ancré à la tête", "[helm_robe]") {
  const SpriteCatalog catalog = Catalog();
  const std::optional<ActorPieceFiles> helm =
      GarmentFiles(catalog, Caped(kNovice, kMale, kAngelicLong));
  REQUIRE(helm.has_value());
  CHECK(helm->part == ActorPart::kGarment);
  CHECK(helm->head_anchored);
  CHECK(helm->optional);
  CHECK(helm->animation_path.empty());
  CHECK(helm->candidates ==
        std::vector<std::string>{"data\\sprite\\악세사리\\남\\남_C_Angelic_Long_BD"});
  // Un Doram essaie d'abord la variante de sa race, comme pour une coiffe.
  const std::optional<ActorPieceFiles> doram =
      GarmentFiles(catalog, Caped(kSummoner, kMale, kAngelicLong));
  REQUIRE(doram.has_value());
  CHECK(doram->candidates.size() == 2);
  CHECK(doram->candidates.back() == "data\\sprite\\악세사리\\남\\남_C_Angelic_Long_BD");
  // La mécanicienne en Madogear, qui ne porte pas de cape, porte celle-ci.
  CHECK(GarmentFiles(catalog, Caped(kMadogear, kFemale, kAngelicLong)).has_value());
  CHECK_FALSE(GarmentFiles(catalog, Caped(kMadogear, kFemale, kWings)).has_value());
  // Une cape ordinaire reste ancrée au corps.
  const std::optional<ActorPieceFiles> wings = GarmentFiles(catalog, Caped(kNovice, kMale, kWings));
  REQUIRE(wings.has_value());
  CHECK_FALSE(wings->head_anchored);
}

TEST_CASE("Cape-coiffe : elle ne passe jamais derrière le corps", "[helm_robe]") {
  const SpriteCatalog catalog = Catalog();
  CHECK(GarmentPlacementFor(catalog, Caped(kNovice, kMale, kAngelicLong)).behind_frames.empty());
  CHECK_FALSE(GarmentPlacementFor(catalog, Caped(kNovice, kMale, kWings)).behind_frames.empty());
}

TEST_CASE("Garde-robe : la cape-coiffe s'habille ancrée à la tête, devant", "[helm_robe]") {
  // Le client partagé, dont les lunettes servent aussi de cape-coiffe sous le
  // numéro 3, que la table des capes ne nomme pas.
  constexpr std::uint16_t kGogglesAsRobe = 3;
  TempDirectory client;
  ro::test_support::MakeClient(client);
  client.WriteText("data/yaml_files/headgear_sprites.yml",
                   "version: 1\nheadgears:\n  1: {symbol: \"GOGGLES\", sprite: \"_고글\"}\n"
                   "  3: {symbol: \"GOGGLES_ROBE\", sprite: \"_고글\"}\n");
  auto vfs = ro::vfs::Vfs::Mount({.root = client.path(), .archives = {"sprites.grf"}});
  REQUIRE(vfs.has_value());
  auto catalog = ro::render::LoadSpriteCatalog(*vfs);
  REQUIRE(catalog.has_value());
  ActorWardrobe wardrobe(*vfs, std::move(*catalog));

  ActorLook look = ro::test_support::Novice();
  look.robe = kGogglesAsRobe;
  ActorOutfit* outfit = wardrobe.OutfitFor(look);
  REQUIRE(outfit != nullptr);
  REQUIRE(outfit->pieces().size() == 3);
  const ActorPiece& helm = outfit->pieces()[2];
  CHECK(helm.part == ActorPart::kGarment);
  CHECK(helm.attach == AttachTo::kHead);
  CHECK(wardrobe.missing().empty());
  // De face à l'arrêt, où la table met la cape du novice derrière lui, la
  // cape-coiffe se dessine la dernière.
  const ro::render::ComposedActor& front = outfit->Composed(kAnimationIdle, 0, 0.0F);
  REQUIRE_FALSE(front.sources.empty());
  CHECK(front.sources.back().sprite == helm.sprite);
}
