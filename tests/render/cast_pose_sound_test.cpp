// Le son de la pose d'incantation : trois chants, et le silence pour le reste.

#include "ro/render/cast_pose_sound.h"

#include <catch2/catch_test_macros.hpp>

using ro::render::CastPoseSound;

TEST_CASE("Pose d'incantation : les trois chants ont leur son, les autres se taisent",
          "[render][cast_pose_sound]") {
  CHECK(CastPoseSound(2352) == "effect\\달빛세레나데.wav");
  CHECK(CastPoseSound(2419) == "effect\\나락의노래.wav");
  CHECK(CastPoseSound(2431) == "effect\\레라드의이슬.wav");
  // Les chants voisins, que la même pose résout sans son.
  CHECK(CastPoseSound(2420).empty());
  CHECK(CastPoseSound(2350).empty());
  CHECK(CastPoseSound(0).empty());
}
