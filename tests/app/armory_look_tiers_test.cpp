// LES PALIERS DE LA COLLECTION, lus dans la table de succès que le dépôt livre :
// leurs seuils, et des textes qui parlent de costumes, le mot du joueur.

#include "items/armory_look_tiers.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/achievement_catalog.h"
#include "ro/vfs/achievement_database.h"

namespace {

// Les seuils des paliers, dans l'ordre des succès de la collection.
constexpr std::array<int, 10> kThresholds = {1, 10, 25, 50, 100, 250, 500, 1000, 2000, 2500};
// Le palier des 250 costumes, dont le serveur a changé le nom.
constexpr std::size_t kCollectorRank = 5;

// La table que le dépôt livre, à deux dossiers au-dessus de cet essai : CMake
// compile chaque source sous son chemin absolu.
[[nodiscard]] ro::vfs::AchievementDatabase ShippedAchievements() {
  const std::filesystem::path repo = std::filesystem::path(__FILE__).parent_path() / ".." / "..";
  std::ifstream shipped(repo / "dist" / "data" / "yaml_files" / "achievements.yml",
                        std::ios::binary);
  REQUIRE(shipped.is_open());
  const std::string text((std::istreambuf_iterator<char>(shipped)),
                         std::istreambuf_iterator<char>());
  auto database = ro::vfs::AchievementDatabase::Parse(text);
  REQUIRE(database.has_value());
  return std::move(*database);
}

[[nodiscard]] bool SaysLook(std::string_view text) {
  return text.find("look") != std::string_view::npos || text.find("Look") != std::string_view::npos;
}

}  // namespace

TEST_CASE("Paliers de la collection : la table livrée les dit en costumes",
          "[app][armory][looks]") {
  const ro::vfs::AchievementDatabase database = ShippedAchievements();
  const ro::vfs::AchievementCatalog catalog = ro::vfs::AchievementCatalog::Of(database);
  const std::vector<moonclient::ArmoryLookTier> tiers =
      moonclient::ArmoryLookTiersOf(&catalog, nullptr, moonclient::kArmoryLookAchievementIds);
  REQUIRE(tiers.size() == kThresholds.size());
  for (std::size_t rank = 0; rank < tiers.size(); ++rank) {
    CHECK(tiers[rank].threshold == kThresholds[rank]);
  }
  CHECK(tiers[kCollectorRank].name == "Collectionneur de costumes");

  for (const std::uint32_t achievement_id : moonclient::kArmoryLookAchievementIds) {
    INFO("succès " << achievement_id);
    const ro::vfs::AchievementInfo* const info = catalog.Find(achievement_id);
    REQUIRE(info != nullptr);
    CHECK_FALSE(SaysLook(info->name));
    CHECK_FALSE(SaysLook(info->summary));
    CHECK_FALSE(SaysLook(info->details));
    REQUIRE(info->objectives.size() == 1);
    CHECK(info->objectives[0].text == "Costumes collectionnés");
  }
}
