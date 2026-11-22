// LES OUTILS D'ÉCRITURE DES QUÊTES, au staff : les balises à coller dans un
// texte du jeu, et les lignes du menu d'entité. Le delta : `quest_delta_test.cpp`.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/rich_text.h"

#include "quest/quest_npc_node.h"
#include "world/quest_authoring_menu.h"

using moonclient::EntityFamily;
using moonclient::EntityMenuFacts;
using moonclient::EntityVerb;
using moonclient::QuestAuthoringLine;
using moonclient::QuestAuthoringLines;

namespace {

constexpr std::uint32_t kNepenthesClass = 1988;
constexpr std::uint32_t kStrongVine = 7198;
constexpr std::uint32_t kSecondQuest = 2148;
constexpr std::uint32_t kGroundItemId = 110500;

[[nodiscard]] const QuestAuthoringLine* LineOf(const std::vector<QuestAuthoringLine>& lines,
                                               EntityVerb verb) {
  for (const QuestAuthoringLine& line : lines) {
    if (line.verb == verb) {
      return &line;
    }
  }
  return nullptr;
}

}  // namespace

TEST_CASE("Balises : un PNJ guide vers sa case, sous sa partie visible", "[app][quetes]") {
  CHECK(moonclient::NpcNaviTag("Monster Scholar#ep13", "mid_camp", 188, 254) ==
        "<NAVI>Monster Scholar<INFO>mid_camp,188,254,2,101,0</INFO></NAVI>");
  // Le texte balisé du jeu relit le lieu : le PNJ de la case.
  const std::optional<ro::ui::RichPlace> place = ro::ui::ReadRichPlace("mid_camp,188,254,2,101,0");
  REQUIRE(place.has_value());
  CHECK(place->target == ro::ui::RichPlaceTarget::kNpc);
  CHECK_FALSE(place->open_window);
}

TEST_CASE("Balises : un monstre guide vers ses apparitions, par sa classe", "[app][quetes]") {
  CHECK(moonclient::MonsterNaviTag("Nepenthes", "mid_fild01", 120, 80, kNepenthesClass) ==
        "<NAVI>Nepenthes<INFO>mid_fild01,120,80,3,101,1,1988</INFO></NAVI>");
  const std::optional<ro::ui::RichPlace> place =
      ro::ui::ReadRichPlace("mid_fild01,120,80,3,101,1,1988");
  REQUIRE(place.has_value());
  CHECK(place->target == ro::ui::RichPlaceTarget::kMonster);
  CHECK(place->monster_class == kNepenthesClass);
}

TEST_CASE("Balises : une carte entière, ou une case, sous le nom lisible", "[app][quetes]") {
  CHECK(moonclient::PlaceNaviTag("Manuk Field", "man_fild03", 0, 0) ==
        "<NAVI>Manuk Field<INFO>man_fild03,0,0,1,101,0</INFO></NAVI>");
  const std::optional<ro::ui::RichPlace> map = ro::ui::ReadRichPlace("man_fild03,0,0,1,101,0");
  REQUIRE(map.has_value());
  CHECK(map->target == ro::ui::RichPlaceTarget::kMap);
  CHECK(moonclient::PlaceNaviTag("Prontera", "prontera", 150, 180) ==
        "<NAVI>Prontera<INFO>prontera,150,180,0,101,0</INFO></NAVI>");
  const std::optional<ro::ui::RichPlace> cell = ro::ui::ReadRichPlace("prontera,150,180,0,101,0");
  REQUIRE(cell.has_value());
  CHECK(cell->target == ro::ui::RichPlaceTarget::kCell);
  // Sans nom lisible, le nom interne se lit.
  CHECK(moonclient::PlaceNaviTag("", "man_fild03", 0, 0) ==
        "<NAVI>man_fild03<INFO>man_fild03,0,0,1,101,0</INFO></NAVI>");
}

TEST_CASE("Balises : un monstre se cherche dans la navigation", "[app][quetes]") {
  const std::string tag = moonclient::MonsterSearchNaviTag("Tatacho");
  CHECK(tag == "<NAVI>Tatacho<INFO>Tatacho,0,0,3,-222</INFO></NAVI>");
  const std::optional<ro::ui::RichPlace> search = ro::ui::ReadRichPlace("Tatacho,0,0,3,-222");
  REQUIRE(search.has_value());
  CHECK(search->search);
  CHECK(search->search_shows == ro::ui::RichPlaceSearch::kMonsters);
  CHECK(search->map == "Tatacho");
  // Une virgule couperait la charge : elle quitte le terme, pas le nom lu.
  CHECK(moonclient::MonsterSearchNaviTag("Orc, Lord") ==
        "<NAVI>Orc, Lord<INFO>Orc Lord,0,0,3,-222</INFO></NAVI>");
}

TEST_CASE("Balises : un objet, son nom entre crochets", "[app][quetes]") {
  CHECK(moonclient::ItemTag("Strong Vine", kStrongVine) ==
        "<ITEM>[Strong Vine]<INFO>7198</INFO></ITEM>");
  // Sans table des items, le nom montré sert.
  CHECK(moonclient::ItemTagOf(kStrongVine, std::nullopt, "Strong Vine") ==
        "<ITEM>[Strong Vine]<INFO>7198</INFO></ITEM>");
}

TEST_CASE("Menu : un PNJ a ses trois outils, la pose grisée sans quête choisie", "[app][quetes]") {
  EntityMenuFacts facts;
  facts.family = EntityFamily::kNpc;
  std::vector<QuestAuthoringLine> lines = QuestAuthoringLines(facts);
  REQUIRE(lines.size() == 3);
  CHECK(lines[0].verb == EntityVerb::kCopyNaviTag);
  CHECK(lines[1].verb == EntityVerb::kCopyQuestNpcNode);
  CHECK(lines[2].verb == EntityVerb::kPoseQuestNpc);
  CHECK(lines[2].refusal != nullptr);

  facts.chosen_quest_id = kSecondQuest;
  facts.chosen_quest_title = "Attitude to the New World";
  lines = QuestAuthoringLines(facts);
  const QuestAuthoringLine* pose = LineOf(lines, EntityVerb::kPoseQuestNpc);
  REQUIRE(pose != nullptr);
  CHECK(pose->refusal == nullptr);
  CHECK(pose->label.find("Attitude to the New World") != std::string::npos);
}

TEST_CASE("Menu : un monstre a sa balise, un objet au sol la sienne", "[app][quetes]") {
  EntityMenuFacts facts;
  facts.family = EntityFamily::kMonster;
  std::vector<QuestAuthoringLine> lines = QuestAuthoringLines(facts);
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].verb == EntityVerb::kCopyNaviTag);

  facts.family = EntityFamily::kGroundItem;
  facts.id = kGroundItemId;
  CHECK(QuestAuthoringLines(facts).empty());
  facts.item_id = kStrongVine;
  lines = QuestAuthoringLines(facts);
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].verb == EntityVerb::kCopyItemTag);

  facts.family = EntityFamily::kPlayer;
  CHECK(QuestAuthoringLines(facts).empty());
}
