#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "ro/core/error.h"

// zstd reste PRIVÉ à `formats` : aucun en-tête public ne le nomme, et aucune
// couche supérieure n'en hérite.
namespace ro::formats::detail {

// Un flux zstd qui doit rendre EXACTEMENT `expected_size` octets. Un flux qui en
// rend moins, plus, ou qui ne se décode pas, est une archive corrompue.
[[nodiscard]] core::Result<std::vector<std::uint8_t>> DecompressZstdExactly(
    std::span<const std::uint8_t> input, std::size_t expected_size);

// Une trame zstd entière, au niveau donné, dont l'en-tête porte la taille.
[[nodiscard]] core::Result<std::vector<std::uint8_t>> CompressZstd(
    std::span<const std::uint8_t> input, int level);

// Les niveaux que zstd accepte, les négatifs (les plus rapides) exceptés.
[[nodiscard]] int LowestZstdLevel() noexcept;
[[nodiscard]] int HighestZstdLevel() noexcept;

}  // namespace ro::formats::detail
