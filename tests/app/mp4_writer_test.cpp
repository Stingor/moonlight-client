// LA VIDÉO MP4 : ses couleurs, son plafond, et le fil qui l'encode.
//
// 🔴 LE PLAFOND EST LA PROMESSE DE CE FORMAT : un fichier d'un octet trop lourd
// est refusé par le salon, et le joueur aurait filmé pour rien.

#include "capture/mp4_writer.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/error.h"
#include "ro/formats/image.h"

#include "capture/video_encoder.h"

namespace {

using moonclient::Mp4Plan;
using moonclient::Mp4Writer;

[[nodiscard]] ro::formats::Image Plain(int width, int height, std::array<std::uint8_t, 3> color) {
  ro::formats::Image image;
  image.width = width;
  image.height = height;
  for (int pixel = 0; pixel < width * height; ++pixel) {
    image.pixels.insert(image.pixels.end(), {color[0], color[1], color[2], 255});
  }
  return image;
}

// Du bruit neuf à chaque image : le pire cas d'un encodeur, qui n'y trouve rien
// à réutiliser et dépasse volontiers le débit demandé.
[[nodiscard]] ro::formats::Image Noise(int width, int height, std::uint32_t seed) {
  ro::formats::Image image = Plain(width, height, {0, 0, 0});
  std::uint32_t state = seed * 2654435761U + 1U;
  for (std::uint8_t& byte : image.pixels) {
    state = state * 1664525U + 1013904223U;
    byte = static_cast<std::uint8_t>(state >> 24U);
  }
  return image;
}

[[nodiscard]] bool LooksLikeMp4(const std::vector<std::uint8_t>& file) {
  return file.size() > 8 &&
         std::string_view(reinterpret_cast<const char*>(file.data()) + 4, 4) == "ftyp";
}

constexpr Mp4Plan kSmallPlan{.width = 320,
                             .height = 240,
                             .frames_per_second = 30,
                             .bits_per_second = 1'500'000,
                             .largest_bytes = 1'000'000};

// ⚠ SEULE L'ABSENCE DISPENSE D'UN ESSAI : un encodeur présent qui refuse de
// s'ouvrir est la panne qu'on cherche, et la sauter la cacherait.
[[nodiscard]] bool HasEncoder() {
  const auto writer = Mp4Writer::Open(kSmallPlan);
  return writer.has_value() || writer.error().code != ro::core::ErrorCode::kNotFound;
}

}  // namespace

TEST_CASE("Vidéo : les couleurs passent en NV12 BT.709, plage vidéo", "[app][capture]") {
  const auto converted = [](std::array<std::uint8_t, 3> color) {
    std::vector<std::uint8_t> out(moonclient::Nv12Bytes(2, 2));
    moonclient::WriteNv12(Plain(2, 2, color), 2, 2, out);
    return out;
  };
  CHECK(converted({0, 0, 0}) == std::vector<std::uint8_t>{16, 16, 16, 16, 128, 128});
  CHECK(converted({255, 255, 255}) == std::vector<std::uint8_t>{235, 235, 235, 235, 128, 128});
  // Le rouge pousse la SECONDE couleur : les intervertir donnerait du bleu.
  const std::vector<std::uint8_t> red = converted({255, 0, 0});
  CHECK(red[4] < 110);
  CHECK(red[5] == 240);
}

TEST_CASE("Vidéo : une image de largeur impaire perd sa dernière colonne, pas son alignement",
          "[app][capture]") {
  ro::formats::Image image = Plain(3, 2, {0, 0, 0});
  // La colonne en trop, blanche, sur les deux rangées.
  for (const std::size_t pixel : {std::size_t{2}, std::size_t{5}}) {
    for (std::size_t channel = 0; channel < 3; ++channel) image.pixels[pixel * 4 + channel] = 255;
  }
  std::vector<std::uint8_t> out(moonclient::Nv12Bytes(2, 2));
  moonclient::WriteNv12(image, 2, 2, out);
  CHECK(out == std::vector<std::uint8_t>{16, 16, 16, 16, 128, 128});
}

TEST_CASE("Vidéo : le fichier s'arrête sous son plafond, et tout près", "[app][capture]") {
  if (!HasEncoder()) SKIP("pas d'encodeur vidéo sur cette machine");
  auto writer = Mp4Writer::Open(kSmallPlan);
  REQUIRE(writer.has_value());

  constexpr std::uint32_t kMostFrames = 3000;
  std::uint32_t frames = 0;
  bool room_left = true;
  while (room_left && frames < kMostFrames) {
    const auto added =
        writer->Add(Noise(kSmallPlan.width, kSmallPlan.height, frames), frames * 1000U / 30U);
    REQUIRE(added.has_value());
    room_left = *added;
    ++frames;
  }
  CHECK_FALSE(room_left);
  const auto file = writer->Finish();
  REQUIRE(file.has_value());
  CAPTURE(frames, file->size());
  CHECK(LooksLikeMp4(*file));
  CHECK(file->size() <= kSmallPlan.largest_bytes);
  CHECK(file->size() >= kSmallPlan.largest_bytes * 80 / 100);
}

TEST_CASE("Vidéo : une taille impaire est refusée avant d'ouvrir l'encodeur", "[app][capture]") {
  Mp4Plan odd = kSmallPlan;
  odd.width = 321;
  CHECK_FALSE(Mp4Writer::Open(odd).has_value());
}

TEST_CASE("Vidéo : le fil ferme la vidéo quand on l'arrête", "[app][capture]") {
  if (!HasEncoder()) SKIP("pas d'encodeur vidéo sur cette machine");
  moonclient::VideoEncoder encoder(kSmallPlan);
  std::uint32_t taken = 0;
  for (std::uint32_t frame = 0; frame < 20 && !encoder.done(); ++frame) {
    while (!encoder.done() && !encoder.Offer(Noise(320, 240, frame), frame * 33U)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ++taken;
  }
  encoder.Finish();
  const std::vector<std::uint8_t> file = encoder.TakeFile();
  CHECK(encoder.done());
  CHECK(encoder.frames() == taken);
  CHECK(LooksLikeMp4(file));
  // Plus rien n'entre après la fermeture.
  CHECK_FALSE(encoder.Offer(Noise(320, 240, 0), 5000U));
}

TEST_CASE("Vidéo : arrêtée sans une image, elle ne rend aucun fichier", "[app][capture]") {
  moonclient::VideoEncoder encoder(kSmallPlan);
  encoder.Finish();
  CHECK(encoder.TakeFile().empty());
  CHECK(encoder.done());
}

TEST_CASE("Vidéo : abandonnée en cours de route, elle rend la main", "[app][capture]") {
  moonclient::VideoEncoder encoder(kSmallPlan);
  static_cast<void>(encoder.Offer(Noise(320, 240, 1), 0U));
}
