// LES SETS DE L'ARMURERIE, COMPOSÉS POUR LA FENÊTRE : le job pour lequel
// chacun est fait, jugé sur celui du personnage connecté.
//
// Ce qui se vérifie : un set fait pour le job du personnage, ou pour aucun, est
// dit du job, un set d'un autre job ne l'est pas, et sans job connu tous le
// sont ; changer de job recompose ; le job se lit à pied sous une monture, et
// un costume n'en dit aucun.

#include "items/armory_set_views.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/sim/armory.h"
#include "ro/ui/armory_window.h"

using moonclient::ArmoryCharacterJob;
using moonclient::ArmorySetViews;
using ro::sim::Armory;
using ro::sim::ArmorySet;

namespace {

constexpr std::uint16_t kKnightJob = 7;
// Le Knight monté sur son Peco, tel que le serveur le montre.
constexpr std::uint16_t kKnightOnPecoJob = 13;
constexpr std::uint16_t kWeddingJob = 22;
constexpr std::uint16_t kSniperJob = 4012;
constexpr std::uint16_t kMaxSets = 60;
constexpr std::uint16_t kMaxPieces = 1000;

constexpr std::uint16_t kKnightSet = 1;
constexpr std::uint16_t kSniperSet = 2;
constexpr std::uint16_t kNoJobSet = 3;

[[nodiscard]] ArmorySet SetFor(std::uint16_t set_no, std::uint16_t job) {
  ArmorySet set;
  set.set_no = set_no;
  set.name = "Set " + std::to_string(set_no);
  set.order = set_no;
  set.job = job;
  return set;
}

[[nodiscard]] Armory ThreeSets() {
  Armory armory;
  armory.BeginList(0, kMaxPieces, kMaxPieces, {});
  armory.EndList(0);
  std::vector<ArmorySet> sets;
  sets.push_back(SetFor(kKnightSet, kKnightJob));
  sets.push_back(SetFor(kSniperSet, kSniperJob));
  sets.push_back(SetFor(kNoJobSet, ro::sim::kArmoryNoJob));
  armory.ReceiveSetList(kMaxSets, std::move(sets));
  return armory;
}

[[nodiscard]] bool JobHere(const ArmorySetViews& views, std::uint16_t set_no) {
  const std::span<const ro::ui::ArmorySetView> sets = views.sets();
  const auto found = std::ranges::find(sets, set_no, &ro::ui::ArmorySetView::set_no);
  REQUIRE(found != sets.end());
  return found->job_here;
}

}  // namespace

TEST_CASE("Armurerie : un set est du job du personnage, ou d'aucun job", "[app][armory]") {
  const Armory armory = ThreeSets();
  ArmorySetViews views;
  REQUIRE(views.Refresh(armory, nullptr, {}, kKnightJob));
  REQUIRE(views.sets().size() == 3);
  CHECK(JobHere(views, kKnightSet));
  CHECK_FALSE(JobHere(views, kSniperSet));
  CHECK(JobHere(views, kNoJobSet));

  SECTION("un autre job recompose, et la révision le dit") {
    const std::uint32_t before = views.revision();
    REQUIRE(views.Refresh(armory, nullptr, {}, kSniperJob));
    CHECK(views.revision() != before);
    CHECK_FALSE(JobHere(views, kKnightSet));
    CHECK(JobHere(views, kSniperSet));
    CHECK(JobHere(views, kNoJobSet));
  }
  SECTION("sans job connu, tous en sont") {
    REQUIRE(views.Refresh(armory, nullptr, {}, std::nullopt));
    CHECK(JobHere(views, kKnightSet));
    CHECK(JobHere(views, kSniperSet));
  }
}

TEST_CASE("Armurerie : le job du personnage se lit à pied, et pas sous un costume",
          "[app][armory]") {
  CHECK(ArmoryCharacterJob(kKnightJob) == std::optional<std::uint16_t>(kKnightJob));
  CHECK(ArmoryCharacterJob(kKnightOnPecoJob) == std::optional<std::uint16_t>(kKnightJob));
  CHECK(ArmoryCharacterJob(kSniperJob) == std::optional<std::uint16_t>(kSniperJob));
  CHECK_FALSE(ArmoryCharacterJob(kWeddingJob).has_value());
}
