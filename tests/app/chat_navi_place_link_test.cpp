// LE LIEU DES TEXTES DU JEU, `<NAVI>texte<INFO>carte,x,y,…</INFO></NAVI>`,
// recopié dans la conversation : lecture, libellés, et ce que son menu sait.

#include "chat/chat_navi_place_link.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/map_display_names.h"

using moonclient::FindNaviPlaceLink;
using moonclient::NaviPlaceFactsOf;
using moonclient::NaviPlaceLink;
using moonclient::NaviPlaceLinkLabel;
using moonclient::NaviPlaceName;
using moonclient::ParseNaviPlaceLink;
using ro::ui::RichPlaceTarget;

namespace {

[[nodiscard]] ro::vfs::MapDisplayNames Names() {
  auto names = ro::vfs::MapDisplayNames::Parse(
      "version: 1\nmaps:\n  prontera:\n    name: Prontera\n  mid_camp:\n"
      "    name: Midgard Expedition Camp\n");
  REQUIRE(names.has_value());
  return std::move(*names);
}

[[nodiscard]] NaviPlaceLink Read(std::string_view text) {
  NaviPlaceLink link;
  std::size_t after = 0;
  REQUIRE(ParseNaviPlaceLink(text, &link, &after));
  CHECK(after == text.size());
  return link;
}

}  // namespace

TEST_CASE("Lieu <NAVI> : le PNJ d'une description se lit tel qu'il a voyagé", "[app][lien][navi]") {
  constexpr std::string_view kWire = "<NAVI>Defaria<INFO>mid_camp,256,272,2,101,0</INFO></NAVI>";
  const NaviPlaceLink link = Read(kWire);
  CHECK(link.text == "Defaria");
  CHECK(link.wire == kWire);
  CHECK(link.place.map == "mid_camp");
  CHECK(link.place.x == 256);
  CHECK(link.place.y == 272);
  CHECK(link.place.target == RichPlaceTarget::kNpc);
  CHECK_FALSE(link.place.open_window);
  CHECK_FALSE(link.place.search);

  const ro::vfs::MapDisplayNames names = Names();
  CHECK(NaviPlaceLinkLabel(link, &names) == "[PNJ: Defaria (Midgard Expedition Camp)]");
  const ro::ui::NaviSearchMenuFacts facts = NaviPlaceFactsOf(link);
  CHECK(facts.aims_sheet);
  CHECK(facts.bounded);
  CHECK_FALSE(facts.search);
}

TEST_CASE("Lieu <NAVI> : chaque cible a son libellé", "[app][lien][navi]") {
  const ro::vfs::MapDisplayNames names = Names();
  SECTION("une case nomme l'auteur et la case") {
    const NaviPlaceLink link = Read("<NAVI>Fontaine<INFO>prontera,150,180,0</INFO></NAVI>");
    CHECK(link.place.target == RichPlaceTarget::kCell);
    CHECK(NaviPlaceLinkLabel(link, &names) == "[Fontaine (Prontera 150,180)]");
    CHECK_FALSE(NaviPlaceFactsOf(link).aims_sheet);
  }
  SECTION("une case sans texte se montre comme un lieu partagé") {
    const NaviPlaceLink link = Read("<NAVI><INFO>prontera,150,180,0</INFO></NAVI>");
    CHECK(NaviPlaceLinkLabel(link, &names) == "[Prontera 150,180]");
    CHECK(NaviPlaceName(link) == "prontera");
  }
  SECTION("une carte se nomme par elle-même") {
    const NaviPlaceLink link = Read("<NAVI>Prontera<INFO>prontera,0,0,1</INFO></NAVI>");
    CHECK(link.place.target == RichPlaceTarget::kMap);
    CHECK(NaviPlaceLinkLabel(link, &names) == "[Carte: Prontera]");
  }
  SECTION("un monstre se nomme avec sa carte") {
    const NaviPlaceLink link = Read("<NAVI>Poring<INFO>prontera,0,0,3,101,1,1002</INFO></NAVI>");
    CHECK(link.place.target == RichPlaceTarget::kMonster);
    CHECK(NaviPlaceLinkLabel(link, &names) == "[Monstre: Poring (Prontera)]");
    CHECK(NaviPlaceFactsOf(link).aims_sheet);
  }
  SECTION("une recherche n'a que son terme") {
    const NaviPlaceLink link = Read("<NAVI>Kafra<INFO>Kafra,0,0,2,-222</INFO></NAVI>");
    CHECK(link.place.search);
    CHECK(NaviPlaceLinkLabel(link, &names) == "[Kafra]");
    const ro::ui::NaviSearchMenuFacts facts = NaviPlaceFactsOf(link);
    CHECK(facts.search);
    CHECK_FALSE(facts.bounded);
    CHECK_FALSE(facts.aims_sheet);
  }
}

TEST_CASE("Lieu <NAVI> : ce qui n'en est pas un reste du texte", "[app][lien][navi]") {
  NaviPlaceLink link;
  std::size_t after = 0;
  // Sans charge, sans fermante, ou d'une charge illisible : l'ouvrante seule
  // est sautée.
  for (const std::string_view text :
       {std::string_view("<NAVI>Defaria</NAVI>"),
        std::string_view("<NAVI>Defaria<INFO>mid_camp,256,272"),
        std::string_view("<NAVI>Defaria<INFO>mid_camp</INFO></NAVI>")}) {
    CHECK_FALSE(ParseNaviPlaceLink(text, &link, &after));
    CHECK(after == std::string_view("<NAVI>").size());
  }
  // ⚠ UN `<NAVIL>` N'EST PAS CETTE BALISE.
  CHECK(FindNaviPlaceLink("<NAVIL>prontera1234</NAVIL>", 0) == std::string_view::npos);
  CHECK(FindNaviPlaceLink("vois <NAVI>x<INFO>prontera,1,1</INFO></NAVI>", 0) == 5);
}
