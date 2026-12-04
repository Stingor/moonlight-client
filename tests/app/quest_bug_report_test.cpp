// LE RAPPORT D'UN BUG DE QUÊTE : un JSON valable, qui décrit la quête choisie
// — état au journal, chasses, sortie, PNJ —, et qui tient dans ce que le
// serveur garde, quitte à se faire plus sobre.

#include "quest/quest_bug_report.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/net/bug_report.h"

#include "web/json_value.h"

using moonclient::QuestBugReport;
using moonclient::QuestBugScene;
using moonclient::QuestCatalog;
using ro::sim::QuestHunt;
using ro::sim::QuestLog;
using ro::sim::QuestRecord;

namespace {

constexpr const char* kSample = R"(version: 1
quests:
  1001:
    title: "Le \"vrai\" Poring"
    npc: { sprite: SPR, map: prt_fild03, x: 365, y: 255 }
  1002:
    title: "Revenez demain"
    cooldown: true
)";

[[nodiscard]] QuestCatalog Catalog() {
  auto catalog = QuestCatalog::Parse(kSample, "fr");
  REQUIRE(catalog.has_value());
  return std::move(*catalog);
}

[[nodiscard]] QuestLog Log() {
  QuestLog log;
  QuestRecord hunting{
      .quest_id = 1001, .active = true, .started_unix_s = 1000, .expires_unix_s = 5000};
  hunting.hunts.push_back(
      QuestHunt{.hunt_id = 7, .mob_id = 1002, .killed = 3, .total = 10, .mob_name = "Poring"});
  log.Replace({hunting, QuestRecord{.quest_id = 1002}});
  return log;
}

[[nodiscard]] bool Has(const moonclient::BugReportContext& report, std::string_view piece) {
  return report.json.find(piece) != std::string::npos;
}

}  // namespace

TEST_CASE("Rapport de quête : la quête choisie, son état au journal et ses chasses",
          "[app][bugreport]") {
  const QuestCatalog catalog = Catalog();
  const QuestLog log = Log();
  moonclient::RememberedQuests kept{.character = "Héros", .tracked = {1001}};
  ro::ui::QuestWindowState window;
  window.selected = 1001;
  const moonclient::BugReportContext report =
      QuestBugReport(QuestBugScene{.window = &window,
                                   .log = &log,
                                   .catalog = &catalog,
                                   .kept = &kept,
                                   .list_received = true,
                                   .selected_npc = catalog.Find(1001)->npc,
                                   .now_unix_s = 4000});

  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(report.category == static_cast<std::uint8_t>(ro::net::BugReportCategory::kQuest));
  CHECK(report.label.find("(#1001)") != std::string::npos);
  CHECK(Has(report, R"("tab":"active")"));
  CHECK(Has(report, R"("journal":2,"active":1,"list_received":true)"));
  CHECK(Has(report, R"("quest_id":1001,"title":"Le \"vrai\" Poring")"));
  CHECK(Has(report, R"("in_journal":true,"active":true)"));
  CHECK(Has(report, R"("seconds_left":1000)"));
  CHECK(Has(report, R"("mob_id":1002,"mob_type":0,"killed":3,"total":10,"name":"Poring")"));
  // Le serveur n'a rien dit de l'avancée : ni oui ni non.
  CHECK(Has(report, R"("finished_on_server":null)"));
  CHECK(Has(report, R"("tracked":true)"));
  CHECK(Has(report, R"("npc":{"map":"prt_fild03","x":365,"y":255})"));
}

TEST_CASE("Rapport de quête : une quête sortie dit pourquoi et ce qui l'a remplacée",
          "[app][bugreport]") {
  const QuestCatalog catalog = Catalog();
  QuestLog log;
  log.SetStanding(ro::sim::QuestStanding{.finished_quests = {1001}});
  moonclient::RememberedQuests kept{.character = "Héros"};
  kept.history.push_back(moonclient::QuestHistoryEntry{
      .quest_id = 1001,
      .left_unix_s = 1234,
      .ending = ro::sim::QuestEnding{.reason = ro::sim::QuestEndReason::kReplaced,
                                     .next_quest_id = 1002}});
  ro::ui::QuestWindowState window;
  window.tab = ro::ui::QuestTab::kHistory;
  window.selected = 1001;
  const moonclient::BugReportContext report = QuestBugReport(
      QuestBugScene{.window = &window, .log = &log, .catalog = &catalog, .kept = &kept});

  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(Has(report, R"("in_journal":false)"));
  CHECK(Has(report, R"("finished_on_server":true)"));
  CHECK(Has(report, R"("left":{"left_unix_s":1234,"ending":"replaced","next_quest_id":1002})"));
}

TEST_CASE("Rapport de quête : sans catalogue ni personnage, le rapport le dit",
          "[app][bugreport]") {
  const QuestLog log;
  ro::ui::QuestWindowState window;
  const moonclient::BugReportContext report = QuestBugReport(
      QuestBugScene{.window = &window, .log = &log, .catalog_problem = "fichier absent"});
  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(Has(report, R"("character_known":false)"));
  CHECK(Has(report, R"("catalog_problem":"fichier absent")"));
  CHECK_FALSE(Has(report, "\"quest\""));
}

TEST_CASE("Rapport de quête : trop de chasses, le rapport se fait sobre et tient",
          "[app][bugreport]") {
  const QuestCatalog catalog = Catalog();
  QuestLog log;
  QuestRecord crowded{.quest_id = 1001, .active = true};
  constexpr int kHuntCount = 40;
  for (int rank = 0; rank < kHuntCount; ++rank) {
    crowded.hunts.push_back(QuestHunt{.hunt_id = static_cast<std::uint32_t>(rank),
                                      .mob_id = 1002,
                                      .level_min = 10,
                                      .level_max = 99,
                                      .killed = 1,
                                      .total = 2,
                                      .mob_name = std::string(200, 'x')});
  }
  log.Replace({crowded});
  ro::ui::QuestWindowState window;
  window.selected = 1001;
  const std::string long_search(ro::ui::kQuestSearchBytes - 1, 'q');
  std::copy(long_search.begin(), long_search.end(), window.search.begin());
  const moonclient::BugReportContext report =
      QuestBugReport(QuestBugScene{.window = &window, .log = &log, .catalog = &catalog});

  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(report.json.size() <= ro::net::kBugReportContextMostBytes);
  CHECK(Has(report, R"("quest_id":1001)"));
  CHECK(Has(report, R"("hunts_more":35)"));
}
