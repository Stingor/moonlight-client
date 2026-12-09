#include "ro/formats/imf.h"

#include <algorithm>
#include <string>

#include "ro/core/byte_reader.h"

namespace ro::formats {
namespace {

using core::ByteReader;
using core::ErrorCode;
using core::Fail;

// La plus ancienne version que le jeu accepte.
constexpr float kMinimumVersion = 1.01F;

// Ce que le jeu peut tenir : quinze calques, et cent quatre actions par calque
// (treize animations de huit directions). Au-delà, un fichier est corrompu.
constexpr std::int32_t kMaxLayers = 15;
constexpr std::int32_t kMaxActionsPerLayer = 104;

// Un rang, x et y : trois entiers de quatre octets.
constexpr std::size_t kFrameBytes = 3 * sizeof(std::int32_t);

}  // namespace

std::optional<ImfFrame> Imf::Frame(std::size_t layer, std::size_t action, std::size_t frame) const {
  if (layer >= layers.size() || action >= layers[layer].size() ||
      frame >= layers[layer][action].size()) {
    return std::nullopt;
  }
  return layers[layer][action][frame];
}

core::Result<Imf> ParseImf(std::span<const std::uint8_t> data) {
  ByteReader reader(data);
  const float version = reader.F32();
  static_cast<void>(reader.I32());
  const std::int32_t last_layer = reader.I32();
  if (!reader.ok()) {
    return Fail(ErrorCode::kUnexpectedEnd, "en-tête .imf tronqué");
  }
  if (!(version >= kMinimumVersion)) {
    return Fail(ErrorCode::kUnsupportedVersion, "version .imf " + std::to_string(version));
  }
  if (last_layer < 0 || last_layer >= kMaxLayers) {
    return Fail(ErrorCode::kCorruptData,
                ".imf dont le dernier calque est le " + std::to_string(last_layer));
  }

  Imf imf;
  imf.layers.resize(static_cast<std::size_t>(last_layer) + 1);
  for (auto& actions : imf.layers) {
    const std::int32_t action_count = reader.I32();
    if (!reader.ok()) {
      return Fail(ErrorCode::kUnexpectedEnd, ".imf tronqué");
    }
    if (action_count < 0 || action_count > kMaxActionsPerLayer) {
      return Fail(ErrorCode::kCorruptData,
                  ".imf annonçant " + std::to_string(action_count) + " actions dans un calque");
    }
    actions.resize(static_cast<std::size_t>(action_count));
    for (auto& frames : actions) {
      const std::int32_t frame_count = reader.I32();
      if (!reader.ok()) {
        return Fail(ErrorCode::kUnexpectedEnd, ".imf tronqué");
      }
      if (frame_count < 0) {
        return Fail(ErrorCode::kCorruptData,
                    ".imf annonçant " + std::to_string(frame_count) + " images dans une action");
      }
      frames.reserve(
          std::min(static_cast<std::size_t>(frame_count), reader.remaining() / kFrameBytes));
      for (std::int32_t index = 0; index < frame_count && reader.ok(); ++index) {
        ImfFrame frame;
        frame.priority = reader.I32();
        frame.offset_x = reader.I32();
        frame.offset_y = reader.I32();
        frames.push_back(frame);
      }
      if (!reader.ok()) {
        return Fail(ErrorCode::kUnexpectedEnd, ".imf tronqué");
      }
    }
  }
  return imf;
}

}  // namespace ro::formats
