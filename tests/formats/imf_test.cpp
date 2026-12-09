// LE .IMF : l'ordre des calques d'un corps de joueur, image par image.

#include "ro/formats/imf.h"

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"

#include "support/imf_builder.h"

using ro::core::ErrorCode;
using ro::formats::ImfFrame;
using ro::formats::ParseImf;
using ro::test_support::BuildImf;
using ro::test_support::ImfSpec;

namespace {

// Un corps de deux actions et une tête d'une seule : les calques ne portent
// pas forcément le même nombre d'actions.
ImfSpec TwoLayers() {
  return {
      {{{1, 0, 0}, {0, 3, -4}}, {{1, 0, 0}}},
      {{{0, 0, 0}, {1, 5, 6}}},
  };
}

}  // namespace

TEST_CASE("Imf : chaque image se relit à sa place, rang et décalage compris", "[formats][imf]") {
  auto imf = ParseImf(BuildImf(TwoLayers()));
  REQUIRE(imf.has_value());
  REQUIRE(imf->layers.size() == 2);
  CHECK(imf->layers[0].size() == 2);
  CHECK(imf->layers[1].size() == 1);

  const auto body = imf->Frame(0, 0, 1);
  REQUIRE(body.has_value());
  CHECK(body->priority == 0);
  CHECK(body->offset_x == 3);
  CHECK(body->offset_y == -4);
  const auto head = imf->Frame(1, 0, 1);
  REQUIRE(head.has_value());
  CHECK(head->priority == 1);
  CHECK(head->offset_x == 5);
  CHECK(head->offset_y == 6);
}

TEST_CASE("Imf : une image que le fichier ne porte pas n'existe pas", "[formats][imf]") {
  auto imf = ParseImf(BuildImf(TwoLayers()));
  REQUIRE(imf.has_value());
  CHECK_FALSE(imf->Frame(2, 0, 0).has_value());
  CHECK_FALSE(imf->Frame(1, 1, 0).has_value());
  CHECK_FALSE(imf->Frame(0, 1, 1).has_value());
}

TEST_CASE("Imf : une version antérieure à 1.01 est refusée, comme par le jeu", "[formats][imf]") {
  constexpr float kTooOld = 1.0F;
  auto imf = ParseImf(BuildImf(TwoLayers(), kTooOld));
  REQUIRE_FALSE(imf.has_value());
  CHECK(imf.error().code == ErrorCode::kUnsupportedVersion);
}

TEST_CASE("Imf : un fichier tronqué est refusé, où qu'il s'arrête", "[formats][imf]") {
  const std::vector<std::uint8_t> whole = BuildImf(TwoLayers());
  for (std::size_t size = 0; size < whole.size(); ++size) {
    auto imf = ParseImf(std::vector<std::uint8_t>(
        whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)));
    INFO("taille " << size);
    REQUIRE_FALSE(imf.has_value());
    CHECK(imf.error().code == ErrorCode::kUnexpectedEnd);
  }
}

namespace {

// Vrai si le fichier est refusé comme corrompu, et non pour une autre raison.
bool RefusedAsCorrupt(const std::vector<std::uint8_t>& bytes) {
  auto imf = ParseImf(bytes);
  return !imf.has_value() && imf.error().code == ErrorCode::kCorruptData;
}

}  // namespace

TEST_CASE("Imf : des comptes négatifs ou démesurés sont refusés", "[formats][imf]") {
  // Seize calques : un de plus que ce que le jeu tient.
  constexpr std::size_t kTooManyLayers = 16;
  CHECK(RefusedAsCorrupt(BuildImf(ImfSpec(kTooManyLayers, {{ImfFrame{}}}))));
  // Cent cinq actions : une de plus que les treize animations de huit directions.
  constexpr std::size_t kTooManyActions = 105;
  CHECK(RefusedAsCorrupt(BuildImf({std::vector<std::vector<ImfFrame>>(kTooManyActions)})));

  // Un nombre d'images négatif, écrit à la main après l'en-tête d'une action.
  std::vector<std::uint8_t> negative = BuildImf({{{}}});
  negative.resize(negative.size() - sizeof(std::int32_t));
  ro::test_support::PutImfWord(negative, static_cast<std::uint32_t>(-1));
  CHECK(RefusedAsCorrupt(negative));
}
