// Le menu d'un lien de texte balisé : ce que le clic droit de chaque genre de
// lien arme. ⚠ SANS FENÊTRE : armer ne dessine rien.

#include "ro/ui/rich_link_menu.h"

#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using ro::ui::ArmRichLinkMenu;
using ro::ui::ChatLinkKind;
using ro::ui::LayOutRichText;
using ro::ui::RichLinkMenu;
using ro::ui::RichText;

namespace {

// Un pixel par octet : la mesure ne compte pas ici, seuls les liens comptent.
float ByteWide(std::string_view piece, void* /*owner*/) { return static_cast<float>(piece.size()); }

constexpr ImU32 kDefault = IM_COL32(10, 20, 30, 255);
constexpr float kLineHeight = 10.0F;
constexpr float kNoWrap = 1000.0F;

[[nodiscard]] RichText LayOut(const std::string& line) {
  const std::vector<std::string> lines = {line};
  return LayOutRichText(lines, kDefault, kNoWrap, kLineHeight, &ByteWide, nullptr);
}

}  // namespace

TEST_CASE("menu d'un lien de texte : un objet arme le menu d'un objet", "[ui][rich_link_menu]") {
  const RichText laid = LayOut("Gather <ITEM>Poor Can<INFO>6426</INFO></ITEM> now.");
  RichLinkMenu menu;
  ArmRichLinkMenu(laid, 0, menu);
  CHECK(menu.thing.armed);
  CHECK(menu.thing.kind == ChatLinkKind::kItem);
  CHECK(menu.thing.item_id == 6426);
  CHECK(menu.thing.label == "Poor Can");
  CHECK_FALSE(menu.place_armed);
}

TEST_CASE("menu d'un lien de texte : un monstre arme le menu d'un monstre",
          "[ui][rich_link_menu]") {
  const RichText laid = LayOut("Defeat <MOBL>1988:0:Nepenthes</MOBL> and come back.");
  RichLinkMenu menu;
  ArmRichLinkMenu(laid, 0, menu);
  CHECK(menu.thing.armed);
  CHECK(menu.thing.kind == ChatLinkKind::kMonster);
  CHECK(menu.thing.item_id == 1988);
  CHECK_FALSE(menu.place_armed);
}

TEST_CASE("menu d'un lien de texte : un lieu arme le menu d'un lieu, case comprise",
          "[ui][rich_link_menu]") {
  const RichText laid = LayOut("<NAVI>Prontera<INFO>prontera,116,72</INFO></NAVI>");
  RichLinkMenu menu;
  ArmRichLinkMenu(laid, 0, menu);
  CHECK(menu.place_armed);
  CHECK(menu.place.map == "prontera");
  CHECK(menu.place.x == 116);
  CHECK(menu.place.y == 72);
  CHECK(menu.place_label == "Prontera");
  CHECK_FALSE(menu.thing.armed);
}

TEST_CASE("menu d'un lien de texte : une adresse et un rang hors liens n'arment rien",
          "[ui][rich_link_menu]") {
  const RichText laid = LayOut("voir <URL>ici<INFO>https://exemple.fr</INFO></URL> merci");
  RichLinkMenu menu;
  ArmRichLinkMenu(laid, 0, menu);
  ArmRichLinkMenu(laid, -1, menu);
  ArmRichLinkMenu(laid, 3, menu);
  CHECK_FALSE(menu.thing.armed);
  CHECK_FALSE(menu.place_armed);
}
