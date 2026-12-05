#include "items/armory_piece_views.h"

#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/server_db.h"

namespace {

constexpr std::uint32_t kDagger = 1201;
constexpr std::uint32_t kKatar = 1250;
constexpr std::uint32_t kUnknown = 9999;

}  // namespace

TEST_CASE("Armurerie : les deux mains se lisent dans la base, pas dans le masque du porteur",
          "[app][armory]") {
  // Une dague tenue par un métier à deux armes : le serveur lui envoie les deux
  // mains, sa fiche n'en déclare qu'une. La règle ne lit que la fiche.
  const ro::vfs::ServerDb unread;
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&unread, kKatar));
  CHECK_FALSE(moonclient::ArmoryTwoHanded(nullptr, kKatar));
  const ro::vfs::ServerDb db =
      ro::vfs::ServerDb::Known({{.item_id = kDagger, .locations = {"Right_Hand"}},
                                {.item_id = kKatar, .locations = {"Both_Hand"}}},
                               {}, {});
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&db, kDagger));
  CHECK(moonclient::ArmoryTwoHanded(&db, kKatar));
  CHECK_FALSE(moonclient::ArmoryTwoHanded(&db, kUnknown));
}
