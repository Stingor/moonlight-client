#include "ro/audio/rain_sound.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>

namespace ro::audio {
namespace {

constexpr std::uint32_t kRateHz = 22050;
constexpr std::uint32_t kMsPerSecond = 1000;
constexpr std::uint16_t kBytesPerSample = 2;
constexpr float kFullSample = 32767.0F;

// LE SOUFFLE : deux filtres d'un pas, l'un qui retire le grave, l'autre l'aigu.
constexpr float kLowCut = 0.06F;
constexpr float kHighCut = 0.45F;
constexpr float kHissGain = 0.55F;
// LES GOUTTES : une chance par échantillon, et un son qui s'éteint vite.
constexpr float kDropChance = 0.0035F;
constexpr float kDropDecay = 0.985F;
constexpr float kLowestDropHz = 900.0F;
constexpr float kDropHzSpan = 2600.0F;
constexpr float kDropGain = 0.16F;
constexpr std::size_t kDropVoices = 12;

// Un tirage de zéro à un, toujours le même d'un client à l'autre.
class Draws {
 public:
  float Next() {
    state_ ^= state_ << 13U;
    state_ ^= state_ >> 17U;
    state_ ^= state_ << 5U;
    return static_cast<float>(state_ >> 8U) / 16777216.0F;
  }

 private:
  std::uint32_t state_ = 0x9E3779B9U;
};

void Append(std::vector<std::uint8_t>& bytes, std::uint32_t value, std::size_t count) {
  for (std::size_t index = 0; index < count; ++index) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (8U * index)));
  }
}

void Append(std::vector<std::uint8_t>& bytes, std::string_view tag) {
  bytes.insert(bytes.end(), tag.begin(), tag.end());
}

struct Drop {
  float phase = 0.0F;
  float step = 0.0F;
  float level = 0.0F;
};

}  // namespace

std::vector<std::uint8_t> RainSoundWav() {
  constexpr std::uint32_t kSamples = kRateHz / 10 * (kRainSoundMs / 100);
  constexpr std::uint32_t kFadeSamples = kRateHz / 10 * (kRainSoundFadeMs / 100);
  constexpr std::uint32_t kDataBytes = kSamples * kBytesPerSample;
  constexpr std::uint32_t kFormatBytes = 16;
  constexpr std::uint32_t kHeaderBytes = 36;
  constexpr std::uint16_t kPcm = 1;
  constexpr std::uint16_t kMono = 1;
  constexpr std::uint16_t kBitsPerSample = kBytesPerSample * 8;

  std::vector<std::uint8_t> bytes;
  bytes.reserve(kDataBytes + kHeaderBytes + 8);
  Append(bytes, "RIFF");
  Append(bytes, kHeaderBytes + kDataBytes, 4);
  Append(bytes, "WAVEfmt ");
  Append(bytes, kFormatBytes, 4);
  Append(bytes, kPcm, 2);
  Append(bytes, kMono, 2);
  Append(bytes, kRateHz, 4);
  Append(bytes, kRateHz * kBytesPerSample, 4);
  Append(bytes, kBytesPerSample, 2);
  Append(bytes, kBitsPerSample, 2);
  Append(bytes, "data");
  Append(bytes, kDataBytes, 4);

  Draws draws;
  std::vector<Drop> drops(kDropVoices);
  std::size_t next_drop = 0;
  float low = 0.0F;
  float smoothed = 0.0F;
  for (std::uint32_t sample = 0; sample < kSamples; ++sample) {
    const float noise = draws.Next() * 2.0F - 1.0F;
    low += (noise - low) * kLowCut;
    smoothed += (noise - low - smoothed) * kHighCut;
    float value = smoothed * kHissGain;
    if (draws.Next() < kDropChance) {
      const float hertz = kLowestDropHz + draws.Next() * kDropHzSpan;
      drops[next_drop] =
          Drop{.phase = 0.0F,
               .step = 2.0F * std::numbers::pi_v<float> * hertz / static_cast<float>(kRateHz),
               .level = kDropGain * draws.Next()};
      next_drop = (next_drop + 1) % drops.size();
    }
    for (Drop& drop : drops) {
      value += std::sin(drop.phase) * drop.level;
      drop.phase += drop.step;
      drop.level *= kDropDecay;
    }
    // À PUISSANCE ÉGALE : deux bruits sans rapport s'ajoutent par leurs carrés.
    const std::uint32_t from_edge = std::min(sample, kSamples - 1 - sample);
    const float share =
        std::min(static_cast<float>(from_edge) / static_cast<float>(kFadeSamples), 1.0F);
    value *= std::sin(share * std::numbers::pi_v<float> / 2.0F);
    const auto level =
        static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0F, 1.0F) * kFullSample));
    Append(bytes, static_cast<std::uint16_t>(level), kBytesPerSample);
  }
  return bytes;
}

}  // namespace ro::audio
