// LE NOM ET L'ICÔNE QUE LE JOUEUR DONNE À SES COFFRES.
//
// 🔴 CE QUE CE BANC TIENT : les deux réglages d'un même coffre ne se marchent
// pas dessus — renommer ne perd pas l'icône, décorer ne perd pas le nom —, et
// un coffre qui n'a plus rien à dire SORT de la table plutôt que d'y laisser une
// entrée vide. Sans cela, le fichier grossirait d'un coffre à chaque essai de
// renommage abandonné.

#include "items/storage_tab_names.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "support/temp_directory.h"

using moonclient::StorageTabName;
using moonclient::StorageTabNames;
using ro::test_support::TempDirectory;
using ro::ui::StorageShelfOwnLook;

TEST_CASE("Onglets du coffre : le nom et l'icône se posent chacun de leur côté", "[app][coffre]") {
  StorageTabNames names;
  names.Name(3, "Consommables");
  REQUIRE(names.Of(3) != nullptr);
  CHECK(names.Of(3)->name == "Consommables");
  CHECK(names.Of(3)->icon_item_id == 0);

  // ⚠ DÉCORER NE PERD PAS LE NOM : ce sont deux gestes, et le joueur en fait un
  // puis l'autre.
  names.Decorate(3, 501);
  CHECK(names.Of(3)->name == "Consommables");
  CHECK(names.Of(3)->icon_item_id == 501);

  // ⚠ ET RENOMMER NE PERD PAS L'ICÔNE.
  names.Name(3, "Potions");
  CHECK(names.Of(3)->name == "Potions");
  CHECK(names.Of(3)->icon_item_id == 501);
}

TEST_CASE("Onglets du coffre : un nom vide rend celui du serveur", "[app][coffre]") {
  // 🔴 C'EST AINSI QU'ON ANNULE, et c'est pour cela qu'il n'y a pas de bouton
  // « effacer » : on vide le champ. Mais l'icône, elle, reste — elle n'a rien
  // demandé.
  StorageTabNames names;
  names.Name(1, "Cartes");
  names.Decorate(1, 4001);
  names.Name(1, "");
  REQUIRE(names.Of(1) != nullptr);
  CHECK(names.Of(1)->name.empty());
  CHECK(names.Of(1)->icon_item_id == 4001);
}

TEST_CASE("Onglets du coffre : ce qui ne dit plus rien sort de la table", "[app][coffre]") {
  // ⚠ SANS CELA le fichier garderait une entrée par essai de renommage
  // abandonné, et il se relit à la main.
  StorageTabNames names;
  names.Name(2, "Forge");
  names.Decorate(2, 999);
  REQUIRE_FALSE(names.empty());

  names.Name(2, "");
  CHECK_FALSE(names.empty());  // l'icône parle encore
  names.Decorate(2, 0);
  CHECK(names.empty());
  CHECK(names.Of(2) == nullptr);
}

TEST_CASE("Onglets du coffre : un nom démesuré se borne", "[app][coffre]") {
  // ⚠ IL PEUT VENIR D'UN FICHIER CORRIGÉ À LA MAIN, pas seulement du champ de
  // saisie : un nom sans fin chasserait les boutons voisins hors de la fenêtre.
  StorageTabNames names;
  names.Name(0, std::string(200, 'x'));
  REQUIRE(names.Of(0) != nullptr);
  CHECK(names.Of(0)->name.size() <= 23);

  names.Put(4, StorageTabName{.name = std::string(200, 'y'), .icon_item_id = 7});
  REQUIRE(names.Of(4) != nullptr);
  CHECK(names.Of(4)->name.size() <= 23);
  CHECK(names.Of(4)->icon_item_id == 7);
}

TEST_CASE("Onglets du coffre : la table reste dans l'ordre des numéros", "[app][coffre]") {
  // Le fichier se relit et se corrige à la main : un ordre qui change à chaque
  // écriture rendrait le diff illisible.
  StorageTabNames names;
  names.Name(7, "Sept");
  names.Name(1, "Un");
  names.Name(4, "Quatre");
  std::vector<int> seen;
  for (const auto& [storage_id, told] : names.all()) {
    seen.push_back(static_cast<int>(storage_id));
  }
  CHECK(seen == std::vector<int>{1, 4, 7});
}

TEST_CASE("Onglets du coffre : l'allure se pose sans toucher au nom ni à l'icône",
          "[app][coffre]") {
  StorageTabNames names;
  names.Name(2, "Potions");
  names.Decorate(2, 501);
  names.Restyle(2, StorageShelfOwnLook{.open_tint = 0xFF0000FFU, .size_percent = 180});
  REQUIRE(names.Of(2) != nullptr);
  CHECK(names.Of(2)->name == "Potions");
  CHECK(names.Of(2)->icon_item_id == 501);
  CHECK(names.Of(2)->look.open_tint == 0xFF0000FFU);
  CHECK_FALSE(names.Of(2)->look.shut_tint.has_value());
  CHECK(names.Of(2)->look.size_percent == 180);

  // ⚠ ET RENOMMER NE PERD PAS L'ALLURE.
  names.Name(2, "Cartes");
  CHECK(names.Of(2)->look.size_percent == 180);
}

TEST_CASE("Onglets du coffre : une allure seule garde l'onglet, vide elle le rend",
          "[app][coffre]") {
  // 🔴 UN ONGLET QUI N'A QUE SA TAILLE parle encore : il reste dans la table.
  // Rendu au réglage commun, il n'a plus rien à dire et en sort.
  StorageTabNames names;
  names.Restyle(5, StorageShelfOwnLook{.shut_tint = 0x80FFFFFFU});
  REQUIRE(names.Of(5) != nullptr);
  names.Restyle(5, {});
  CHECK(names.Of(5) == nullptr);
  CHECK(names.empty());
}

TEST_CASE("Onglets du coffre : une taille hors bornes se borne", "[app][coffre]") {
  StorageTabNames names;
  names.Restyle(1, StorageShelfOwnLook{.size_percent = 9000});
  CHECK(names.Of(1)->look.size_percent == ro::ui::kShelfTabMostPercent);
  names.Put(3, StorageTabName{.look = {.size_percent = 10}});
  CHECK(names.Of(3)->look.size_percent == ro::ui::kShelfTabLeastPercent);
}

TEST_CASE("Onglets du coffre : l'allure survit au fichier, et seulement ce qui est dit",
          "[app][coffre]") {
  const TempDirectory folder;
  StorageTabNames written;
  written.Name(0, "Vrac");
  written.Restyle(0, StorageShelfOwnLook{.open_tint = 0xFF00FF00U, .shut_tint = 0x40102030U});
  written.Restyle(3, StorageShelfOwnLook{.size_percent = 150});
  REQUIRE(moonclient::SaveStorageTabNames(folder.path(), written));

  StorageTabNames read;
  moonclient::LoadStorageTabNames(folder.path(), read);
  REQUIRE(read.Of(0) != nullptr);
  CHECK(read.Of(0)->name == "Vrac");
  CHECK(read.Of(0)->look.open_tint == 0xFF00FF00U);
  CHECK(read.Of(0)->look.shut_tint == 0x40102030U);
  // ⚠ CE QUI N'A PAS ÉTÉ DIT RESTE ABSENT : relu comme 0, l'onglet prendrait
  // la taille la plus petite au lieu de suivre le réglage commun.
  CHECK_FALSE(read.Of(0)->look.size_percent.has_value());
  REQUIRE(read.Of(3) != nullptr);
  CHECK(read.Of(3)->look.size_percent == 150);
  CHECK_FALSE(read.Of(3)->look.open_tint.has_value());
}

TEST_CASE("Onglets du coffre : une valeur illisible suit le réglage commun", "[app][coffre]") {
  // Le fichier se corrige à la main : « rouge » n'est pas une teinte, et le
  // reste de l'onglet ne doit pas se perdre pour autant.
  const TempDirectory folder;
  folder.WriteText(
      std::filesystem::path(moonclient::kSaveFolder) / moonclient::kStorageTabNamesFileName,
      "tabs:\n  - {shelf: 2, name: Forge, open_tint: rouge, size_percent: 200}\n");
  StorageTabNames read;
  moonclient::LoadStorageTabNames(folder.path(), read);
  REQUIRE(read.Of(2) != nullptr);
  CHECK(read.Of(2)->name == "Forge");
  CHECK_FALSE(read.Of(2)->look.open_tint.has_value());
  CHECK(read.Of(2)->look.size_percent == 200);
}
