#pragma once

// UN .IMF BÂTI EN MÉMOIRE : par calque, par action, par image, le rang puis le
// décalage.

#include <bit>
#include <cstdint>
#include <vector>

#include "ro/formats/imf.h"

namespace ro::test_support {

// Les calques à écrire : `layers[calque][action][image]`.
using ImfSpec = std::vector<std::vector<std::vector<ro::formats::ImfFrame>>>;

inline constexpr float kImfVersion = 1.01F;

inline void PutImfWord(std::vector<std::uint8_t>& out, std::uint32_t word) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>(word >> shift));
  }
}

inline std::vector<std::uint8_t> BuildImf(const ImfSpec& layers, float version = kImfVersion) {
  std::vector<std::uint8_t> out;
  PutImfWord(out, std::bit_cast<std::uint32_t>(version));
  PutImfWord(out, 0);
  PutImfWord(out, static_cast<std::uint32_t>(layers.size()) - 1U);
  for (const auto& actions : layers) {
    PutImfWord(out, static_cast<std::uint32_t>(actions.size()));
    for (const auto& frames : actions) {
      PutImfWord(out, static_cast<std::uint32_t>(frames.size()));
      for (const ro::formats::ImfFrame& frame : frames) {
        PutImfWord(out, static_cast<std::uint32_t>(frame.priority));
        PutImfWord(out, static_cast<std::uint32_t>(frame.offset_x));
        PutImfWord(out, static_cast<std::uint32_t>(frame.offset_y));
      }
    }
  }
  return out;
}

}  // namespace ro::test_support
