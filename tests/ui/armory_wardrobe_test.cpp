// LES GESTES DE LA GARDE-ROBE qu'offre le menu d'une vignette : aucun sans
// garde-robe, porter ou retirer à chaque place où le look se porte, un seul
// geste fermé qui dit pourquoi, et « Débloquer » pour un look manquant.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_window.h"

using ro::ui::ArmoryLooksView;
using ro::ui::ArmoryLookView;
using ro::ui::ArmoryLookWearBar;
using ro::ui::ArmoryVerb;
using ro::ui::ArmoryWardrobeGesture;
using ro::ui::ArmoryWardrobeGesturesOf;
using ro::ui::ArmoryWardrobePlace;

namespace {

constexpr std::uint32_t kHat = 19500;
constexpr std::uint32_t kPiece = 42;

[[nodiscard]] std::size_t RankOf(ArmoryWardrobePlace place) {
  return static_cast<std::size_t>(place);
}

[[nodiscard]] ArmoryLooksView Served() {
  ArmoryLooksView view;
  view.wardrobe = true;
  view.worn_known = true;
  return view;
}

// Une coiffe acquise, portable en haut et au milieu, portée au milieu.
[[nodiscard]] ArmoryLookView Hat() {
  ArmoryLookView look;
  look.item_id = kHat;
  look.acquired = true;
  look.fits[RankOf(ArmoryWardrobePlace::kTop)] = true;
  look.fits[RankOf(ArmoryWardrobePlace::kMid)] = true;
  look.worn_at[RankOf(ArmoryWardrobePlace::kMid)] = true;
  return look;
}

}  // namespace

TEST_CASE("Garde-robe, menu : aucun geste sans garde-robe", "[ui][armory][wardrobe]") {
  ArmoryLooksView view = Served();
  view.wardrobe = false;
  CHECK(ArmoryWardrobeGesturesOf(view, Hat(), true).empty());
}

TEST_CASE("Garde-robe, menu : porter ou retirer à chaque place permise, dans l'ordre",
          "[ui][armory][wardrobe]") {
  const std::vector<ArmoryWardrobeGesture> gestures =
      ArmoryWardrobeGesturesOf(Served(), Hat(), true);
  REQUIRE(gestures.size() == 2);
  CHECK(gestures[0].verb == ArmoryVerb::kWearLook);
  CHECK(gestures[0].place == ArmoryWardrobePlace::kTop);
  CHECK(gestures[0].reason == nullptr);
  CHECK(gestures[1].verb == ArmoryVerb::kRemoveLook);
  CHECK(gestures[1].place == ArmoryWardrobePlace::kMid);
  CHECK(gestures[1].reason == nullptr);
}

TEST_CASE("Garde-robe, menu : un geste en vol ou l'armurerie non tenue ferment tout",
          "[ui][armory][wardrobe]") {
  ArmoryLooksView pending = Served();
  pending.wardrobe_pending = true;
  for (const ArmoryWardrobeGesture& gesture : ArmoryWardrobeGesturesOf(pending, Hat(), true)) {
    CHECK(gesture.reason != nullptr);
  }
  for (const ArmoryWardrobeGesture& gesture : ArmoryWardrobeGesturesOf(Served(), Hat(), false)) {
    CHECK(gesture.reason != nullptr);
  }
}

TEST_CASE("Garde-robe, menu : sans sprite ou hors du job, un seul geste fermé dit pourquoi",
          "[ui][armory][wardrobe]") {
  ArmoryLookView bare = Hat();
  bare.wear_bar = ArmoryLookWearBar::kNoSprite;
  const std::vector<ArmoryWardrobeGesture> no_sprite =
      ArmoryWardrobeGesturesOf(Served(), bare, true);
  REQUIRE(no_sprite.size() == 1);
  CHECK(no_sprite[0].verb == ArmoryVerb::kWearLook);
  REQUIRE(no_sprite[0].reason != nullptr);
  CHECK(std::string(no_sprite[0].reason).find("sprite") != std::string::npos);

  ArmoryLookView job = Hat();
  job.wear_bar = ArmoryLookWearBar::kJob;
  const std::vector<ArmoryWardrobeGesture> barred = ArmoryWardrobeGesturesOf(Served(), job, true);
  REQUIRE(barred.size() == 1);
  REQUIRE(barred[0].reason != nullptr);
  CHECK(std::string(barred[0].reason).find("job") != std::string::npos);
}

TEST_CASE("Garde-robe, menu : un look manquant se débloque par un costume rangé",
          "[ui][armory][wardrobe]") {
  ArmoryLookView missing = Hat();
  missing.acquired = false;
  const std::vector<ArmoryWardrobeGesture> without =
      ArmoryWardrobeGesturesOf(Served(), missing, true);
  REQUIRE(without.size() == 1);
  CHECK(without[0].verb == ArmoryVerb::kUnlockLook);
  CHECK(without[0].reason != nullptr);

  missing.unlock_piece_no = kPiece;
  const std::vector<ArmoryWardrobeGesture> with = ArmoryWardrobeGesturesOf(Served(), missing, true);
  REQUIRE(with.size() == 1);
  CHECK(with[0].verb == ArmoryVerb::kUnlockLook);
  CHECK(with[0].reason == nullptr);
}

TEST_CASE(
    "Garde-robe : « Débloquer les looks rangés » ne vise que les looks manquants qui ont un "
    "costume rangé, chacun une fois",
    "[ui][armory][wardrobe]") {
  std::vector<ArmoryLookView> looks(5);
  looks[0] = {.item_id = 1, .acquired = true, .unlock_piece_no = 10};
  looks[1] = {.item_id = 2, .acquired = false, .unlock_piece_no = 11};
  looks[2] = {.item_id = 3, .acquired = false, .unlock_piece_no = 0};
  looks[3] = {.item_id = 4, .acquired = false, .unlock_piece_no = 12};
  looks[4] = {.item_id = 5, .acquired = false, .unlock_piece_no = 11};
  ArmoryLooksView view;
  view.looks = looks;
  CHECK(ro::ui::ArmoryUnlockablePieces(view) == std::vector<std::uint32_t>{11, 12});
  view.looks = {};
  CHECK(ro::ui::ArmoryUnlockablePieces(view).empty());
}

TEST_CASE("Garde-robe, menu : chaque place a son nom", "[ui][armory][wardrobe]") {
  CHECK(std::string(ro::ui::ArmoryWardrobePlaceLabel(ArmoryWardrobePlace::kTop)) == "Haut de tête");
  CHECK(std::string(ro::ui::ArmoryWardrobePlaceLabel(ArmoryWardrobePlace::kMid)) ==
        "Milieu de tête");
  CHECK(std::string(ro::ui::ArmoryWardrobePlaceLabel(ArmoryWardrobePlace::kLow)) == "Bas de tête");
  CHECK(std::string(ro::ui::ArmoryWardrobePlaceLabel(ArmoryWardrobePlace::kGarment)) == "Cape");
}
