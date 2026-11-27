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
