// LE NOM D'UN COSTUME SANS SON PRÉFIXE, tel que l'album de l'armurerie et la
// boutique le montrent : les deux formes de la table, « Costume » et
// « Costume: », se retirent ; un nom qui n'est que le préfixe, ou qui ne fait
// que le contenir, reste entier. Et dans la table que le dépôt livre, aucun
// nom retiré ne commence encore par un préfixe de costume.

#include "items/costume_name.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/item_table.h"

#include "items/armory_look_views.h"
#include "items/armory_piece_views.h"

using moonclient::WithoutCostumePrefix;

namespace {

// La table que le dépôt livre, à deux dossiers au-dessus de cet essai : CMake
// compile chaque source sous son chemin absolu.
[[nodiscard]] ro::vfs::ItemTable ShippedItems() {
  const std::filesystem::path repo = std::filesystem::path(__FILE__).parent_path() / ".." / "..";
  std::ifstream shipped(repo / "dist" / "data" / "yaml_files" / "item_info.yml", std::ios::binary);
  REQUIRE(shipped.is_open());
  const std::string text((std::istreambuf_iterator<char>(shipped)),
                         std::istreambuf_iterator<char>());
  auto items = ro::vfs::ParseItemTable(text);
  REQUIRE(items.has_value());
  return std::move(*items);
}

// Le nom commence-t-il par le mot « Costume » suivi d'une espace ou d'un
// deux-points — un préfixe que l'écran n'a pas à redire ?
[[nodiscard]] bool StartsLikeCostume(std::string_view name) {
  constexpr std::string_view kWord = "Costume";
  return name.size() > kWord.size() && name.starts_with(kWord) &&
         (name[kWord.size()] == ' ' || name[kWord.size()] == ':');
}

}  // namespace

TEST_CASE("Costume : le préfixe se retire sous ses deux formes", "[app][armory]") {
  CHECK(WithoutCostumePrefix("Costume Angel Veil") == "Angel Veil");
  CHECK(WithoutCostumePrefix("Costume: Walking Poring") == "Walking Poring");
  CHECK(WithoutCostumePrefix("Costume: Black Shiba Inu") == "Black Shiba Inu");
  // Un nom qui n'est que le préfixe reste entier : il n'en resterait rien.
  CHECK(WithoutCostumePrefix("Costume ") == "Costume ");
  CHECK(WithoutCostumePrefix("Costume: ") == "Costume: ");
  // Le mot ailleurs qu'en tête, ou collé à la suite, n'est pas un préfixe.
  CHECK(WithoutCostumePrefix("CostumeBox1") == "CostumeBox1");
  CHECK(WithoutCostumePrefix("Rental Costume Smiley Eyes") == "Rental Costume Smiley Eyes");
  CHECK(WithoutCostumePrefix("Angel Veil") == "Angel Veil");
  CHECK(WithoutCostumePrefix("") == "");
}

TEST_CASE("Costume : l'album nomme un costume sans préfixe, sous ses deux formes",
          "[app][armory]") {
  const ro::vfs::ItemTable items = ShippedItems();
  const moonclient::ArmoryTables tables{.items = &items};
  // Deux costumes que la table écrit « Costume: … ».
  constexpr std::uint32_t kWalkingPoring = 31305;
  constexpr std::uint32_t kBlackShibaInu = 410108;
  // Un costume que la table écrit « Costume … ».
  constexpr std::uint32_t kAngelVeil = 5915;
  CHECK(moonclient::ArmoryLookName(kWalkingPoring, tables) == "Walking Poring");
  CHECK(moonclient::ArmoryLookName(kBlackShibaInu, tables) == "Black Shiba Inu");
  CHECK(moonclient::ArmoryLookName(kAngelVeil, tables) == "Angel Veil");
  // Un costume propre à Moonlight, dont le nom suit la même forme.
  constexpr std::uint32_t kAutumnPiece = 400504;
  CHECK(moonclient::ArmoryLookName(kAutumnPiece, tables) == "Autumn Piece");
}

TEST_CASE("Costume : aucun nom de la table livrée ne garde un préfixe de costume",
          "[app][armory]") {
  const ro::vfs::ItemTable items = ShippedItems();
  REQUIRE_FALSE(items.empty());
  for (const auto& [item_id, entry] : items.entries()) {
    INFO("objet " << item_id << " : " << entry.name);
    CHECK_FALSE(StartsLikeCostume(WithoutCostumePrefix(entry.name)));
  }
}
