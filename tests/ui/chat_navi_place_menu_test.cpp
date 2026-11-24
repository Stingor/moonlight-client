// LE MENU D'UN LIEU DES TEXTES DU JEU, le `<NAVI>` recopié dans le fil : ses
// entrées selon ce qu'il vise, dans leur ordre.

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/chat_link.h"

#include "ui/chat_link_menu_bench.h"

using chat_link_menu_bench::MenuBench;
using ro::ui::ChatLinkGesture;
using ro::ui::ChatLinkKind;

TEST_CASE("Lieu <NAVI> : un PNJ se rejoint et se cherche sur sa fiche", "[ui][chat][navi]") {
  MenuBench bench;
  bench.kind = ChatLinkKind::kNaviPlace;
  bench.item_id = 0;
  bench.label = "[PNJ: Defaria (Midgard Expedition Camp)]";
  bench.navi = ro::ui::NaviSearchMenuFacts{.bounded = true, .aims_sheet = true};
  bench.Open();
  CHECK(bench.Before("Y aller", "Chercher dans la navigation"));
  CHECK(bench.Before("Chercher dans la navigation", "Voir ce qu'il y a là-bas"));
  CHECK(bench.Before("Voir ce qu'il y a là-bas", "Copier le nom"));
  CHECK(bench.Before("Copier le nom", "Lien dans le chat"));
  CHECK_FALSE(bench.Shows("Téléporter à cet endroit"));
  REQUIRE(bench.Hover("Chercher dans la navigation"));
  bench.Click();
  CHECK(bench.answered.gesture == ChatLinkGesture::kOpenInNavigation);
  CHECK(bench.answered.kind == ChatLinkKind::kNaviPlace);
}

TEST_CASE("Lieu <NAVI> : une case offre au staff de s'y téléporter", "[ui][chat][navi]") {
  MenuBench bench;
  bench.kind = ChatLinkKind::kNaviPlace;
  bench.item_id = 0;
  bench.label = "[Fontaine (Prontera 150,180)]";
  bench.navi = ro::ui::NaviSearchMenuFacts{.bounded = true};
  bench.staff_warp = true;
  bench.Open();
  CHECK(bench.Before("Y aller", "Ouvrir la navigation"));
  CHECK(bench.Before("Copier le nom de la carte", "Téléporter à cet endroit"));
  CHECK(bench.Before("Téléporter à cet endroit", "Copier la balise <NAVI>"));
  REQUIRE(bench.Hover("Y aller"));
  bench.Click();
  CHECK(bench.answered.gesture == ChatLinkGesture::kGoThere);
}

TEST_CASE("Lieu <NAVI> : une recherche n'a pas de destination", "[ui][chat][navi]") {
  MenuBench bench;
  bench.kind = ChatLinkKind::kNaviPlace;
  bench.item_id = 0;
  bench.label = "[Kafra]";
  bench.navi = ro::ui::NaviSearchMenuFacts{.search = true};
  bench.staff_warp = true;
  bench.Open();
  CHECK(bench.Before("Chercher dans la navigation", "Copier le nom"));
  CHECK_FALSE(bench.Shows("Y aller"));
  CHECK_FALSE(bench.Shows("Téléporter à cet endroit"));
  REQUIRE(bench.Hover("Chercher dans la navigation"));
  bench.Click();
  CHECK(bench.answered.gesture == ChatLinkGesture::kDescribe);
}
