// L'ATLAS DES QUÊTES : ses régions dans l'ordre du fichier, les étapes et les
// chasses d'une quête, la recherche par étape, les entrées mal formées, les
// pages d'iRO Wiki posées dessus, et les fichiers livrés avec le client.

#include "quest/quest_atlas.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::AtlasQuest;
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
    givers:
      7015: {name: "Clerk", map: "payon", x: 10, y: 20}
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
  // LE PNJ DE CHAQUE ÉTAPE : celui de la quête pour la première, le sien pour
  // une suivante, aucun pour une étape qu'aucun PNJ placé ne pose.
  CHECK(quest->GiverOfStep(7012) == &*quest->giver);
  REQUIRE(quest->GiverOfStep(7015) != nullptr);
  CHECK(quest->GiverOfStep(7015)->name == "Clerk");
  CHECK(quest->GiverOfStep(7015)->cell_y == 20);
  CHECK(quest->GiverOfStep(7013) == nullptr);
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

TEST_CASE("le PNJ à voir d'une quête de l'atlas suit l'étape qu'on a au journal", "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  const AtlasQuest* quest = atlas->Find(7012);
  REQUIRE(quest != nullptr);
  const moonclient::AtlasGiver* const first = &*quest->giver;
  // PAS COMMENCÉE, ou une étape d'une autre quête : celui qui la donne.
  CHECK(quest->GiverToSee(0) == first);
  CHECK(quest->GiverToSee(7100) == first);
  // AU JOURNAL : celui qui pose l'étape suivante.
  REQUIRE(quest->GiverToSee(7013) != nullptr);
  CHECK(quest->GiverToSee(7013)->name == "Clerk");
  // LA SUIVANTE N'A PAS DE PNJ CONNU : celui qui a posé celle du journal.
  CHECK(quest->GiverToSee(7012) == first);
  // LA DERNIÈRE : celui qui l'a posée.
  CHECK(quest->GiverToSee(7015)->name == "Clerk");
  // AUCUN PNJ CONNU : rien.
  const AtlasQuest* bare = atlas->Find(7100);
  REQUIRE(bare != nullptr);
  CHECK(bare->GiverToSee(0) == nullptr);
  CHECK(bare->GiverToSee(7100) == nullptr);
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

TEST_CASE("une quête remplacée par une quête atteinte est dépassée, de proche en proche",
          "[quest_atlas]") {
  // Deux fils parallèles qui se rejoignent, puis un cycle.
  auto atlas = QuestAtlas::Parse(R"(version: 1
quests: {}
replaced_by:
  1100: [1102]
  1101: [1103]
  1102: [1108]
  1103: [1105]
  1104: [1106]
  1108: [1106]
  1105: [1107]
  8001: [8002]
  8002: [8001]
  8003: "pas une liste"
)");
  REQUIRE(atlas.has_value());
  CHECK(atlas->skipped() == 1);
  const std::vector<std::uint32_t> finished{1106};
  CHECK(atlas->Overtaken(finished) == std::vector<std::uint32_t>{1100, 1102, 1104, 1108});
  // UNE QUÊTE EN COURS dit faites celles qu'elle remplace, pas elle-même.
  const std::vector<std::uint32_t> active{1103};
  CHECK(atlas->Overtaken(active) == std::vector<std::uint32_t>{1101});
  const std::vector<std::uint32_t> looped{8001};
  CHECK(atlas->Overtaken(looped) == std::vector<std::uint32_t>{8001, 8002});
  CHECK(atlas->Overtaken(std::vector<std::uint32_t>{1100}).empty());
}

TEST_CASE("la sœur d'une fin prise n'est pas empruntée, sauf si la suite la rejoint",
          "[quest_atlas]") {
  // 100 se termine par 101 ou 102. 200 se fait dans les deux ordres : 201 puis
  // 202, ou 202 puis 201, avant 203.
  auto atlas = QuestAtlas::Parse(R"(version: 1
quests: {}
replaced_by:
  100: [101, 102]
  200: [201, 202]
  201: [202, 203]
  202: [201, 203]
)");
  REQUIRE(atlas.has_value());
  CHECK(atlas->Bypassed(std::vector<std::uint32_t>{100, 101}) == std::vector<std::uint32_t>{102});
  CHECK(atlas->Bypassed(std::vector<std::uint32_t>{102}) == std::vector<std::uint32_t>{101});
  // SANS FIN PRISE, rien n'est écarté.
  CHECK(atlas->Bypassed(std::vector<std::uint32_t>{100}).empty());
  // LES DEUX ORDRES se rejoignent : 202 suit 201, rien n'est écarté.
  CHECK(atlas->Bypassed(std::vector<std::uint32_t>{200, 201}).empty());
  CHECK(atlas->Bypassed(std::vector<std::uint32_t>{200, 202}).empty());
}

TEST_CASE("une quête est linéaire quand chaque étape ne remplace que la précédente",
          "[quest_atlas]") {
  // 100 : une chaîne simple. 200 : 201 a deux remplaçantes. 300 : 302 remplace
  // aussi une quête hors de l'entrée. 400 : une étape seule. 500 : un trou.
  auto atlas = QuestAtlas::Parse(R"(version: 1
quests:
  100: {region: r, steps: [100, 101, 102]}
  200: {region: r, steps: [200, 201, 202]}
  300: {region: r, steps: [300, 301, 302]}
  400: {region: r, steps: [400]}
  500: {region: r, steps: [500, 501, 502]}
replaced_by:
  100: [101]
  101: [102]
  200: [201]
  201: [202, 203]
  300: [301]
  301: [302]
  999: [302]
  500: [501]
)");
  REQUIRE(atlas.has_value());
  const auto linear = [&](std::uint32_t first_quest_id) {
    const AtlasQuest* quest = atlas->Find(first_quest_id);
    REQUIRE(quest != nullptr);
    return quest->linear;
  };
  CHECK(linear(100));
  CHECK_FALSE(linear(200));
  CHECK_FALSE(linear(300));
  CHECK_FALSE(linear(400));
  CHECK_FALSE(linear(500));
}

TEST_CASE("un atlas d'une autre version se refuse", "[quest_atlas]") {
  CHECK_FALSE(QuestAtlas::Parse("version: 2\nquests: {}\n").has_value());
  CHECK_FALSE(QuestAtlas::Parse("[1, 2]").has_value());
}

TEST_CASE("les pages d'iRO Wiki se posent sur les quêtes qu'elles nomment", "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  const auto attached = atlas->AttachWiki(R"(version: 1
base: "https://irowiki.org/wiki/"
quests:
  7012: "rayan-moore#etape-2"
  7013: "pas-une-premiere-etape"
  9999: "hors-de-l-atlas"
episodes:
  7200: "ash-vacuum"
)");
  REQUIRE(attached.has_value());
  // LA PREMIÈRE ÉTAPE L'EMPORTE sur une suivante, et une quête hors de l'atlas
  // s'ignore.
  CHECK(*attached == 2);
  CHECK(atlas->Find(7012)->wiki_address == "https://irowiki.org/wiki/rayan-moore#etape-2");
  CHECK_FALSE(atlas->Find(7012)->wiki_whole_episode);
  CHECK(atlas->Find(7200)->wiki_address == "https://irowiki.org/wiki/ash-vacuum");
  CHECK(atlas->Find(7200)->wiki_whole_episode);
  CHECK(atlas->Find(7100)->wiki_address.empty());
}

TEST_CASE("la page d'une étape suivante se pose sur sa quête, avant celle de l'épisode",
          "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  const auto attached = atlas->AttachWiki(R"(version: 1
base: "https://irowiki.org/wiki/"
quests:
  7015: "derniere-etape"
  7013: "deuxieme-etape"
episodes:
  7012: "son-episode"
)");
  REQUIRE(attached.has_value());
  CHECK(*attached == 1);
  CHECK(atlas->Find(7012)->wiki_address == "https://irowiki.org/wiki/deuxieme-etape");
  CHECK_FALSE(atlas->Find(7012)->wiki_whole_episode);
}

TEST_CASE("des pages d'iRO Wiki hors de « https:// » se refusent", "[quest_atlas]") {
  auto atlas = QuestAtlas::Parse(kSample);
  REQUIRE(atlas.has_value());
  CHECK_FALSE(
      atlas->AttachWiki("version: 1\nbase: \"file:///C:/\"\nquests: {7012: \"x\"}\n").has_value());
  CHECK_FALSE(atlas->AttachWiki("version: 1\nquests: {7012: \"x\"}\n").has_value());
  CHECK_FALSE(atlas->AttachWiki("version: 2\nbase: \"https://a/\"\n").has_value());
  CHECK(atlas->Find(7012)->wiki_address.empty());
}

namespace {

[[nodiscard]] std::string ShippedTable(const char* name) {
  const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / ".." / ".." /
                                     "dist" / "data" / "yaml_files" / name;
  std::ifstream file(path, std::ios::binary);
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

}  // namespace

TEST_CASE("l'atlas livré avec le client se relit en entier", "[quest_atlas]") {
  const std::string text = ShippedTable("quest_atlas.yml");
  REQUIRE_FALSE(text.empty());
  auto atlas = QuestAtlas::Parse(text);
  REQUIRE(atlas.has_value());
  CHECK(atlas->skipped() == 0);
  REQUIRE_FALSE(atlas->quests().empty());
  std::size_t listed = 0;
  for (std::size_t rank = 0; rank < atlas->regions().size(); ++rank) {
    listed += atlas->QuestsIn(rank).size();
  }
  // CHAQUE QUÊTE SOUS UNE RÉGION, une seule fois.
  CHECK(listed == atlas->quests().size());
  // LE PARCOURS D'ALONIE n'achève que ses deux dernières étapes ; elles disent
  // faites toutes celles qu'il a remplacées.
  const std::vector<std::uint32_t> alonie_finished{1106, 1107};
  CHECK(atlas->Overtaken(alonie_finished) ==
        std::vector<std::uint32_t>{1100, 1101, 1102, 1103, 1104, 1105, 1108});
  // LIGHT & DARKNESS se suit d'une étape à l'autre ; le parcours d'Alonie se
  // dédouble.
  const AtlasQuest* light_dark = atlas->Find(12280);
  REQUIRE(light_dark != nullptr);
  CHECK(light_dark->linear);
  const AtlasQuest* alonie = atlas->FindByStep(1100);
  REQUIRE(alonie != nullptr);
  CHECK_FALSE(alonie->linear);
  // MEET THE DEAD finit par l'échec de Feylin (11042) ou par la réponse d'Elly
  // (11043) : l'une prise, l'autre n'est pas empruntée.
  const std::vector<std::uint32_t> failed{11038, 11039, 11040, 11041, 11042};
  CHECK(atlas->Bypassed(failed) == std::vector<std::uint32_t>{11043});
  const std::vector<std::uint32_t> answered{11038, 11039, 11040, 11041, 11043};
  CHECK(atlas->Bypassed(answered) == std::vector<std::uint32_t>{11042});
  // LES PAGES D'iRO WIKI LIVRÉES nomment des quêtes de cet atlas.
  const auto attached = atlas->AttachWiki(ShippedTable("quest_wiki.yml"));
  REQUIRE(attached.has_value());
  CHECK(*attached > 0);
}
