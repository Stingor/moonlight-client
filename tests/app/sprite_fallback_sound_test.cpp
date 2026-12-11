// Le son de secours d'une image : quand il sonne, et quand il se tait.

#include "world/sprite_fallback_sound.h"

#include <catch2/catch_test_macros.hpp>

using moonclient::kActionsPerSpriteGesture;
using moonclient::SpriteFallbackSound;

namespace {

[[nodiscard]] ro::vfs::SpriteSounds ShinobiTable() {
  auto table = ro::vfs::ParseSpriteSounds(
      "version: 1\nsprites:\n"
      "  shinobi: {stand: shinobi_stand.wav, attack: shinobi_attack.wav, die: shinobi_die.wav}\n");
  REQUIRE(table.has_value());
  return std::move(*table);
}

[[nodiscard]] ro::render::ComposedActor Pose(std::size_t action, std::size_t frame,
                                             bool action_sounded = false) {
  ro::render::ComposedActor composed;
  composed.action_index = action;
  composed.frame_index = frame;
  composed.action_sounded = action_sounded;
  return composed;
}

constexpr std::size_t kAttack = 2 * kActionsPerSpriteGesture;
constexpr std::size_t kDie = 4 * kActionsPerSpriteGesture;

}  // namespace

TEST_CASE(
    "Son de secours : la première image d'une action muette sonne, dans toutes les "
    "directions",
    "[app][sprite_sounds]") {
  const ro::vfs::SpriteSounds table = ShinobiTable();
  CHECK(SpriteFallbackSound(table, "SHINOBI", true, Pose(kAttack, 0)) == "shinobi_attack.wav");
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(kAttack + 7, 0)) == "shinobi_attack.wav");
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(kDie + 3, 0)) == "shinobi_die.wav");
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(0, 0)) == "shinobi_stand.wav");
}

TEST_CASE("Son de secours : il se tait ailleurs qu'à la première image, et pour un geste absent",
          "[app][sprite_sounds]") {
  const ro::vfs::SpriteSounds table = ShinobiTable();
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(kAttack, 1)).empty());
  // Le dégât n'a pas de son dans la table.
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(3 * kActionsPerSpriteGesture, 0)).empty());
  // Au-delà des cinq gestes.
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(5 * kActionsPerSpriteGesture, 0)).empty());
  CHECK(SpriteFallbackSound(table, "poring", true, Pose(kAttack, 0)).empty());
}

TEST_CASE("Son de secours : une animation qui a déjà son bruit, ou un joueur, n'en reçoit pas",
          "[app][sprite_sounds]") {
  const ro::vfs::SpriteSounds table = ShinobiTable();
  CHECK(SpriteFallbackSound(table, "shinobi", true, Pose(kAttack, 0, true)).empty());
  CHECK(SpriteFallbackSound(table, "shinobi", false, Pose(kAttack, 0)).empty());
}
