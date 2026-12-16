// LE BRUIT DE LA PLUIE : un fichier WAV bien formé, qui ne sature pas et dont
// les bords se croisent sans couture.

#include "ro/audio/rain_sound.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace {

constexpr std::size_t kHeaderBytes = 44;
constexpr std::size_t kRateAt = 24;

std::uint32_t Word(const std::vector<std::uint8_t>& bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8U |
         static_cast<std::uint32_t>(bytes[at + 2]) << 16U |
         static_cast<std::uint32_t>(bytes[at + 3]) << 24U;
}

}  // namespace

TEST_CASE("la pluie calculée est un WAV de la durée dite, sans saturer", "[rain_sound]") {
  const std::vector<std::uint8_t> bytes = ro::audio::RainSoundWav();
  REQUIRE(bytes.size() > kHeaderBytes);
  CHECK(std::string_view(reinterpret_cast<const char*>(bytes.data()), 4) == "RIFF");
  CHECK(Word(bytes, 4) == bytes.size() - 8);
  CHECK(Word(bytes, kHeaderBytes - 4) == bytes.size() - kHeaderBytes);

  std::vector<float> samples;
  for (std::size_t at = kHeaderBytes; at + 1 < bytes.size(); at += 2) {
    const auto word = static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8);
    samples.push_back(static_cast<float>(static_cast<std::int16_t>(word)) / 32768.0F);
  }
  const std::uint32_t rate = Word(bytes, kRateAt);
  CHECK(samples.size() == std::size_t{rate} * ro::audio::kRainSoundMs / 1000);

  const auto loudness = [&samples, rate](std::uint32_t from_ms, std::uint32_t to_ms) {
    const std::size_t from = std::size_t{rate} * from_ms / 1000;
    const std::size_t to = std::size_t{rate} * to_ms / 1000;
    float sum = 0.0F;
    for (std::size_t index = from; index < to; ++index) sum += samples[index] * samples[index];
    return sum / static_cast<float>(to - from);
  };
  for (const float sample : samples) {
    REQUIRE(std::abs(sample) < 0.99F);
  }
  const float steady = loudness(4000, 5000);
  CHECK(steady > 0.001F);
  // LE CROISEMENT : la fin d'un exemplaire et le début du suivant font ensemble
  // la force du milieu.
  for (std::uint32_t at_ms = 0; at_ms < ro::audio::kRainSoundFadeMs; at_ms += 300) {
    CAPTURE(at_ms);
    const float crossed =
        loudness(at_ms, at_ms + 300) + loudness(ro::audio::kRainSoundPeriodMs + at_ms,
                                                ro::audio::kRainSoundPeriodMs + at_ms + 300);
    CHECK(crossed == Catch::Approx(steady).epsilon(0.25));
  }
}
