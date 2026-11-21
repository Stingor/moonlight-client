// LA RECHERCHE DEMANDÉE AVANT LES TABLES : retenue, puis lancée à leur
// adoption — et une seule, la dernière.
//
// ET LES LIENS `<NAVI>` : ce que chaque cible du lien demande au guidage.

#include "world/navi_session.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "ro/vfs/vfs.h"

#include "game/save_folder.h"
#include "support/temp_directory.h"
#include "world/navi_file.h"

using moonclient::NaviSession;
using ro::formats::NaviData;
using ro::sim::NaviHit;
using ro::ui::NavigationRowRef;

namespace {

constexpr std::uint16_t kSimpleMapKind = 5001;
constexpr std::uint16_t kMapSideCells = 100;
constexpr std::uint32_t kProntera = 0;
constexpr std::uint32_t kGeffen = 1;

std::shared_ptr<NaviData> TwoMaps() {
  auto data = std::make_shared<NaviData>();
  data->maps.push_back(
      ro::formats::NaviMap{"prontera", "Prontera", kSimpleMapKind, kMapSideCells, kMapSideCells});
  data->maps.push_back(
      ro::formats::NaviMap{"geffen", "Geffen", kSimpleMapKind, kMapSideCells, kMapSideCells});
  data->BuildIndexes();
  return data;
}

// La carte du premier résultat, rien s'il n'y en a pas.
std::optional<std::uint32_t> FirstMapFound(const NaviSession& session) {
  const std::optional<NaviHit> hit = session.navigation_view.HitAt(NavigationRowRef{});
  if (!hit.has_value() || hit->kind != ro::sim::NaviHitKind::kMap) {
    return std::nullopt;
  }
  return hit->rank;
}

}  // namespace

TEST_CASE("Navigation : une recherche avant les tables part à leur adoption", "[app][navigation]") {
  NaviSession session;
  session.Search("geffen", /*only_map=*/{}, "prontera");
  CHECK(session.search_waiting());
  CHECK_FALSE(FirstMapFound(session).has_value());

  session.Adopt(TwoMaps(), "prontera");
  CHECK_FALSE(session.search_waiting());
  CHECK(FirstMapFound(session) == kGeffen);
}

TEST_CASE("Navigation : seule la dernière recherche retenue part", "[app][navigation]") {
  NaviSession session;
  session.Search("geffen", {}, "prontera");
  session.Search("prontera", {}, "prontera");
  session.Adopt(TwoMaps(), "prontera");
  CHECK(FirstMapFound(session) == kProntera);
}

TEST_CASE("Navigation : des tables illisibles oublient la recherche retenue", "[app][navigation]") {
  NaviSession session;
  session.Search("geffen", {}, "prontera");
  session.Adopt(nullptr, "prontera");
  CHECK_FALSE(session.search_waiting());
  CHECK_FALSE(FirstMapFound(session).has_value());
}

TEST_CASE("Navigation : tables lues, la recherche part tout de suite", "[app][navigation]") {
  NaviSession session;
  session.Adopt(TwoMaps(), "prontera");
  session.Search("geffen", {}, "prontera");
  CHECK_FALSE(session.search_waiting());
  CHECK(FirstMapFound(session) == kGeffen);
}

TEST_CASE("Session de navigation : les préférences vivent sous le dossier du client",
          "[app][navi]") {
  // 🔴 UN CLIENT D'ESSAI LIT LES ARCHIVES D'UNE INSTALLATION : il ne doit pas
  // y réécrire les réglages du joueur.
  const ro::test_support::TempDirectory client;
  const ro::test_support::TempDirectory installation;
  std::filesystem::create_directories(client.path() / moonclient::kSaveFolder);
  std::filesystem::create_directories(installation.path() / moonclient::kSaveFolder);

  NaviSession session;
  session.Open(client.path(), ro::vfs::MountOptions{.root = installation.path()});
  session.SavePrefs();

  CHECK(std::filesystem::exists(moonclient::NaviPrefsPath(client.path())));
  CHECK_FALSE(std::filesystem::exists(moonclient::NaviPrefsPath(installation.path())));
}

namespace {

constexpr std::uint32_t kKafraId = 7;
constexpr std::int16_t kKafraCellX = 146;
constexpr std::int16_t kKafraCellY = 89;
constexpr std::uint16_t kPoringClass = 1002;

// Prontera porte une Kafra et des Poring.
std::shared_ptr<NaviData> PronteraWithKafra() {
  std::shared_ptr<NaviData> data = TwoMaps();
  ro::formats::NaviNpc kafra;
  kafra.map = kProntera;
  kafra.npc_id = kKafraId;
  kafra.name = "Kafra";
  kafra.cell_x = kKafraCellX;
  kafra.cell_y = kKafraCellY;
  data->npcs.push_back(kafra);
  ro::formats::NaviSpawn poring;
  poring.map = kProntera;
  poring.sprite_class = kPoringClass;
  poring.name = "Poring";
  data->spawns.push_back(poring);
  data->BuildIndexes();
  return data;
}

ro::ui::RichPlace Link(std::string_view payload) {
  const std::optional<ro::ui::RichPlace> place = ro::ui::ReadRichPlace(payload);
  REQUIRE(place.has_value());
  return *place;
}

}  // namespace

TEST_CASE("Navigation : un lien vise le PNJ de sa case, sinon la case", "[app][navigation]") {
  NaviSession session;
  session.Adopt(PronteraWithKafra(), "geffen");

  session.GuideToLink(Link("prontera,146,89,2,101,0"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kNpc);
  CHECK(session.guide.request().npc_id == kKafraId);

  // Une case de décalage : plus de PNJ, le lien mène à la case.
  session.GuideToLink(Link("prontera,147,89,2,101,0"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kCell);
  CHECK(session.guide.request().cell_x == kKafraCellX + 1);
}

TEST_CASE("Navigation : une case, une carte, un monstre", "[app][navigation]") {
  NaviSession session;
  session.Adopt(PronteraWithKafra(), "geffen");

  // La case reste une case, même sous un PNJ.
  session.GuideToLink(Link("prontera,146,89,0,101,0"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kCell);

  session.GuideToLink(Link("prontera,146,89,1,101,0"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kMap);
  CHECK(session.guide.request().map_name == "prontera");

  session.GuideToLink(Link("prontera,0,0,3,101,0,1002"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kMap);
  CHECK(session.guide.request().monster_class == kPoringClass);
  // Une classe que la carte ne porte pas ne se chasse pas.
  session.GuideToLink(Link("prontera,0,0,3,101,0,1003"));
  CHECK(session.guide.request().monster_class == 0);
}

TEST_CASE("Navigation : le trajet d'un lien suit ses permissions", "[app][navigation]") {
  NaviSession session;
  session.Adopt(PronteraWithKafra(), "geffen");

  session.GuideToLink(Link("prontera,150,150,0,000,0"));
  CHECK_FALSE(session.guide.request().options.allow_transport_services);
  CHECK_FALSE(session.guide.request().options.allow_airport);

  session.GuideToLink(Link("prontera,150,150,0,101,0"));
  CHECK(session.guide.request().options.allow_transport_services);
  CHECK(session.guide.request().options.allow_airport);
}

TEST_CASE("Navigation : un lien ouvre la fiche de ce qu'il vise", "[app][navigation]") {
  NaviSession session;
  CHECK_FALSE(session.SheetOfLink(Link("prontera,146,89,2,101,1")).has_value());
  session.Adopt(PronteraWithKafra(), "geffen");

  const auto kafra = session.SheetOfLink(Link("prontera,146,89,2,101,1"));
  REQUIRE(kafra.has_value());
  CHECK(kafra->term == "Kafra");
  CHECK(kafra->bound_map == "prontera");
  CHECK(kafra->hit.kind == ro::sim::NaviHitKind::kNpc);
  // La recherche bornée retrouve la ligne de la fiche.
  session.Search(kafra->term, kafra->bound_map, "geffen");
  const std::optional<NavigationRowRef> row = session.navigation_view.RowOf(kafra->hit);
  REQUIRE(row.has_value());
  CHECK(session.navigation_view.HitAt(*row)->rank == kafra->hit.rank);

  const auto poring = session.SheetOfLink(Link("prontera,0,0,3,101,1,1002"));
  REQUIRE(poring.has_value());
  CHECK(poring->hit.kind == ro::sim::NaviHitKind::kSpawn);

  // Sans PNJ sur la case, la fiche est celle de la carte.
  const auto cell = session.SheetOfLink(Link("prontera,147,89,2,101,1"));
  REQUIRE(cell.has_value());
  CHECK(cell->hit.kind == ro::sim::NaviHitKind::kMap);
  CHECK(cell->hit.rank == kProntera);
  CHECK_FALSE(session.SheetOfLink(Link("nulle_part,1,1,2,101,1")).has_value());
}

TEST_CASE("Navigation : avant les tables, un lien de PNJ mène à sa case", "[app][navigation]") {
  NaviSession session;
  session.GuideToLink(Link("prontera,146,89"));
  CHECK(session.guide.request().kind == ro::sim::NaviGoalKind::kCell);
  CHECK(session.guide.request().cell_y == kKafraCellY);
}

TEST_CASE("Navigation : le guidage du joueur suit ses cases, un lien garde les siennes",
          "[app][navigation]") {
  NaviSession session;
  session.Adopt(PronteraWithKafra(), "geffen");
  session.prefs.route_permissions = {
      .transport_services = false, .airport = true, .scrolls = false};

  session.GuideToPlace("prontera", 150, 150);
  CHECK_FALSE(session.guide.request().options.allow_transport_services);
  CHECK(session.guide.request().options.allow_airport);
  CHECK_FALSE(session.guide.request().options.allow_scrolls);

  session.GuideToNpc(kKafraId);
  CHECK_FALSE(session.guide.request().options.allow_transport_services);

  // Le lien de script dit lui-même ce que son trajet s'autorise.
  session.GuideToLink(Link("prontera,150,150,0,111,0"));
  CHECK(session.guide.request().options.allow_transport_services);
  CHECK(session.guide.request().options.allow_scrolls);
}
