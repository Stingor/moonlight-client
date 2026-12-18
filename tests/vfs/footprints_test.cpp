// LA TRACE DE CHACUN DANS LA NEIGE : la table éditée l'emporte sur la table calculée,
// une ligne ne dit que ce qu'elle change, et une faute se refuse avec sa raison.

#include "ro/vfs/footprints.h"

#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

using ro::vfs::Footprint;
using ro::vfs::FootprintTable;
using ro::vfs::Gait;

namespace {

constexpr std::uint32_t kPoring = 1002;
constexpr std::uint32_t kSantaPoring = 1062;
constexpr std::uint32_t kLordKnightOnPeco = 4014;
constexpr std::uint32_t kHighWizard = 4010;
constexpr std::uint32_t kKafra = 112;
constexpr std::uint32_t kWalkingNpc = 658;

constexpr std::string_view kMonsters = R"(
version: 1
monsters:
  1002: {sprite: "poring", gait: hop, size: 80}
  1062: {sprite: "poring", gait: hop, size: 80}
)";
constexpr std::string_view kEdited = R"(
version: 1
players: {gait: feet, size: 100}
npcs: {size: 90}
jobs:
  4014: {size: 140}
  658: {gait: legs}
sprites:
  poring: {size: 110}
monsters:
  1062: {gait: none}
)";

}  // namespace

TEST_CASE("Pas dans la neige : la table éditée l'emporte, ligne à ligne", "[vfs][footprints]") {
  FootprintTable table;
  // Sans table, tout le monde marche sur deux pieds.
  CHECK(table.Of(kPoring, false) == Footprint());
  REQUIRE(table.ReadMonsters(kMonsters).has_value());
  CHECK(table.Of(kPoring, false) == Footprint{.gait = Gait::kHop, .size = 0.8F});
  REQUIRE(table.ReadEdited(kEdited).has_value());
  // Le sprite change la taille et garde l'allure ; le monstre change l'allure seule.
  CHECK(table.Of(kPoring, false) == Footprint{.gait = Gait::kHop, .size = 1.1F});
  CHECK(table.Of(kSantaPoring, false) == Footprint{.gait = Gait::kNone, .size = 1.1F});
  CHECK(table.Of(kHighWizard, true) == Footprint());
  CHECK(table.Of(kLordKnightOnPeco, true) == Footprint{.gait = Gait::kFeet, .size = 1.4F});
  CHECK(table.Of(kKafra, false) == Footprint{.gait = Gait::kFeet, .size = 0.9F});
  // Un PNJ nommé dans `jobs` change son allure et garde la taille des PNJ.
  CHECK(table.Of(kWalkingNpc, false) == Footprint{.gait = Gait::kLegs, .size = 0.9F});
}

TEST_CASE("Pas dans la neige : une faute se refuse et ne change rien", "[vfs][footprints]") {
  FootprintTable table;
  REQUIRE(table.ReadEdited(kEdited).has_value());
  for (const std::string_view wrong :
       {"version: 1\nplayers: {gait: galop}\n", "version: 1\nplayers: {size: 0}\n", "version: 2\n",
        "version: 1\nplayers: [1, 2\n"}) {
    CAPTURE(wrong);
    CHECK_FALSE(table.ReadEdited(wrong).has_value());
    CHECK(table.Of(kLordKnightOnPeco, true).size == 1.4F);
  }
}
