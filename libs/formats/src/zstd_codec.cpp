#include "zstd_codec.h"

#include <string>

#include <zstd.h>

namespace ro::formats::detail {

using core::ErrorCode;
using core::Fail;
using core::Result;

Result<std::vector<std::uint8_t>> DecompressZstdExactly(std::span<const std::uint8_t> input,
                                                        std::size_t expected_size) {
  std::vector<std::uint8_t> output(expected_size);
  // Un tampon de sortie à sa taille exacte : un flux plus long échoue en
  // « destination trop petite », un flux plus court rend moins d'octets.
  const std::size_t produced =
      ZSTD_decompress(output.data(), output.size(), input.data(), input.size());
  if (ZSTD_isError(produced) != 0) {
    return Fail(ErrorCode::kCorruptData,
                std::string("flux zstd illisible : ") + ZSTD_getErrorName(produced));
  }
  if (produced != expected_size) {
    return Fail(ErrorCode::kCorruptData, "flux zstd : " + std::to_string(produced) +
                                             " octets produits sur " +
                                             std::to_string(expected_size) + " attendus");
  }
  return output;
}

Result<std::vector<std::uint8_t>> CompressZstd(std::span<const std::uint8_t> input, int level) {
  std::vector<std::uint8_t> output(ZSTD_compressBound(input.size()));
  const std::size_t written =
      ZSTD_compress(output.data(), output.size(), input.data(), input.size(), level);
  if (ZSTD_isError(written) != 0) {
    return Fail(ErrorCode::kInvalidArgument,
                std::string("compression zstd refusée : ") + ZSTD_getErrorName(written));
  }
  output.resize(written);
  return output;
}

// zstd lit le niveau 0 comme « le niveau par défaut », et les négatifs comme
// des niveaux plus rapides que 1 : seuls les niveaux de 1 au maximum disent
// eux-mêmes ce qu'ils font.
constexpr int kLowestPlainZstdLevel = 1;

int LowestZstdLevel() noexcept { return kLowestPlainZstdLevel; }

int HighestZstdLevel() noexcept { return ZSTD_maxCLevel(); }

}  // namespace ro::formats::detail
