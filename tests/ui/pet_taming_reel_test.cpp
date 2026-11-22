// LA BOBINE DE LA MACHINE À SOUS : un pas par image présentée, le levier, la
// réponse, et la fermeture deux secondes après l'arrêt.

#include "ro/ui/pet_taming_reel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using ro::ui::kTamingFailureFrame;
using ro::ui::kTamingIdleAction;
using ro::ui::kTamingLingerMs;
using ro::ui::kTamingPulledAction;
using ro::ui::kTamingSuccessFrame;
using ro::ui::PetTamingReel;
using ro::ui::TamingReelShown;

namespace {

// Huit images par action, comme la machine de l'installation.
constexpr std::array<std::size_t, 2> kEightFrames = {8, 8};
constexpr std::uint32_t kTarget = 110012345;
constexpr std::uint32_t kStepMs = 16;
// Assez de pas pour que n'importe quel arrêt soit atteint.
constexpr int kManySteps = 400;

// Les images des `count` pas suivants.
std::vector<std::size_t> Frames(PetTamingReel& reel, int count, std::uint32_t& now_ms) {
  std::vector<std::size_t> frames;
  for (int step = 0; step < count; ++step) {
    const std::optional<TamingReelShown> shown = reel.Step(now_ms, kEightFrames);
    if (!shown.has_value()) {
      break;
    }
    frames.push_back(shown->frame);
    now_ms += kStepMs;
  }
  return frames;
}

}  // namespace

TEST_CASE("PetTamingReel : la bobine tourne d'une image par pas, et repasse par la première",
          "[petreel]") {
  PetTamingReel reel;
  reel.Open(kTarget);
  REQUIRE(reel.open());
  CHECK(reel.target_id() == kTarget);
  std::uint32_t now_ms = 0;
  const TamingReelShown first = *reel.Step(now_ms, kEightFrames);
  CHECK(first.action == kTamingIdleAction);
  // Le pas au-delà de la dernière image montre la première, puis le tour repart.
  CHECK(Frames(reel, 10, now_ms) == std::vector<std::size_t>{1, 2, 3, 4, 5, 6, 7, 0, 0, 1});
}

TEST_CASE("PetTamingReel : sans levier, la machine reste ouverte", "[petreel]") {
  PetTamingReel reel;
  reel.Open(kTarget);
  CHECK(reel.Step(0, kEightFrames).has_value());
  CHECK(reel.Step(kTamingLingerMs * 100, kEightFrames).has_value());
  CHECK(reel.open());
}

TEST_CASE("PetTamingReel : le levier ne se tire qu'une fois par ouverture", "[petreel]") {
  PetTamingReel reel;
  CHECK_FALSE(reel.Pull());
  reel.Open(kTarget);
  CHECK(reel.Pull());
  CHECK_FALSE(reel.Pull());
  // Rouverte sur une machine encore ouverte, elle garde son levier tiré.
  reel.Open(kTarget + 1);
  CHECK(reel.target_id() == kTarget + 1);
  CHECK_FALSE(reel.Pull());
  // Fermée puis rouverte, elle repart de zéro.
  reel.Close();
  reel.Open(kTarget);
  CHECK(reel.Pull());
}

TEST_CASE("PetTamingReel : la réponse arrête la bobine sur son issue, au pas de sept",
          "[petreel]") {
  PetTamingReel reel;
  reel.Open(kTarget);
  REQUIRE(reel.Pull());
  std::uint32_t now_ms = 0;
  // Le levier tiré montre la bobine seule.
  CHECK(reel.Step(now_ms, kEightFrames)->action == kTamingPulledAction);
  now_ms += kStepMs;
  reel.Settle(/*caught=*/false);
  const std::vector<std::size_t> frames = Frames(reel, kManySteps, now_ms);
  REQUIRE_FALSE(frames.empty());
  // Chaque image dure sept pas, compté depuis le premier, jusqu'à l'échec, où la
  // bobine se fige.
  CHECK(frames.front() == 0);
  CHECK(frames[5] == 0);
  CHECK(frames[6] == 1);
  CHECK(frames.back() == kTamingFailureFrame);
  CHECK_FALSE(reel.open());
}

TEST_CASE("PetTamingReel : la machine se ferme deux secondes après l'arrêt", "[petreel]") {
  PetTamingReel reel;
  reel.Open(kTarget);
  REQUIRE(reel.Pull());
  reel.Settle(/*caught=*/true);
  std::uint32_t now_ms = 0;
  // Sept pas par image depuis la première : l'arrêt sur la réussite tombe au
  // pas 49.
  std::optional<std::uint32_t> stopped_ms;
  for (int step = 0; step < kManySteps && reel.open(); ++step) {
    const std::optional<TamingReelShown> shown = reel.Step(now_ms, kEightFrames);
    if (shown.has_value() && shown->frame == kTamingSuccessFrame && !stopped_ms.has_value()) {
      stopped_ms = now_ms;
      CHECK(step == 7 * static_cast<int>(kTamingSuccessFrame));
    }
    now_ms += kStepMs;
  }
  REQUIRE(stopped_ms.has_value());
  CHECK_FALSE(reel.open());
  // Fermée au premier pas qui suit les deux secondes, pas avant.
  CHECK(now_ms - kStepMs - *stopped_ms >= kTamingLingerMs);
  CHECK(now_ms - kStepMs - *stopped_ms < kTamingLingerMs + kStepMs);
}

TEST_CASE("PetTamingReel : le levier seul arrête la bobine sur sa dernière image", "[petreel]") {
  // Sans réponse du serveur, la bobine s'arrête quand même : sur l'image que le
  // levier vise, avant de ralentir.
  PetTamingReel reel;
  reel.Open(kTarget);
  REQUIRE(reel.Pull());
  std::uint32_t now_ms = 0;
  const std::vector<std::size_t> frames = Frames(reel, kManySteps, now_ms);
  REQUIRE(frames.size() > static_cast<std::size_t>(kTamingSuccessFrame));
  CHECK(frames.back() == kTamingSuccessFrame);
  CHECK_FALSE(reel.open());
}

TEST_CASE("PetTamingReel : une réponse sans machine ouverte ne fait rien", "[petreel]") {
  PetTamingReel reel;
  reel.Settle(true);
  CHECK_FALSE(reel.open());
  CHECK_FALSE(reel.Step(0, kEightFrames).has_value());
}
