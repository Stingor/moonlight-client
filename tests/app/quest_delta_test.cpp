// LE DELTA DES QUÊTES : les PNJ posés, les lieux assignés et les textes
// retouchés par le staff,
// leur relecture, et ce qu'une retouche égale au catalogue devient.

#include "quest/quest_delta.h"

#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::QuestDeltaEntry;
using moonclient::QuestNpcPlace;
using moonclient::QuestPlace;
using moonclient::QuestTexts;

namespace {

constexpr std::uint32_t kFirstQuest = 2147;
constexpr std::uint32_t kSecondQuest = 2148;
constexpr std::uint32_t kThirdQuest = 2149;

[[nodiscard]] QuestNpcPlace Place(int cell_x) {
  return QuestNpcPlace{
      .sprite = "4_M_ALCHE_D", .map_name = "mid_camp", .cell_x = cell_x, .cell_y = 254};
}

const QuestTexts kCatalog{.title = "Attitude to the New World",
                          .summary = "1 Strong Vine",
                          .description = "Rumis Block, a zoologist."};

}  // namespace

TEST_CASE("Delta des quêtes : un PNJ posé remplace le précédent, l'ordre reste croissant",
          "[app][quetes]") {
  std::vector<QuestDeltaEntry> entries;
  moonclient::PutQuestNpc(entries, kThirdQuest, Place(1));
  moonclient::PutQuestNpc(entries, kFirstQuest, Place(2));
  moonclient::PutQuestNpc(entries, kThirdQuest, Place(3));
  REQUIRE(entries.size() == 2);
  CHECK(entries[0].quest_id == kFirstQuest);
  CHECK(entries[1].quest_id == kThirdQuest);
  CHECK(entries[1].npc->cell_x == 3);
}

TEST_CASE("Delta des quêtes : seul ce qui diffère du catalogue est retenu", "[app][quetes]") {
  std::vector<QuestDeltaEntry> entries;
  QuestTexts wanted = kCatalog;
  wanted.description = "Defeat <MOBL>1988:0:Nepenthes</MOBL>.\nBring it back.";
  moonclient::PutQuestTexts(entries, kFirstQuest, "en", wanted, kCatalog);
  REQUIRE(entries.size() == 1);
  CHECK_FALSE(entries[0].title.has_value());
  CHECK_FALSE(entries[0].summary.has_value());
  CHECK(entries[0].description == wanted.description);
  CHECK(entries[0].language == "en");

  // Revenue égale au catalogue, la retouche s'oublie, et l'entrée avec elle.
  moonclient::PutQuestTexts(entries, kFirstQuest, "en", kCatalog, kCatalog);
  CHECK(entries.empty());
}

TEST_CASE("Delta des quêtes : oublier les textes garde le PNJ posé", "[app][quetes]") {
  std::vector<QuestDeltaEntry> entries;
  moonclient::PutQuestNpc(entries, kSecondQuest, Place(188));
  QuestTexts wanted = kCatalog;
  wanted.title = "Autre titre";
  moonclient::PutQuestTexts(entries, kSecondQuest, "fr", wanted, kCatalog);
  REQUIRE(moonclient::FindQuestDelta(entries, kSecondQuest) != nullptr);
  CHECK(moonclient::FindQuestDelta(entries, kSecondQuest)->retouches_text());
  moonclient::ForgetQuestTexts(entries, kSecondQuest);
  const QuestDeltaEntry* kept = moonclient::FindQuestDelta(entries, kSecondQuest);
  REQUIRE(kept != nullptr);
  CHECK_FALSE(kept->retouches_text());
  CHECK(kept->npc.has_value());
  CHECK(kept->language.empty());
}

TEST_CASE("Delta des quêtes : le texte se relit tel quel, balises et lignes comprises",
          "[app][quetes]") {
  std::vector<QuestDeltaEntry> entries;
  moonclient::PutQuestNpc(entries, kSecondQuest, Place(188));
  QuestTexts wanted = kCatalog;
  wanted.title = "Talk: Terris # le frère";
  wanted.description =
      "Defeat <MOBL>1988:0:Nepenthes</MOBL>.\n\nBring <ITEM>[Strong Vine]<INFO>7198</INFO></ITEM>.";
  moonclient::PutQuestTexts(entries, kSecondQuest, "en", wanted, kCatalog);
  moonclient::PutQuestNpc(entries, kFirstQuest, Place(190));
  const std::string text = moonclient::QuestDeltaText(entries);
  // L'en-tête dit comment fusionner.
  CHECK(text.find("apply_quest_delta.py") != std::string::npos);
  const std::vector<QuestDeltaEntry> read = moonclient::ParseQuestDelta(text);
  REQUIRE(read.size() == 2);
  CHECK(read[0].quest_id == kFirstQuest);
  CHECK_FALSE(read[0].retouches_text());
  CHECK(read[0].language.empty());
  CHECK(read[1].title == wanted.title);
  CHECK(read[1].description == wanted.description);
  CHECK_FALSE(read[1].summary.has_value());
  CHECK(read[1].language == "en");
  REQUIRE(read[1].npc.has_value());
  CHECK(read[1].npc->sprite == "4_M_ALCHE_D");
  CHECK(read[1].npc->map_name == "mid_camp");
  CHECK(read[1].npc->cell_x == 188);
  CHECK(read[1].npc->cell_y == 254);
}

TEST_CASE("Delta des quêtes : un lieu assigné se relit, à côté du PNJ et sans lui",
          "[app][quetes]") {
  std::vector<QuestDeltaEntry> entries;
  moonclient::PutQuestPlace(entries, kFirstQuest,
                            QuestPlace{.map_name = "ecl_tdun01", .cell_x = 60, .cell_y = 56});
  moonclient::PutQuestNpc(entries, kSecondQuest, Place(188));
  moonclient::PutQuestPlace(entries, kSecondQuest,
                            QuestPlace{.map_name = "mid_camp", .cell_x = 1, .cell_y = 2});
  // Le lieu assigné de nouveau remplace le précédent.
  moonclient::PutQuestPlace(entries, kSecondQuest,
                            QuestPlace{.map_name = "mid_camp", .cell_x = 3, .cell_y = 4});
  const std::vector<QuestDeltaEntry> read =
      moonclient::ParseQuestDelta(moonclient::QuestDeltaText(entries));
  REQUIRE(read.size() == 2);
  CHECK_FALSE(read[0].npc.has_value());
  REQUIRE(read[0].place.has_value());
  CHECK(read[0].place->map_name == "ecl_tdun01");
  CHECK(read[0].place->cell_x == 60);
  CHECK(read[0].place->cell_y == 56);
  REQUIRE(read[1].npc.has_value());
  REQUIRE(read[1].place.has_value());
  CHECK(read[1].place->cell_x == 3);
  CHECK(read[1].place->cell_y == 4);

  // Oublier les textes garde le lieu.
  moonclient::ForgetQuestTexts(entries, kFirstQuest);
  REQUIRE(moonclient::FindQuestDelta(entries, kFirstQuest) != nullptr);
  CHECK(moonclient::FindQuestDelta(entries, kFirstQuest)->place.has_value());
}

TEST_CASE("Delta des quêtes : un texte vidé, illisible ou sans retouche ne donne rien",
          "[app][quetes]") {
  CHECK(moonclient::ParseQuestDelta("version: 1\nquests: {}\n").empty());
  CHECK(moonclient::ParseQuestDelta("quests: [").empty());
  CHECK(
      moonclient::ParseQuestDelta("quests:\n  2148:\n    npc: {sprite: S, x: 1, y: 2}\n").empty());
  CHECK(moonclient::ParseQuestDelta("quests:\n  2148:\n    place: {x: 1, y: 2}\n").empty());
}
