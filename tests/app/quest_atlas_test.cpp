// L'ATLAS DES QUÊTES : ses régions dans l'ordre du fichier, les étapes et les
// chasses d'une quête, la recherche par étape, les entrées mal formées, et le
// fichier livré avec le client.

#include "quest/quest_atlas.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

using moonclient::QuestAtlas;

namespace {

constexpr const char* kSample = R"(version: 1
regions:
  "payon": "Payon Town"
  "instances": ""
quests:
  7012:
    region: "payon"
    giver: {name: "Rayan Moore", map: "pay_in01", x: 68, y: 185}
    steps: [7012, 7013, 7015]
    hunts:
      7013: [[1002, 20, "Poring"], [1031, 5, "Poporing"]]
  7100:
    region: "instances"
    steps: [7100]
  7200:
    region: "mid_camp"
    steps: [7200]
  7300:
    region: "payon"
    steps: [7301]
  7400: "pas une table"
)";

}  // namespace

TEST_CASE("une quête de l'atlas se lit avec son PNJ, ses étapes et ses chasses", "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  const auto* quest = atlas->Find(7012);
  REQUIRE(quest != nullptr);
  CHECK(quest->region == "payon");
  REQUIRE(quest->giver.has_value());
  CHECK(quest->giver->name == "Rayan Moore");
  CHECK(quest->giver->map_name == "pay_in01");
  CHECK(quest->giver->cell_x == 68);
  CHECK(quest->giver->cell_y == 185);
  CHECK(quest->steps.size() == 3);
  REQUIRE(quest->hunts.size() == 2);
  CHECK(quest->hunts[0].quest_id == 7013);
  CHECK(quest->hunts[0].mob_id == 1002);
  CHECK(quest->hunts[0].count == 20);
  CHECK(quest->hunts[1].mob_name == "Poporing");
  // UNE ÉTAPE MÈNE À SA QUÊTE ; une première étape aussi.
  CHECK(atlas->FindByStep(7015) == quest);
  CHECK(atlas->FindByStep(7012) == quest);
  CHECK(atlas->FindByStep(7014) == nullptr);
  CHECK(atlas->Find(7013) == nullptr);
}

TEST_CASE("l'atlas range ses quêtes par région, dans l'ordre du fichier", "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  // Une clé de liste qui ne porte pas sa première étape en tête, et une entrée
  // qui n'est pas une table, s'écartent.
  CHECK(atlas->skipped() == 2);
  CHECK(atlas->Find(7300) == nullptr);
  REQUIRE(atlas->regions().size() == 3);
  CHECK(atlas->regions()[0].key == "payon");
  CHECK(atlas->regions()[1].key == "instances");
  CHECK(atlas->regions()[1].name.empty());
  // UNE RÉGION QUE L'EN-TÊTE NE DÉCLARE PAS s'ajoute, nommée de sa clé.
  CHECK(atlas->regions()[2].key == "mid_camp");
  CHECK(atlas->regions()[2].name == "mid_camp");
  REQUIRE(atlas->QuestsIn(0).size() == 1);
  CHECK(atlas->quests()[atlas->QuestsIn(0)[0]].first_quest_id == 7012);
  REQUIRE(atlas->QuestsIn(2).size() == 1);
  CHECK(atlas->quests()[atlas->QuestsIn(2)[0]].first_quest_id == 7200);
}

TEST_CASE("un atlas d'une autre version se refuse", "[quest_atlas]") {
  CHECK_FALSE(QuestAtlas::Parse("version: 2\nquests: {}\n").has_value());
  CHECK_FALSE(QuestAtlas::Parse("[1, 2]").has_value());
}

TEST_CASE("l'atlas livré avec le client se relit en entier", "[quest_atlas]") {
  const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / ".." / ".." /
                                     "dist" / "data" / "yaml_files" / "quest_atlas.yml";
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  std::ostringstream text;
  text << file.rdbuf();
  auto atlas = QuestAtlas::Parse(text.str());
  REQUIRE(atlas.has_value());
  CHECK(atlas->skipped() == 0);
  REQUIRE_FALSE(atlas->quests().empty());
  std::size_t listed = 0;
  for (std::size_t rank = 0; rank < atlas->regions().size(); ++rank) {
    listed += atlas->QuestsIn(rank).size();
  }
  // CHAQUE QUÊTE SOUS UNE RÉGION, une seule fois.
  CHECK(listed == atlas->quests().size());
}
