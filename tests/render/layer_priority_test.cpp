// LA PRIORITÉ DE DESSIN que le catalogue donne aux coiffes et aux capes, d'après
// headgear_layers.yml : direction, puis apparence, puis emplacement.

#include <cstdint>
#include <optional>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/actor_layers.h"
#include "ro/render/sprite_catalog.h"

#include "support/sprite_tables.h"

using ro::render::ActorLook;
using ro::render::ActorPart;
using ro::render::GarmentFiles;
using ro::render::GarmentLayerPriority;
using ro::render::HeadgearLayerPriority;
using ro::render::IsHelmRobe;
using ro::render::kTopLayerGarmentPriority;
using ro::render::kUndrawnPriority;
using ro::render::LayerPriority;
using ro::render::SpriteCatalog;
using ro::render::SpriteTableFile;
using ro::test_support::SpriteTablesFrom;

namespace {

constexpr std::uint16_t kWings = 1;
constexpr std::uint16_t kBag = 2;
constexpr std::uint16_t kTurned = 2518;
constexpr std::uint16_t kAngelicLong = 2328;
constexpr std::uint16_t kCandyPouch = 2579;
constexpr std::uint16_t kUnlisted = 5;

constexpr std::string_view kHeadgears =
    "version: 1\nheadgears:\n"
    "  5: {symbol: \"ACCESSORY_UNLISTED\", sprite: \"_rien\"}\n"
    "  2328: {symbol: \"ACCESSORY_C_Angelic_Long_BD\", sprite: \"_C_Angelic_Long_BD\"}\n"
    "  2518: {symbol: \"ACCESSORY_C_Consecrate_Aureola_M\", sprite: \"_C_Aureola\"}\n";
// La pochette porte le numéro d'une cape que la table des capes nomme : seul
// son drapeau en fait une cape-coiffe.
constexpr std::string_view kGarments =
    "version: 1\ngarments:\n"
    "  1: {symbol: \"ROBE_WINGS\", sprite: \"ailes\"}\n"
    "  2: {symbol: \"ROBE_BAG\", sprite: \"sac\"}\n"
    "  2579: {symbol: \"ROBE_POUCH\", sprite: \"pochette\"}\n";
constexpr std::string_view kLayers =
    "version: 1\n"
    "slots:\n  3: {priority: 110}\n"
    "headgears:\n"
    "  2328: {priority: 143}\n"
    "  2518: {priority: 304, 0: -100, 1: -100, 7: -100}\n"
    "  2579: {helm_robe: true}\n"
    "garments:\n  2: {top_layer: true}\n";

SpriteCatalog Catalog() {
  return SpriteCatalog{SpriteTablesFrom({{SpriteTableFile::kHeadgears, kHeadgears},
                                         {SpriteTableFile::kGarments, kGarments},
                                         {SpriteTableFile::kHeadgearLayers, kLayers}})};
}

}  // namespace

TEST_CASE("Priorité : la direction, puis l'apparence, puis l'emplacement", "[layer_priority]") {
  const SpriteCatalog catalog = Catalog();
  const LayerPriority turned =
      HeadgearLayerPriority(catalog.tables, ActorPart::kHeadgearLow, kTurned);
  for (const std::size_t direction : {0U, 1U, 7U}) {
    CHECK(turned.For(direction) == -100);
  }
  for (const std::size_t direction : {2U, 3U, 4U, 5U, 6U}) {
    CHECK(turned.For(direction) == 304);
  }
  // Une apparence que la table ne range pas prend son emplacement : le défaut
  // du client, ou celui que le fichier redit.
  CHECK(HeadgearLayerPriority(catalog.tables, ActorPart::kHeadgearLow, kUnlisted) ==
        LayerPriority::Uniform(300));
  CHECK(HeadgearLayerPriority(catalog.tables, ActorPart::kHeadgearMiddle, kUnlisted) ==
        LayerPriority::Uniform(110));
  CHECK(HeadgearLayerPriority(catalog.tables, ActorPart::kHeadgearTop, kUnlisted) ==
        LayerPriority::Uniform(200));
  // Une partie qui n'est pas un emplacement de coiffe ne se dessine pas.
  CHECK(HeadgearLayerPriority(catalog.tables, ActorPart::kWeapon, kUnlisted) ==
        LayerPriority::Uniform(kUndrawnPriority));
}

TEST_CASE("Priorité : la cape-coiffe, la cape du dessus, la cape ordinaire", "[layer_priority]") {
  const SpriteCatalog catalog = Catalog();
  // Une cape-coiffe rangée par la table, puis une qu'elle ne range pas.
  CHECK(GarmentLayerPriority(catalog, kAngelicLong) == LayerPriority::Uniform(143));
  CHECK(GarmentLayerPriority(catalog, kCandyPouch) == LayerPriority::Uniform(400));
  // Le drapeau l'emporte sur la table des capes.
  CHECK(IsHelmRobe(catalog, kCandyPouch));
  CHECK(GarmentLayerPriority(catalog, kBag) == LayerPriority::Uniform(kTopLayerGarmentPriority));
  CHECK_FALSE(GarmentLayerPriority(catalog, kWings).has_value());

  // La pièce que le catalogue rend porte cette priorité.
  ActorLook look;
  look.player = true;
  look.robe = kBag;
  const auto bag = GarmentFiles(catalog, look);
  REQUIRE(bag.has_value());
  CHECK(bag->layer_priority == LayerPriority::Uniform(kTopLayerGarmentPriority));
  look.robe = kAngelicLong;
  const auto helm = GarmentFiles(catalog, look);
  REQUIRE(helm.has_value());
  CHECK(helm->layer_priority == LayerPriority::Uniform(143));
}
