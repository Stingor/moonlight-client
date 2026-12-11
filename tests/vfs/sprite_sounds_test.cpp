// Les sons de secours des sprites : ce que la table donne, et ce qu'elle refuse.

#include "ro/vfs/sprite_sounds.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

using ro::vfs::ParseSpriteSounds;
using ro::vfs::SpriteGesture;

TEST_CASE("Sons de secours : chaque geste nommé donne son son, les autres rien",
          "[vfs][sprite_sounds]") {
  const auto table = ParseSpriteSounds(
      "version: 1\n"
      "sprites:\n"
      "  Shinobi: {attack: shinobi_attack.wav, damage: shinobi_damage.wav, die: shinobi_die.WAV}\n"
      "  deviruchi: {stand: deviruchi_stand.wav, move: deviruchi_move.wav}\n");
  REQUIRE(table.has_value());
  CHECK(table->size() == 2);
  CHECK(table->Find("shinobi", SpriteGesture::kAttack) == "shinobi_attack.wav");
  CHECK(table->Find("SHINOBI", SpriteGesture::kDamage) == "shinobi_damage.wav");
  CHECK(table->Find("shinobi", SpriteGesture::kDie) == "shinobi_die.WAV");
  CHECK(table->Find("shinobi", SpriteGesture::kStand).empty());
  CHECK(table->Find("deviruchi", SpriteGesture::kStand) == "deviruchi_stand.wav");
  CHECK(table->Find("deviruchi", SpriteGesture::kMove) == "deviruchi_move.wav");
  CHECK(table->Find("poring", SpriteGesture::kAttack).empty());
}

TEST_CASE("Sons de secours : un nom coréen se rend en octets CP949, comme dans un .act",
          "[vfs][sprite_sounds]") {
  const auto table =
      ParseSpriteSounds("version: 1\nsprites:\n  bacsojin: {die: \"effect\\\\백소진.wav\"}\n");
  REQUIRE(table.has_value());
  const std::string_view sound = table->Find("bacsojin", SpriteGesture::kDie);
  // « 백 » en CP949 : 0xB9 0xE9.
  REQUIRE(sound.size() > 8);
  CHECK(static_cast<unsigned char>(sound[7]) == 0xB9);
  CHECK(static_cast<unsigned char>(sound[8]) == 0xE9);
}

TEST_CASE(
    "Sons de secours : un geste inconnu, un son qui n'en est pas, une autre version sont "
    "refusés",
    "[vfs][sprite_sounds]") {
  CHECK_FALSE(ParseSpriteSounds("version: 1\nsprites:\n  a: {jump: a.wav}\n").has_value());
  CHECK_FALSE(ParseSpriteSounds("version: 1\nsprites:\n  a: {die: a.bmp}\n").has_value());
  CHECK_FALSE(ParseSpriteSounds("version: 1\nsprites:\n  a: a_die.wav\n").has_value());
  CHECK_FALSE(ParseSpriteSounds("version: 2\nsprites: {}\n").has_value());
  CHECK_FALSE(ParseSpriteSounds("version: 1\n").has_value());
  CHECK(ParseSpriteSounds("version: 1\nsprites: {}\n").has_value());
}
