// LE FILTRE DU COFFRE, D'UN COFFRE À L'AUTRE.
//
// Gardé, il survit à tout. Pas gardé, il se vide quand un AUTRE coffre s'ouvre
// — et seulement là : le vider à chaque image effacerait ce que le joueur tape.

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "items/storage_view.h"

using moonclient::StorageFilterResets;
using moonclient::StorageGlance;

namespace {

constexpr std::uint8_t kFirstShelf = 0;
constexpr std::uint8_t kSecondShelf = 1;
constexpr StorageGlance kClosed{};
constexpr StorageGlance kOnFirst{true, kFirstShelf};
constexpr StorageGlance kOnSecond{true, kSecondShelf};

}  // namespace

TEST_CASE("Filtre du coffre : gardé, il ne se vide jamais", "[app][coffre]") {
  CHECK_FALSE(StorageFilterResets(true, kClosed, kOnFirst));
  CHECK_FALSE(StorageFilterResets(true, kOnFirst, kOnSecond));
}

TEST_CASE("Filtre du coffre : pas gardé, il se vide à l'ouverture", "[app][coffre]") {
  CHECK(StorageFilterResets(false, kClosed, kOnFirst));
}

TEST_CASE("Filtre du coffre : pas gardé, il se vide au changement de coffre", "[app][coffre]") {
  CHECK(StorageFilterResets(false, kOnFirst, kOnSecond));
}

TEST_CASE("Filtre du coffre : pas gardé, il survit tant que le même coffre reste ouvert",
          "[app][coffre]") {
  CHECK_FALSE(StorageFilterResets(false, kOnFirst, kOnFirst));
  CHECK_FALSE(StorageFilterResets(false, kOnFirst, kClosed));
  CHECK_FALSE(StorageFilterResets(false, kClosed, kClosed));
}

// Les partitions sont des onglets d'UN coffre : le serveur annonce le même
// numéro quelle que soit la partition montrée. Comparer la partition au numéro
// verrait un autre coffre à chaque image, et le filtre se viderait sous les
// doigts.
TEST_CASE("Filtre du coffre : le guet ne voit que le numéro du coffre, image après image",
          "[app][coffre]") {
  moonclient::StorageFilterWatch watch;
  CHECK(watch.Resets(false, kOnFirst));
  CHECK_FALSE(watch.Resets(false, kOnFirst));
  CHECK_FALSE(watch.Resets(false, kOnFirst));
  CHECK(watch.Resets(false, kOnSecond));
  CHECK_FALSE(watch.Resets(false, kClosed));
  CHECK(watch.Resets(false, kOnSecond));
}

TEST_CASE("Filtre du coffre : gardé, le guet ne le vide pas mais suit le coffre", "[app][coffre]") {
  moonclient::StorageFilterWatch watch;
  CHECK_FALSE(watch.Resets(true, kOnFirst));
  CHECK_FALSE(watch.Resets(true, kOnSecond));
  // Le réglage décoché en cours de route : le coffre vu reste le second.
  CHECK_FALSE(watch.Resets(false, kOnSecond));
}

namespace {

constexpr std::uint8_t kActivePartition = 3;

}  // namespace

TEST_CASE("Partition montrée : un filtre gardé et rempli cherche dans tout le coffre",
          "[app][coffre]") {
  using moonclient::kEveryPartition;
  using moonclient::ShownStoragePartition;
  using ro::ui::ItemTab;
  CHECK(ShownStoragePartition(true, ItemTab::kAll, true, "potion", kActivePartition) ==
        kEveryPartition);
  // Vide, il ne cherche rien : l'onglet reste la partition active.
  CHECK(ShownStoragePartition(true, ItemTab::kAll, true, "", kActivePartition) == kActivePartition);
  // Pas gardé, il ne filtre que la partition active.
  CHECK(ShownStoragePartition(true, ItemTab::kAll, false, "potion", kActivePartition) ==
        kActivePartition);
}

TEST_CASE("Partition montrée : les favoris et un coffre sans partition voient tout",
          "[app][coffre]") {
  using moonclient::kEveryPartition;
  using moonclient::ShownStoragePartition;
  using ro::ui::ItemTab;
  CHECK(ShownStoragePartition(true, ItemTab::kFavorite, false, "", kActivePartition) ==
        kEveryPartition);
  CHECK(ShownStoragePartition(false, ItemTab::kAll, false, "", kActivePartition) ==
        kEveryPartition);
}
