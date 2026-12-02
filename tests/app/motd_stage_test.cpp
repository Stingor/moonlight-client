// L'ENCART D'ACCUEIL : le fichier lu, ce qui est écarté, ce que le joueur a vu
// et retrouvé d'une partie à l'autre, l'accueil masqué qui reparaît dès qu'il
// change, et `/motd` qui rouvre tout.

#include "motd/motd_stage.h"

#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "motd/motd_memory.h"
#include "motd/motd_table.h"
#include "support/temp_directory.h"

using moonclient::MotdMemory;
using moonclient::MotdStage;
using moonclient::MotdTable;
using moonclient::MotdWindows;
using ro::test_support::TempDirectory;

namespace {

constexpr std::string_view kToday = "2026-12-01";
constexpr std::uint32_t kStartMs = 1000;

constexpr std::string_view kTable = R"(
version: 1
welcome:
  - color: "FF4040"
    text: { fr: "Bienvenue !", en: "Welcome!" }
  - "Event exp tous les soirs."
news:
  - id: "ancienne"
    date: "2026-10-01"
    title: "Ancienne"
  - id: "expiree"
    date: "2026-11-15"
    expires: "2026-11-30"
    title: "Expirée"
  - id: "recente"
    date: "2026-11-29"
    title: { fr: "Récente", en: "Recent" }
    text: "Essayez-la."
    command: "/navi"
  - id: "moyenne"
    date: "2026-11-20"
    title: "Moyenne"
  - id: "plus-ancienne"
    date: "2026-09-01"
    title: "Plus ancienne"
)";

[[nodiscard]] MotdTable TableOf(std::string_view yaml) {
  auto table = MotdTable::Parse(yaml);
  REQUIRE(table.has_value());
  return std::move(*table);
}

// Ferme l'encart, comme la croix ou la fin du fondu, puis avance.
void Close(MotdStage& stage, MotdWindows& windows) {
  windows.window.open = false;
  stage.Advance(windows, {}, kStartMs);
}

}  // namespace

TEST_CASE("Accueil : une date se lit au calendrier", "[app][accueil]") {
  CHECK(moonclient::IsMotdDate("2026-11-29"));
  CHECK(moonclient::IsMotdDate("2028-02-29"));
  CHECK_FALSE(moonclient::IsMotdDate("2026-02-29"));
  CHECK_FALSE(moonclient::IsMotdDate("2026-13-01"));
  CHECK_FALSE(moonclient::IsMotdDate("2026-1-01"));
  CHECK_FALSE(moonclient::IsMotdDate("2026/11/29"));
  CHECK_FALSE(moonclient::IsMotdDate(""));
  CHECK(moonclient::IsMotdDate(moonclient::MotdToday()));
}

TEST_CASE("Accueil : le fichier se lit, les nouveautés du plus récent au plus ancien",
          "[app][accueil]") {
  const MotdTable table = TableOf(kTable);
  REQUIRE(table.welcome().size() == 2);
  CHECK(table.welcome()[0].rgb == 0xFF4040U);
  CHECK(table.welcome()[0].text.In("en") == "Welcome!");
  CHECK_FALSE(table.welcome()[1].rgb.has_value());
  CHECK(table.welcome()[1].text.In("en") == "Event exp tous les soirs.");

  REQUIRE(table.news().size() == 5);
  CHECK(table.news()[0].id == "recente");
  CHECK(table.news()[1].id == "moyenne");
  CHECK(table.news()[2].id == "expiree");
  CHECK(table.news()[3].id == "ancienne");
  CHECK(table.news()[4].id == "plus-ancienne");
  CHECK(table.news()[0].command == "/navi");
  CHECK(table.refused().empty());
}

TEST_CASE("Accueil : une nouveauté mal formée est écartée, les autres restent", "[app][accueil]") {
  const MotdTable table = TableOf(R"(
version: 1
news:
  - date: "2026-11-01"
    title: "Sans id"
  - id: "date"
    date: "29/11/2026"
    title: "Date fausse"
  - id: "titre"
    date: "2026-11-01"
  - id: "bonne"
    date: "2026-11-01"
    title: "Bonne"
  - id: "bonne"
    date: "2026-11-02"
    title: "Doublon"
)");
  REQUIRE(table.news().size() == 1);
  CHECK(table.news()[0].title.In("fr") == "Bonne");
  CHECK(table.refused().size() == 4);
}

TEST_CASE("Accueil : une version inconnue ou un texte abîmé sont refusés", "[app][accueil]") {
  CHECK_FALSE(MotdTable::Parse("version: 2\n").has_value());
  CHECK_FALSE(MotdTable::Parse("- une liste\n").has_value());
  CHECK_FALSE(MotdTable::Parse("version: [1\n").has_value());
}

TEST_CASE("Accueil : la mémoire se relit à l'octet près", "[app][accueil]") {
  const TempDirectory folder;
  MotdMemory written;
  written.welcome_hidden = "fr: Bienvenue !\nen: Welcome!\nfr: « deux-points : inclus »\n";
  CHECK(written.See("recente"));
  CHECK_FALSE(written.See("recente"));
  CHECK(written.See("moyenne"));
  REQUIRE(moonclient::SaveMotdMemory(folder.path(), written));

  MotdMemory read;
  moonclient::LoadMotdMemory(folder.path(), read);
  CHECK(read.welcome_hidden == written.welcome_hidden);
  CHECK(read.seen_news == written.seen_news);
}

TEST_CASE("Accueil : il paraît avec l'accueil et les trois nouveautés neuves les plus récentes",
          "[app][accueil]") {
  const TempDirectory folder;
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), TableOf(kTable));
  stage.StartSession(windows, kToday);
  REQUIRE(windows.window.open);
  CHECK(windows.window.fades);

  stage.Advance(windows, {}, kStartMs);
  CHECK(windows.view.welcome.size() == 2);
  CHECK_FALSE(windows.view.welcome_hidden);
  // L'expirée est sautée ; la plus ancienne dépasse les trois.
  REQUIRE(windows.view.news.size() == moonclient::kMotdFreshNewsShown);
  CHECK(windows.view.news[0].title == "Récente");
  CHECK(windows.view.news[1].title == "Moyenne");
  CHECK(windows.view.news[2].title == "Ancienne");
  CHECK(windows.view.news[0].fresh);
  CHECK(windows.view.news[0].button == "Essayer");
  CHECK(windows.view.news[1].button.empty());
  CHECK(windows.now_ms == kStartMs);
}

TEST_CASE("Accueil : fermé, ce qu'il montrait est vu, et ne reparaît plus de lui-même",
          "[app][accueil]") {
  const TempDirectory folder;
  {
    MotdStage stage;
    MotdWindows windows;
    stage.See(folder.path(), TableOf(kTable));
    stage.StartSession(windows, kToday);
    stage.Advance(windows, {}, kStartMs);
    // L'accueil masqué, puis l'encart fermé.
    windows.answer.welcome_hidden = true;
    stage.Advance(windows, {}, kStartMs);
    Close(stage, windows);
    CHECK(stage.memory().Saw("recente"));
    CHECK(stage.memory().Saw("ancienne"));
    CHECK_FALSE(stage.memory().Saw("plus-ancienne"));
  }
  // LA PARTIE SUIVANTE : relue du disque, seule la plus ancienne reste neuve.
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), TableOf(kTable));
  stage.StartSession(windows, kToday);
  REQUIRE(windows.window.open);
  stage.Advance(windows, {}, kStartMs);
  CHECK(windows.view.welcome.empty());
  REQUIRE(windows.view.news.size() == 1);
  CHECK(windows.view.news[0].title == "Plus ancienne");
  Close(stage, windows);

  // ET LA SUIVANTE N'A PLUS RIEN À DIRE.
  stage.StartSession(windows, kToday);
  CHECK_FALSE(windows.window.open);
}

TEST_CASE("Accueil : masqué, il reparaît dès que son texte change", "[app][accueil]") {
  const TempDirectory folder;
  constexpr std::string_view kBefore = "version: 1\nwelcome:\n  - \"Bienvenue !\"\n";
  constexpr std::string_view kAfter = "version: 1\nwelcome:\n  - \"Bienvenue à tous !\"\n";
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), TableOf(kBefore));
  stage.StartSession(windows, kToday);
  REQUIRE(windows.window.open);
  windows.answer.welcome_hidden = true;
  stage.Advance(windows, {}, kStartMs);
  CHECK(windows.view.welcome_hidden);
  Close(stage, windows);

  stage.See(folder.path(), TableOf(kBefore));
  stage.StartSession(windows, kToday);
  CHECK_FALSE(windows.window.open);

  stage.See(folder.path(), TableOf(kAfter));
  stage.StartSession(windows, kToday);
  CHECK(windows.window.open);
}

TEST_CASE("Accueil : /motd rouvre tout, sans fondu, et le bouton tape sa ligne", "[app][accueil]") {
  const TempDirectory folder;
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), TableOf(kTable));
  stage.StartSession(windows, kToday);
  Close(stage, windows);

  windows.open_asked = true;
  stage.Advance(windows, {}, kStartMs);
  REQUIRE(windows.window.open);
  CHECK_FALSE(windows.window.fades);
  // L'accueil, et toutes les nouveautés, expirée comprise.
  CHECK(windows.view.welcome.size() == 2);
  REQUIRE(windows.view.news.size() == 5);
  CHECK_FALSE(windows.view.news[0].fresh);
  CHECK(windows.view.news[4].fresh);

  windows.answer.button_of = 0;
  stage.Advance(windows, {}, kStartMs);
  CHECK(stage.TakeCommand() == "/navi");
  CHECK_FALSE(stage.TakeCommand().has_value());
  CHECK_FALSE(stage.TakeAddress().has_value());
}

TEST_CASE("Accueil : une adresse en https donne un bouton qui l'ouvre, et rien d'autre",
          "[app][accueil]") {
  const TempDirectory folder;
  MotdStage stage;
  MotdWindows windows;
  stage.See(folder.path(), TableOf(R"(
version: 1
news:
  - id: "forum"
    date: "2026-11-30"
    title: "Le post du forum"
    url: "https://forum.example/viewtopic.php?t=12"
  - id: "nommee"
    date: "2026-11-29"
    title: "Bouton nommé"
    url: "https://forum.example/t=13"
    button: { fr: "Voir le post", en: "See the post" }
)"));
  stage.StartSession(windows, kToday);
  stage.Advance(windows, {}, kStartMs);
  REQUIRE(windows.view.news.size() == 2);
  CHECK(windows.view.news[0].button == "Lire la suite");
  CHECK(windows.view.news[1].button == "Voir le post");

  windows.answer.button_of = 0;
  stage.Advance(windows, {}, kStartMs);
  CHECK(stage.TakeAddress() == "https://forum.example/viewtopic.php?t=12");
  CHECK_FALSE(stage.TakeAddress().has_value());
  CHECK_FALSE(stage.TakeCommand().has_value());
}

TEST_CASE("Accueil : une adresse hors https, ou à côté d'une commande, écarte la nouveauté",
          "[app][accueil]") {
  const MotdTable table = TableOf(R"(
version: 1
news:
  - id: "http"
    date: "2026-11-01"
    title: "En clair"
    url: "http://forum.example/"
  - id: "fichier"
    date: "2026-11-01"
    title: "Un fichier"
    url: "file:///C:/Windows/System32/calc.exe"
  - id: "les-deux"
    date: "2026-11-01"
    title: "Les deux"
    command: "/navi"
    url: "https://forum.example/"
  - id: "bonne"
    date: "2026-11-01"
    title: "Bonne"
    url: "https://forum.example/"
)");
  REQUIRE(table.news().size() == 1);
  CHECK(table.news()[0].id == "bonne");
  CHECK(table.refused().size() == 3);
}

TEST_CASE("Accueil : le fondu suit la lecture, et la retient", "[app][accueil]") {
  ro::ui::MotdWindowState state{.open = true, .fades = true, .reading_since_ms = kStartMs};
  CHECK(ro::ui::MotdOpacity(state, kStartMs + ro::ui::kMotdHoldMs) == 1.0F);
  const float midway =
      ro::ui::MotdOpacity(state, kStartMs + ro::ui::kMotdHoldMs + ro::ui::kMotdFadeMs / 2);
  CHECK(midway > 0.0F);
  CHECK(midway < 1.0F);
  CHECK(ro::ui::MotdOpacity(state, kStartMs + ro::ui::kMotdHoldMs + ro::ui::kMotdFadeMs) == 0.0F);
  state.fades = false;
  CHECK(ro::ui::MotdOpacity(state, kStartMs + ro::ui::kMotdHoldMs + ro::ui::kMotdFadeMs) == 1.0F);
}
