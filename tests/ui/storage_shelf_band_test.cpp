// L'ALLURE PROPRE À UN ONGLET DE COFFRE, ET LA BANDE QUI EN PORTE DE TAILLES
// DIFFÉRENTES.
//
// 🔴 CE QUE CE BANC TIENT : un onglet qui n'a rien réglé suit le réglage commun,
// champ par champ ; la bande prend l'épaisseur du plus grand, et les plus petits
// se calent contre la table — sans quoi l'onglet ouvert ne toucherait plus ce
// qu'il ouvre.

#include <array>

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/storage_window.h"

using ro::ui::PlaceShelfBand;
using ro::ui::ShelfBand;
using ro::ui::ShelfLookOf;
using ro::ui::StorageShelfLook;
using ro::ui::StorageShelfOwnLook;

namespace {

constexpr ImU32 kCommonOpen = IM_COL32(200, 30, 30, 255);
constexpr ImU32 kCommonShut = IM_COL32(90, 90, 90, 255);
constexpr ImU32 kOwnOpen = IM_COL32(20, 220, 20, 255);
constexpr int kCommonSize = 120;

// Deux onglets couchés : l'art du jeu (27 × 25) et le même au double.
constexpr ImVec2 kSmallLying{27.0F, 25.0F};
constexpr ImVec2 kLargeLying{54.0F, 50.0F};

}  // namespace

TEST_CASE("Onglet de coffre : ce qu'il ne règle pas suit le commun, champ par champ",
          "[ui][coffre]") {
  const StorageShelfLook common{
      .open_tint = kCommonOpen, .shut_tint = kCommonShut, .size_percent = kCommonSize};
  const StorageShelfLook plain = ShelfLookOf(common, {});
  CHECK(plain.open_tint == kCommonOpen);
  CHECK(plain.shut_tint == kCommonShut);
  CHECK(plain.size_percent == kCommonSize);

  // ⚠ SA TEINTE OUVERTE À LUI NE LUI DONNE PAS SA TEINTE FERMÉE NI SA TAILLE.
  const StorageShelfLook own = ShelfLookOf(common, StorageShelfOwnLook{.open_tint = kOwnOpen});
  CHECK(own.open_tint == kOwnOpen);
  CHECK(own.shut_tint == kCommonShut);
  CHECK(own.size_percent == kCommonSize);
}

TEST_CASE("Onglet de coffre : sa taille se borne, la sienne comme la commune", "[ui][coffre]") {
  const StorageShelfLook common{.size_percent = kCommonSize};
  CHECK(ShelfLookOf(common, StorageShelfOwnLook{.size_percent = 9000}).size_percent ==
        ro::ui::kShelfTabMostPercent);
  CHECK(ShelfLookOf(StorageShelfLook{.size_percent = 1}, {}).size_percent ==
        ro::ui::kShelfTabLeastPercent);
}

TEST_CASE("Bande des coffres couchée : l'épaisseur du plus grand, les petits calés en bas",
          "[ui][coffre]") {
  const std::array<ImVec2, 3> sizes = {kSmallLying, kLargeLying, kSmallLying};
  const std::array<float, 3> scales = {1.0F, 2.0F, 1.0F};
  const ShelfBand band = PlaceShelfBand(sizes, scales, /*lying=*/true);
  REQUIRE(band.spots.size() == 3);
  CHECK(band.thickness == kLargeLying.y);

  // 🔴 TOUS LES BAS SUR LA MÊME LIGNE : celle de la table, sous la rangée.
  for (std::size_t rank = 0; rank < sizes.size(); ++rank) {
    CHECK(band.spots[rank].at.y + sizes[rank].y == band.thickness);
  }
  // Le recouvrement d'un pixel, celui du bord le plus fin des deux voisins.
  CHECK(band.spots[0].at.x == 0.0F);
  CHECK(band.spots[1].at.x == kSmallLying.x - 1.0F);
  CHECK(band.spots[2].at.x == kSmallLying.x - 1.0F + kLargeLying.x - 1.0F);
  // ⚠ LE DERNIER NE RECOUVRE RIEN : la bande s'arrête à son bord.
  CHECK(band.length == band.spots[2].at.x + kSmallLying.x);
}

TEST_CASE("Bande des coffres debout : les petits calés à droite, contre la table", "[ui][coffre]") {
  // Debout, l'art est tourné : 25 de large, 27 de haut.
  const std::array<ImVec2, 2> sizes = {ImVec2(50.0F, 54.0F), ImVec2(25.0F, 27.0F)};
  const std::array<float, 2> scales = {2.0F, 1.0F};
  const ShelfBand band = PlaceShelfBand(sizes, scales, /*lying=*/false);
  REQUIRE(band.spots.size() == 2);
  CHECK(band.thickness == 50.0F);
  CHECK(band.spots[0].at.x == 0.0F);
  CHECK(band.spots[1].at.x == 25.0F);
  CHECK(band.spots[1].at.y == 54.0F - 1.0F);
}

TEST_CASE("Bande des coffres : deux grands onglets mordent de leur bord épais", "[ui][coffre]") {
  // À double échelle, le bord fait deux pixels, et c'est ce qu'ils partagent.
  const std::array<ImVec2, 2> sizes = {kLargeLying, kLargeLying};
  const std::array<float, 2> scales = {2.0F, 2.0F};
  const ShelfBand band = PlaceShelfBand(sizes, scales, /*lying=*/true);
  REQUIRE(band.spots.size() == 2);
  CHECK(band.spots[1].at.x == kLargeLying.x - 2.0F);
  CHECK(band.spots[0].overlap == -2.0F);
}
