// LE RAPPORT D'UN BUG DE L'ARMURERIE : un JSON valable, qui cite l'onglet, ses
// filtres et la fiche ouverte, borné quoi que la fenêtre montre.

#include "game/armory_bug_report.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "web/json_value.h"

using moonclient::ArmoryBugReport;
using ro::ui::ArmoryLayer;
using ro::ui::ArmorySetView;
using ro::ui::ArmoryTab;
using ro::ui::ArmoryView;
using ro::ui::ArmoryWindowState;

namespace {

// Ce que le serveur accepte d'un contexte ; le rapport doit rester nettement
// en dessous.
constexpr std::size_t kServerContextBytes = 1024;
constexpr std::size_t kComfortableBytes = 900;

constexpr std::uint16_t kOpenSetNo = 7;
constexpr std::uint8_t kPickedPlace = 3;

[[nodiscard]] bool Has(const moonclient::BugReportContext& report, std::string_view piece) {
  return report.json.find(piece) != std::string::npos;
}

}  // namespace

TEST_CASE("Rapport de l'armurerie : la fiche ouverte et sa place visée", "[app][bugreport]") {
  std::vector<ArmorySetView> sets(2);
  sets[0].set_no = 1;
  sets[0].name = "Chasse";
  sets[1].set_no = kOpenSetNo;
  sets[1].name = "Costume \"bal\"";
  sets[1].kind = ArmoryLayer::kCostume;
  sets[1].locked = true;
  ArmoryView view;
  view.sets = sets;
  ArmoryWindowState window;
  window.tab = ArmoryTab::kSets;
  window.open_set = kOpenSetNo;
  window.sheet_layer = ArmoryLayer::kCostume;
  window.picker.set_no = kOpenSetNo;
  window.picker.layer = ArmoryLayer::kCostume;
  window.picker.place = kPickedPlace;

  const moonclient::BugReportContext report = ArmoryBugReport(window, view);
  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(Has(report, R"("tab":"sets")"));
  CHECK(Has(report, R"("open_set":{"set_no":7,"name":"Costume \"bal\"","kind":1,"layer":1,)"
                    R"("locked":true,)"));
  CHECK(Has(report, R"("picker":{"set_no":7,"layer":1,"place":3})"));
  CHECK_FALSE(Has(report, R"("notice")"));
  CHECK(report.label.find("Costume \"bal\"") != std::string::npos);
}

TEST_CASE("Rapport de l'armurerie : un set disparu ramène à la grille", "[app][bugreport]") {
  ArmoryView view;
  ArmoryWindowState window;
  window.tab = ArmoryTab::kSets;
  window.open_set = kOpenSetNo;

  const moonclient::BugReportContext report = ArmoryBugReport(window, view);
  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(Has(report, R"("open_set":null})"));
}

TEST_CASE("Rapport de l'armurerie : les filtres de l'onglet Pièces", "[app][bugreport]") {
  ArmoryView view;
  ArmoryWindowState window;
  window.tab = ArmoryTab::kPieces;
  window.family = ro::ui::ArmoryFamily::kWeapon;
  window.favorites_only = true;
  window.sort = ro::ui::ArmorySort::kPlace;
  window.order = {0, 1, 2};
  window.filtered_total = 3;

  const moonclient::BugReportContext report = ArmoryBugReport(window, view);
  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(Has(report, R"("pieces_tab":{"family":1,)"));
  CHECK(Has(report, R"("favorites_only":true,"sort":2,)"));
  CHECK(Has(report, R"("rows":3,"filtered_total":3})"));
}

TEST_CASE("Rapport de l'armurerie : une longue recherche et un long verdict restent bornés",
          "[app][bugreport]") {
  std::vector<ArmorySetView> sets(1);
  const std::string long_name(kServerContextBytes, 's');
  sets[0].set_no = kOpenSetNo;
  sets[0].name = long_name;
  const std::string notice(kServerContextBytes, 'n');
  ArmoryView view;
  view.sets = sets;
  view.notice = notice;
  view.notice_tone = ro::ui::ArmoryTone::kRefusal;
  ArmoryWindowState window;
  window.tab = ArmoryTab::kSets;
  window.open_set = kOpenSetNo;
  window.picker.place = kPickedPlace;
  window.group_entries = {1, 2, 3};
  std::fill(std::begin(window.search), std::end(window.search) - 1, 'p');

  const moonclient::BugReportContext report = ArmoryBugReport(window, view);
  REQUIRE(moonclient::web::ParseJson(report.json).has_value());
  CHECK(report.json.size() < kComfortableBytes);
  CHECK(Has(report, R"("refusal":true)"));
  CHECK(Has(report, R"("group":{"take":false,"entries":3,)"));
}

TEST_CASE("Rapport de l'armurerie : chaque onglet a ses champs", "[app][bugreport]") {
  ArmoryView view;
  ArmoryWindowState window;
  window.tab = ArmoryTab::kOnMe;
  window.on_me_total = 4;
  window.on_me_worn = 2;
  CHECK(Has(ArmoryBugReport(window, view), R"("on_me_tab":{"total":4,"worn":2,)"));
  window.tab = ArmoryTab::kLooks;
  CHECK(Has(ArmoryBugReport(window, view), R"("looks_tab":{"served":false,)"));
  window.tab = ArmoryTab::kJournal;
  const moonclient::BugReportContext journal = ArmoryBugReport(window, view);
  REQUIRE(moonclient::web::ParseJson(journal.json).has_value());
  CHECK(Has(journal, R"("journal_tab":{"served":false})"));
}
