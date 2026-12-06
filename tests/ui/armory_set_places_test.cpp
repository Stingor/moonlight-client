// LES PLACES D'UN SET QU'UNE PIÈCE PEUT TENIR, telles que la fiche d'un set les
// allume : celles que la pièce déclare, à l'étage qui les a, jamais celles de
// sa famille.

#include <array>
#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"

namespace {

using ro::ui::ArmoryFamily;
using ro::ui::ArmoryLayer;
using ro::ui::ArmoryPieceFits;
using ro::ui::ArmoryPieceView;

// Les places, un bit au rang de chaque place.
constexpr std::uint16_t kWeaponPlace = 1U << 1U;
constexpr std::uint16_t kCapePlace = 1U << 2U;
constexpr std::uint16_t kShieldPlace = 1U << 5U;
constexpr std::uint16_t kAccessoryPlaces = (1U << 3U) | (1U << 7U);
constexpr std::uint16_t kTopPlace = 1U << 8U;
constexpr std::uint16_t kCostumeTopAndMiddle = (1U << 8U) | (1U << 9U);

[[nodiscard]] ArmoryPieceView Piece(ArmoryFamily family, std::uint16_t general,
                                    std::uint16_t costume) {
  ArmoryPieceView piece;
  piece.family = family;
  piece.general_places = general;
  piece.costume_places = costume;
  return piece;
}

}  // namespace

TEST_CASE("Armurerie : les mains qu'une arme tient se lisent dans son masque", "[ui][armory]") {
  // Le masque d'une arme à deux mains et celui d'une arme d'une main, tels
  // que `app` les compose (essai des vues des pièces) : la fiche ne lit qu'eux.
  const ArmoryPieceView two_hands = Piece(ArmoryFamily::kWeapon, kWeaponPlace, 0);
  CHECK(ArmoryPieceFits(two_hands, ArmoryLayer::kGeneral, 1));
  CHECK_FALSE(ArmoryPieceFits(two_hands, ArmoryLayer::kGeneral, 5));
  CHECK_FALSE(ArmoryPieceFits(two_hands, ArmoryLayer::kCostume, 1));
  // Le serveur juge le métier.
  const ArmoryPieceView one_hand =
      Piece(ArmoryFamily::kWeapon, static_cast<std::uint16_t>(kWeaponPlace | kShieldPlace), 0);
  CHECK(ArmoryPieceFits(one_hand, ArmoryLayer::kGeneral, 1));
  CHECK(ArmoryPieceFits(one_hand, ArmoryLayer::kGeneral, 5));
  CHECK_FALSE(ArmoryPieceFits(one_hand, ArmoryLayer::kGeneral, 4));
}

TEST_CASE("Armurerie : une pièce ne tient que les places qu'elle déclare", "[ui][armory]") {
  // Une coiffe haute ne tient pas les places basse et du milieu.
  const ArmoryPieceView top = Piece(ArmoryFamily::kHead, kTopPlace, 0);
  CHECK(ArmoryPieceFits(top, ArmoryLayer::kGeneral, 8));
  CHECK_FALSE(ArmoryPieceFits(top, ArmoryLayer::kGeneral, 0));
  CHECK_FALSE(ArmoryPieceFits(top, ArmoryLayer::kGeneral, 9));
  // Un anneau des deux côtés tient ses deux places.
  const ArmoryPieceView ring = Piece(ArmoryFamily::kAccessory, kAccessoryPlaces, 0);
  CHECK(ArmoryPieceFits(ring, ArmoryLayer::kGeneral, 3));
  CHECK(ArmoryPieceFits(ring, ArmoryLayer::kGeneral, 7));
  // Une cape costume ne tient que la cape costume.
  const ArmoryPieceView cape = Piece(ArmoryFamily::kCostume, 0, kCapePlace);
  for (const std::uint8_t place : std::array<std::uint8_t, 3>{0, 8, 9}) {
    CHECK_FALSE(ArmoryPieceFits(cape, ArmoryLayer::kCostume, place));
  }
  CHECK(ArmoryPieceFits(cape, ArmoryLayer::kCostume, 2));
  CHECK_FALSE(ArmoryPieceFits(cape, ArmoryLayer::kGeneral, 2));
}

TEST_CASE("Armurerie : l'étage Costume n'a que les trois coiffes et la cape, comme au serveur",
          "[ui][armory]") {
  // Des ailes qui déclarent aussi une place que l'étage n'a pas : l'étage
  // l'emporte.
  const ArmoryPieceView wings = Piece(
      ArmoryFamily::kCostume, 0, static_cast<std::uint16_t>(kCostumeTopAndMiddle | kWeaponPlace));
  for (std::uint8_t place = 0; place < ro::ui::kArmoryPlaceCount; ++place) {
    INFO(static_cast<int>(place));
    const bool costume_place = place == 0 || place == 2 || place == 8 || place == 9;
    CHECK(ro::ui::ArmoryLayerHasPlace(ArmoryLayer::kCostume, place) == costume_place);
    CHECK(ro::ui::ArmoryLayerHasPlace(ArmoryLayer::kGeneral, place));
    CHECK(ArmoryPieceFits(wings, ArmoryLayer::kCostume, place) ==
          (costume_place && ((kCostumeTopAndMiddle >> place) & 1U) != 0));
  }
  // Un set Costume n'a que son étage.
  CHECK_FALSE(ro::ui::ArmorySetOffersLayer(ArmoryLayer::kCostume, ArmoryLayer::kGeneral));
  CHECK(ro::ui::ArmorySetOffersLayer(ArmoryLayer::kGeneral, ArmoryLayer::kCostume));
}
