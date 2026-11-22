// LES OUTILS D'ÉCRITURE DES QUÊTES, au staff : les balises à coller dans un
// texte du jeu, le delta des PNJ posés, et les lignes du menu d'entité.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/rich_text.h"

#include "quest/quest_npc_delta.h"
#include "quest/quest_npc_node.h"
#include "world/quest_authoring_menu.h"

using moonclient::EntityFamily;
using moonclient::EntityMenuFacts;
using moonclient::EntityVerb;
using moonclient::QuestAuthoringLine;
using moonclient::QuestAuthoringLines;
using moonclient::QuestNpcPlace;
using moonclient::QuestNpcPose;

namespace {

constexpr std::uint32_t kNepenthesClass = 1988;
constexpr std::uint32_t kStrongVine = 7198;
constexpr std::uint32_t kFirstQuest = 2147;
constexpr std::uint32_t kSecondQuest = 2148;
constexpr std::uint32_t kThirdQuest = 2149;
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

[[nodiscard]] QuestNpcPose Pose(std::uint32_t quest_id, std::string title, int cell_x) {
  return QuestNpcPose{
      .quest_id = quest_id,
      .title = std::move(title),
      .place = QuestNpcPlace{
          .sprite = "4_M_ALCHE_D", .map_name = "mid_camp", .cell_x = cell_x, .cell_y = 254}};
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

TEST_CASE("Balises : un objet, son nom entre crochets", "[app][quetes]") {
  CHECK(moonclient::ItemTag("Strong Vine", kStrongVine) ==
        "<ITEM>[Strong Vine]<INFO>7198</INFO></ITEM>");
  // Sans table des items, le nom montré sert.
  CHECK(moonclient::ItemTagOf(kStrongVine, std::nullopt, "Strong Vine") ==
        "<ITEM>[Strong Vine]<INFO>7198</INFO></ITEM>");
}

TEST_CASE("Delta des PNJ : une pose remplace celle de sa quête, l'ordre reste croissant",
          "[app][quetes]") {
  std::vector<QuestNpcPose> poses;
  moonclient::PutQuestNpcPose(poses, Pose(kThirdQuest, "Troisième", 1));
  moonclient::PutQuestNpcPose(poses, Pose(kFirstQuest, "Première", 2));
  moonclient::PutQuestNpcPose(poses, Pose(kThirdQuest, "Troisième", 3));
  REQUIRE(poses.size() == 2);
  CHECK(poses[0].quest_id == kFirstQuest);
  CHECK(poses[1].quest_id == kThirdQuest);
  CHECK(poses[1].place.cell_x == 3);
}

TEST_CASE("Delta des PNJ : le texte se relit tel quel, titre délicat compris", "[app][quetes]") {
  std::vector<QuestNpcPose> poses;
  moonclient::PutQuestNpcPose(poses, Pose(kSecondQuest, "Talk: Terris # le frère", 188));
  moonclient::PutQuestNpcPose(poses, Pose(kFirstQuest, "", 190));
  const std::string text = moonclient::QuestNpcDeltaText(poses);
  // L'en-tête dit comment fusionner.
  CHECK(text.find("apply_quest_npc_delta.py") != std::string::npos);
  const std::vector<QuestNpcPose> read = moonclient::ParseQuestNpcDelta(text);
  REQUIRE(read.size() == 2);
  CHECK(read[0].quest_id == kFirstQuest);
  CHECK(read[0].title.empty());
  CHECK(read[1].title == "Talk: Terris # le frère");
  CHECK(read[1].place.sprite == "4_M_ALCHE_D");
  CHECK(read[1].place.map_name == "mid_camp");
  CHECK(read[1].place.cell_x == 188);
  CHECK(read[1].place.cell_y == 254);
}

TEST_CASE("Delta des PNJ : un texte vidé, illisible ou sans carte ne donne rien", "[app][quetes]") {
  CHECK(moonclient::ParseQuestNpcDelta("version: 1\nquests: {}\n").empty());
  CHECK(moonclient::ParseQuestNpcDelta("quests: [").empty());
  CHECK(moonclient::ParseQuestNpcDelta("quests:\n  2148:\n    npc: {sprite: S, x: 1, y: 2}\n")
            .empty());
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
