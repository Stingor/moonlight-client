// LA PRISE DE SON : elle ne copie qu'en écoute, garde l'ordre, et jette plutôt
// que d'attendre ou d'allouer.

#include "ro/audio/sound_tap.h"

#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace {

constexpr int kRate = 48000;
constexpr int kStereo = 2;

}  // namespace

TEST_CASE("prise de son : rien n'est copié hors de l'écoute", "[audio][capture]") {
  ro::audio::SoundTap tap;
  tap.SetFormat(kStereo, kRate);
  const std::vector<float> block = {0.5F, -0.5F};
  tap.Feed(block, kStereo, kRate);
  CHECK(tap.Drain().samples.empty());

  tap.Begin(1);
  tap.Feed(block, kStereo, kRate);
  tap.End();
  tap.Feed(block, kStereo, kRate);
  const ro::audio::HeardSound heard = tap.Drain();
  CHECK(heard.samples == block);
  CHECK(heard.channels == kStereo);
  CHECK(heard.rate_hz == kRate);
}

TEST_CASE("prise de son : les blocs se suivent, et un relevé vide la prise", "[audio][capture]") {
  ro::audio::SoundTap tap;
  tap.SetFormat(kStereo, kRate);
  tap.Begin(1);
  tap.Feed(std::vector<float>{1.0F, 2.0F}, kStereo, kRate);
  tap.Feed(std::vector<float>{3.0F, 4.0F}, kStereo, kRate);
  CHECK(tap.Drain().samples == std::vector<float>{1.0F, 2.0F, 3.0F, 4.0F});
  CHECK(tap.Drain().samples.empty());
}

TEST_CASE("prise de son : pleine, elle jette et le compte", "[audio][capture]") {
  // 🔴 LE FIL AUDIO NE DOIT PAS ALLOUER : au-delà de ce qui a été réservé, le
  // bloc se perd au lieu de faire grandir le tampon.
  ro::audio::SoundTap tap;
  tap.SetFormat(kStereo, 2);
  tap.Begin(1);
  tap.Feed(std::vector<float>{1.0F, 2.0F, 3.0F, 4.0F}, kStereo, 2);
  tap.Feed(std::vector<float>{5.0F, 6.0F}, kStereo, 2);
  const ro::audio::HeardSound heard = tap.Drain();
  CHECK(heard.samples.size() == 4);
  CHECK(heard.dropped == 2);
}

TEST_CASE("prise de son : un mélange d'un autre format est refusé", "[audio][capture]") {
  // Le périphérique a changé sous la vidéo : ses blocs ne se liraient pas au
  // bon rythme.
  ro::audio::SoundTap tap;
  tap.SetFormat(kStereo, kRate);
  tap.Begin(1);
  tap.Feed(std::vector<float>{1.0F}, 1, kRate);
  tap.Feed(std::vector<float>{1.0F, 1.0F}, kStereo, kRate / 2);
  const ro::audio::HeardSound heard = tap.Drain();
  CHECK(heard.samples.empty());
  CHECK(heard.dropped == 3);
}
