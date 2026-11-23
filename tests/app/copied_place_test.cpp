// LE LIEU D'UN TEXTE COPIÉ : celui qu'un `<NAVI>` ou un `<NAVIL>` désigne, que
// l'historique du presse-papiers offre de rejoindre ou, au staff, de s'y
// téléporter.

#include "chat/copied_place.h"

#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

using moonclient::CopiedPlaceLabel;
using moonclient::ReadCopiedPlace;
using moonclient::WarpPlaceOf;

TEST_CASE("Lieu copié : un <NAVI> donne sa carte et sa case", "[app][chat][navi]") {
  const std::optional<ro::ui::RichPlace> place =
      ReadCopiedPlace("<NAVI>Marian<INFO>prontera,150,180,0,000,0</INFO></NAVI>");
  REQUIRE(place.has_value());
  CHECK(place->map == "prontera");
  CHECK(place->x == 150);
  CHECK(place->y == 180);
  CHECK(CopiedPlaceLabel(*place) == "prontera 150,180");
  const moonclient::PlaceLink warp = WarpPlaceOf(*place);
  CHECK(warp.map == "prontera");
  CHECK(warp.x == 150);
  CHECK(warp.y == 180);
}

TEST_CASE("Lieu copié : un <NAVIL> guide sans ouvrir la fenêtre", "[app][chat][navi]") {
  const std::string shared =
      "voir " + moonclient::BuildPlaceLink({.map = "geffen", .x = 120, .y = 60}) + " ici";
  const std::optional<ro::ui::RichPlace> place = ReadCopiedPlace(shared);
  REQUIRE(place.has_value());
  CHECK(place->map == "geffen");
  CHECK(place->x == 120);
  CHECK(place->y == 60);
  CHECK(place->target == ro::ui::RichPlaceTarget::kCell);
  CHECK_FALSE(place->open_window);
}

TEST_CASE("Lieu copié : une carte entière se téléporte sans case", "[app][chat][navi]") {
  const std::optional<ro::ui::RichPlace> whole =
      ReadCopiedPlace(moonclient::BuildPlaceLink({.map = "payon"}));
  REQUIRE(whole.has_value());
  CHECK(whole->target == ro::ui::RichPlaceTarget::kMap);
  CHECK(CopiedPlaceLabel(*whole) == "payon");
  CHECK(WarpPlaceOf(*whole).x == 0);

  // Une carte visée par le 4ᵉ champ garde sa case dans la balise, pas au `@warp`.
  const std::optional<ro::ui::RichPlace> map =
      ReadCopiedPlace("<NAVI>Morroc<INFO>morocc,156,93,1,000,0</INFO></NAVI>");
  REQUIRE(map.has_value());
  CHECK(map->target == ro::ui::RichPlaceTarget::kMap);
  CHECK(WarpPlaceOf(*map).x == 0);
  CHECK(WarpPlaceOf(*map).y == 0);
}

TEST_CASE("Lieu copié : la première balise du texte gagne", "[app][chat][navi]") {
  const std::string both = moonclient::BuildPlaceLink({.map = "geffen", .x = 1, .y = 2}) +
                           "<NAVI>X<INFO>prontera,150,180</INFO></NAVI>";
  const std::optional<ro::ui::RichPlace> place = ReadCopiedPlace(both);
  REQUIRE(place.has_value());
  CHECK(place->map == "geffen");
}

TEST_CASE("Lieu copié : une recherche ou une balise cassée n'est pas un lieu",
          "[app][chat][navi]") {
  CHECK_FALSE(ReadCopiedPlace("Poring").has_value());
  CHECK_FALSE(ReadCopiedPlace("<NAVI>Kafra<INFO>prontera,150</INFO></NAVI>").has_value());
  CHECK_FALSE(ReadCopiedPlace("<NAVI>Kafra<INFO>prontera,150,180").has_value());
  CHECK_FALSE(ReadCopiedPlace("<NAVI>Poring<INFO>poring,0,0,0,-222,0</INFO></NAVI>").has_value());
}

TEST_CASE("Lieu copié : un <MOBL> donne son monstre", "[app][chat][navi]") {
  const std::optional<moonclient::MonsterLink> monster =
      moonclient::ReadCopiedMonster("vu <MOBL>1038:2:Osiris</MOBL> ici");
  REQUIRE(monster.has_value());
  CHECK(monster->monster_id == 1038);
  CHECK(monster->rank == moonclient::kMonsterRankMvp);
  CHECK(monster->name == "Osiris");
  CHECK_FALSE(moonclient::ReadCopiedMonster("Osiris").has_value());
}

TEST_CASE("Lieu copié : un item se lit sous ses deux balises", "[app][chat][navi]") {
  const std::optional<ro::vfs::ItemLink> plain =
      moonclient::ReadCopiedItem("<ITEM>[Jellopy]<INFO>909</INFO></ITEM>");
  REQUIRE(plain.has_value());
  CHECK(plain->item_id == 909);
  CHECK(moonclient::CopiedItemShownName("<ITEM>[Jellopy]<INFO>909</INFO></ITEM>") == "Jellopy");

  ro::vfs::ItemLink sword{.item_id = 1101, .refine_level = 7};
  const std::string wire = "vu " + ro::vfs::BuildItemLink(sword, 4) + " ici";
  const std::optional<ro::vfs::ItemLink> full = moonclient::ReadCopiedItem(wire);
  REQUIRE(full.has_value());
  CHECK(full->item_id == 1101);
  CHECK(full->refine_level == 7);
  CHECK(moonclient::CopiedItemShownName(wire).empty());

  CHECK_FALSE(moonclient::ReadCopiedItem("Jellopy").has_value());
  CHECK_FALSE(moonclient::ReadCopiedItem("<ITEM>[Jellopy]<INFO>0</INFO></ITEM>").has_value());
}
