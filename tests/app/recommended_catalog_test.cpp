// LES QUÊTES RECOMMANDÉES : l'ordre du fichier, la langue des textes et des
// blocs, les affiches mal formées, et le fichier livré avec le client.

#include "quest/recommended_catalog.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::RecommendedCatalog;

namespace {

constexpr const char* kSample = R"(version: 1
language: en
recommended:
  99:
    title: { fr: "Épisode 15", en: "Episode 15" }
    summary: "Science"
    icon: ep
    image: reco_99.bmp
    npc: { sprite: SPR, map: moc_para01, x: 38, y: 175 }
    blocks:
    - { fr: "ligne 1\nligne 2", en: "line 1\nline 2" }
    - "^3275f0Conditions^000000"
  12:
    title: "Plus ancienne, mais après"
  13: "pas une table"
  14:
    summary: "sans titre"
)";

}  // namespace

TEST_CASE("une affiche se lit dans la langue du joueur, dans l'ordre du fichier",
          "[recommended_catalog]") {
  auto catalog = RecommendedCatalog::Parse(kSample, "fr");
  REQUIRE(catalog.has_value());
  REQUIRE(catalog->entries().size() == 2);
  // L'ORDRE DU FICHIER, pas celui des clés : c'est celui de l'onglet.
  CHECK(catalog->entries()[0].entry_id == 99);
  CHECK(catalog->entries()[1].entry_id == 12);
  const auto* entry = catalog->Find(99);
  REQUIRE(entry != nullptr);
  CHECK(entry->title == "Épisode 15");
  CHECK(entry->summary == "Science");
  CHECK(entry->icon == "ep");
  CHECK(entry->image == "reco_99.bmp");
  REQUIRE(entry->npc.has_value());
  CHECK(entry->npc->map_name == "moc_para01");
  CHECK(entry->npc->cell_y == 175);
  REQUIRE(entry->blocks.size() == 2);
  CHECK(entry->blocks[0] == "ligne 1\nligne 2");
  CHECK(entry->blocks[1] == "^3275f0Conditions^000000");
  CHECK(RecommendedCatalog::Parse(kSample, "en")->Find(99)->blocks[0] == "line 1\nline 2");
  CHECK(catalog->Find(7) == nullptr);
}

TEST_CASE("une affiche mal formée est écartée seule, un fichier faux est refusé",
          "[recommended_catalog]") {
  auto catalog = RecommendedCatalog::Parse(kSample, "fr");
  REQUIRE(catalog.has_value());
  CHECK(catalog->skipped() == 2);
  CHECK_FALSE(RecommendedCatalog::Parse("version: 2\nrecommended: {}\n", "fr").has_value());
  CHECK_FALSE(RecommendedCatalog::Parse("a: [1, 2\n  b: }{", "fr").has_value());
  CHECK(RecommendedCatalog::Parse("version: 1\n", "fr")->entries().empty());
}

TEST_CASE("les recommandations livrées avec le client se relisent en entier",
          "[recommended_catalog]") {
  const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / ".." / ".." /
                                     "dist" / "data" / "yaml_files" / "recommended_quests.yml";
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  std::ostringstream text;
  text << file.rdbuf();
  for (const char* language : {"fr", "en", "es"}) {
    auto catalog = RecommendedCatalog::Parse(text.str(), language);
    REQUIRE(catalog.has_value());
    CHECK(catalog->skipped() == 0);
    REQUIRE_FALSE(catalog->entries().empty());
    for (const auto& entry : catalog->entries()) {
      CHECK_FALSE(entry.title.empty());
      CHECK(entry.npc.has_value());
      CHECK_FALSE(entry.blocks.empty());
    }
  }
}

namespace {

constexpr const char* kChained = R"(version: 1
language: en
recommended:
  5:
    title: "Avec parcours"
    chain:
      title: { fr: "Le parcours", en: "The journey" }
      steps:
        start:
          title: Start
          episode: "13.1"
          hint: { fr: "Partez", en: "Go" }
          npc: { sprite: S, map: prontera, x: 1, y: 2 }
          quests: [10, 11]
          finished_by: [11]
          variable: ep_start
          done_at: 100
          started_at: 5
        next:
          title: Next
          after: [start]
          after_started: [start]
          needs: 1
          base_level: 70
          side: true
      lines:
      - key: main
        title: { fr: "Ligne", en: "Line" }
        color: "1D9E75"
        stops: [start, [next]]
  6:
    title: "Arrêt inconnu"
    chain:
      steps: { a: { title: A } }
      lines: [ { color: "000000", stops: [b] } ]
  7:
    title: "Couleur illisible"
    chain:
      steps: { a: { title: A } }
      lines: [ { color: "#12", stops: [a] } ]
  8:
    title: "Demande inconnue"
    chain:
      steps: { a: { title: A, after: [z] } }
      lines: [ { color: "000000", stops: [a] } ]
)";

}  // namespace

TEST_CASE("un parcours se lit avec ses étapes et ses lignes", "[recommended_catalog]") {
  auto catalog = RecommendedCatalog::Parse(kChained, "fr");
  REQUIRE(catalog.has_value());
  // UN PARCOURS FAUX ÉCARTE SON AFFICHE : un arrêt, une couleur, une demande.
  CHECK(catalog->skipped() == 3);
  const auto* entry = catalog->Find(5);
  REQUIRE(entry != nullptr);
  REQUIRE(entry->chain.has_value());
  const moonclient::QuestChain& chain = *entry->chain;
  CHECK(chain.title == "Le parcours");
  REQUIRE(chain.steps.size() == 2);
  CHECK(chain.steps[0].key == "start");
  CHECK(chain.steps[0].hint == "Partez");
  CHECK(chain.steps[0].quests == std::vector<std::uint32_t>{10, 11});
  CHECK(chain.steps[0].finished_by == std::vector<std::uint32_t>{11});
  CHECK(chain.steps[0].variable == "ep_start");
  CHECK(chain.steps[0].done_at == 100);
  REQUIRE(chain.steps[0].npc.has_value());
  CHECK(chain.steps[0].npc->map_name == "prontera");
  CHECK(chain.steps[1].after == std::vector<std::string>{"start"});
  CHECK(chain.steps[1].after_started == std::vector<std::string>{"start"});
  CHECK(chain.steps[1].needs == 1);
  CHECK(chain.steps[1].base_level == 70);
  CHECK(chain.steps[1].side);
  CHECK_FALSE(chain.steps[0].side);
  // Sans `done_at`, une variable posée à 1 suffit.
  CHECK(chain.steps[1].done_at == 1);
  CHECK(chain.steps[0].started_at == 5);
  CHECK(chain.steps[1].started_at == 1);
  REQUIRE(chain.lines.size() == 1);
  CHECK(chain.lines[0].title == "Ligne");
  CHECK(chain.lines[0].color_rgb == 0x1D9E75U);
  // Un arrêt seul ou une liste : les deux formes se lisent.
  REQUIRE(chain.lines[0].stops.size() == 2);
  CHECK(chain.lines[0].stops[0] == std::vector<std::size_t>{0});
  CHECK(chain.lines[0].stops[1] == std::vector<std::size_t>{1});
  CHECK(chain.LineOf(1) == std::optional<std::size_t>{0});
}

TEST_CASE("le guide d'une étape se lit par valeur croissante", "[recommended_catalog]") {
  constexpr const char* kGuided = R"(version: 1
language: en
recommended:
  1:
    title: "Guidée"
    chain:
      steps:
        walk:
          title: Walk
          variable: ep_walk
          guide:
            20: { map: late, x: 1, y: 2 }
            5: [{ map: early, x: 3, y: 4, name: "Hisie" }, { map: other, x: 5, y: 6 }]
            30: []
      lines: [ { color: "000000", stops: [walk] } ]
)";
  auto catalog = RecommendedCatalog::Parse(kGuided, "fr");
  REQUIRE(catalog.has_value());
  const auto* entry = catalog->Find(1);
  REQUIRE(entry != nullptr);
  const auto& guide = entry->chain->steps[0].guide;
  REQUIRE(guide.size() == 3);
  // UN PNJ SEUL OU UNE LISTE : les deux formes se lisent ; vide, PNJ inconnu.
  CHECK(guide[0].from_value == 5);
  REQUIRE(guide[0].npcs.size() == 2);
  CHECK(guide[0].npcs[0].map_name == "early");
  CHECK(guide[0].npcs[0].name == "Hisie");
  CHECK(guide[0].npcs[1].map_name == "other");
  CHECK(guide[1].from_value == 20);
  REQUIRE(guide[1].npcs.size() == 1);
  CHECK(guide[1].npcs[0].cell_y == 2);
  CHECK(guide[2].from_value == 30);
  CHECK(guide[2].npcs.empty());
  // Une entrée sans lieu écarte l'affiche plutôt que de guider vers nulle part.
  constexpr std::string_view kLatePlace = "{ map: late, x: 1, y: 2 }";
  std::string broken = kGuided;
  broken.replace(broken.find(kLatePlace), kLatePlace.size(), "nowhere");
  auto refused = RecommendedCatalog::Parse(broken, "fr");
  REQUIRE(refused.has_value());
  CHECK(refused->skipped() == 1);
}

TEST_CASE("les guides relevés s'ajoutent sans écraser un guide écrit à la main",
          "[recommended_catalog]") {
  constexpr const char* kSteps = R"(version: 1
language: en
recommended:
  1:
    title: "Deux étapes"
    chain:
      steps:
        hand:
          title: Hand
          variable: ep_hand
          guide: { 1: { map: written, x: 1, y: 1 } }
        found:
          title: Found
          variable: ep_found
      lines: [ { color: "000000", stops: [hand, found] } ]
)";
  constexpr const char* kGuides = R"(version: 1
guides:
  1:
    hand:
      1: {map: relevee, x: 2, y: 2}
    found:
      4: {map: relevee, x: 3, y: 5, name: "Mayor"}
    unknown:
      1: {map: nowhere, x: 0, y: 0}
  9:
    hand:
      1: {map: nowhere, x: 0, y: 0}
)";
  auto catalog = RecommendedCatalog::Parse(kSteps, "fr");
  REQUIRE(catalog.has_value());
  const auto guided = catalog->ApplyGuides(kGuides);
  REQUIRE(guided.has_value());
  CHECK(*guided == 1);
  const auto& steps = catalog->Find(1)->chain->steps;
  REQUIRE(steps[0].guide.size() == 1);
  CHECK(steps[0].guide[0].npcs.at(0).map_name == "written");
  REQUIRE(steps[1].guide.size() == 1);
  CHECK(steps[1].guide[0].from_value == 4);
  CHECK(steps[1].guide[0].npcs.at(0).cell_y == 5);
  CHECK(steps[1].guide[0].npcs.at(0).name == "Mayor");
  CHECK_FALSE(catalog->ApplyGuides("version: 2\nguides: {}\n").has_value());
}

TEST_CASE("les guides livrés avec le client se relisent", "[recommended_catalog]") {
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path() / ".." / "..";
  const auto read = [](const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
  };
  const std::filesystem::path tables = root / "dist" / "data" / "yaml_files";
  auto catalog = RecommendedCatalog::Parse(read(tables / "recommended_quests.yml"), "fr");
  REQUIRE(catalog.has_value());
  const auto guided = catalog->ApplyGuides(read(tables / "recommended_guides.yml"));
  REQUIRE(guided.has_value());
  CHECK(*guided > 0);
}

TEST_CASE("une étape attendue sur une autre affiche s'emprunte à celle-ci",
          "[recommended_catalog]") {
  constexpr const char* kShared = R"(version: 1
language: en
recommended:
  1:
    title: "Premier"
    chain:
      steps: { start: { title: Start, quests: [10] } }
      lines: [ { color: "000000", stops: [start] } ]
  2:
    title: "Suite"
    chain:
      steps: { next: { title: Next, after: [start] } }
      lines: [ { color: "000000", stops: [next] } ]
  3:
    title: "Clé reprise"
    chain:
      steps: { start: { title: Again } }
      lines: [ { color: "000000", stops: [start] } ]
)";
  auto catalog = RecommendedCatalog::Parse(kShared, "fr");
  REQUIRE(catalog.has_value());
  // UNE CLÉ DÉJÀ PORTÉE par une affiche précédente écarte la suivante.
  CHECK(catalog->skipped() == 1);
  CHECK(catalog->Find(3) == nullptr);
  const auto* first = catalog->Find(1);
  REQUIRE(first != nullptr);
  CHECK(first->chain->steps.size() == 1);
  const auto* second = catalog->Find(2);
  REQUIRE(second != nullptr);
  const moonclient::QuestChain& chain = *second->chain;
  REQUIRE(chain.steps.size() == 2);
  CHECK(chain.steps[0].home_entry_id == 0);
  // L'EMPRUNTÉE vient après, sur aucune ligne, avec son affiche.
  CHECK(chain.steps[1].key == "start");
  CHECK(chain.steps[1].home_entry_id == 1);
  CHECK(chain.steps[1].quests == std::vector<std::uint32_t>{10});
  CHECK_FALSE(chain.LineOf(1).has_value());
}

TEST_CASE("les parcours livrés placent chacune de leurs étapes sur une ligne",
          "[recommended_catalog]") {
  const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / ".." / ".." /
                                     "dist" / "data" / "yaml_files" / "recommended_quests.yml";
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.good());
  std::ostringstream text;
  text << file.rdbuf();
  for (const char* language : {"fr", "en", "es"}) {
    auto catalog = RecommendedCatalog::Parse(text.str(), language);
    REQUIRE(catalog.has_value());
    CHECK(catalog->skipped() == 0);
    // CHAQUE ÉPISODE PORTE SES ÉTAPES : 13.1 ne déroule plus celles de 13.2,
    // 13.3 ni 14.3.
    for (const auto& [entry_id, own_steps] :
         {std::pair{113U, 7U}, std::pair{132U, 3U}, std::pair{133U, 3U}, std::pair{141U, 5U},
          std::pair{142U, 6U}, std::pair{143U, 4U}, std::pair{99U, 11U}, std::pair{98U, 7U},
          std::pair{97U, 8U}, std::pair{96U, 8U}, std::pair{86U, 9U}, std::pair{80U, 8U}}) {
      INFO(entry_id);
      const auto* entry = catalog->Find(entry_id);
      REQUIRE(entry != nullptr);
      REQUIRE(entry->chain.has_value());
      CHECK(std::ranges::count(entry->chain->steps, 0U,
                               &moonclient::QuestChainStep::home_entry_id) == own_steps);
    }
    for (const auto& entry : catalog->entries()) {
      if (!entry.chain.has_value()) {
        continue;
      }
      const moonclient::QuestChain& chain = *entry.chain;
      CHECK_FALSE(chain.title.empty());
      for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
        INFO(entry.entry_id << " " << chain.steps[rank].key);
        CHECK(chain.LineOf(rank).has_value() == (chain.steps[rank].home_entry_id == 0));
        CHECK_FALSE(chain.steps[rank].hint.empty());
        CHECK(chain.steps[rank].npc.has_value());
      }
    }
  }
}

TEST_CASE("les détours d'une étape se lisent", "[recommended_catalog]") {
  constexpr const char* kDetoured = R"(version: 1
language: en
recommended:
  1:
    title: "Affiche"
    chain:
      steps:
        a: { title: A, variable: ep_a, done_at: 14, detours: [61, 62] }
        b: { title: B, variable: ep_b, done_at: 5 }
      lines: [ { color: "000000", stops: [a, b] } ]
)";
  auto catalog = RecommendedCatalog::Parse(kDetoured, "en");
  REQUIRE(catalog.has_value());
  const auto* poster = catalog->Find(1);
  REQUIRE(poster != nullptr);
  REQUIRE(poster->chain.has_value());
  REQUIRE(poster->chain->steps.size() == 2);
  CHECK(poster->chain->steps[0].detours == std::vector<std::int32_t>{61, 62});
  CHECK(poster->chain->steps[1].detours.empty());
}
