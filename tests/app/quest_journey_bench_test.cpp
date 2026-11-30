// LE COÛT DU SUIVI DES ÉTAPES RECOMMANDÉES, mesuré sur les tables livrées : ce
// que le panneau recompose à chaque image pour une étape suivie — le parcours
// de son affiche, ses fiches de l'atlas, où l'on en est —, et ce que l'onglet
// « En cours » recompose pour toutes les affiches.
//
// Un banc, lancé à la main : il mesure, il ne juge pas. Ses chiffres ne valent
// que pour la configuration bâtie (Debug ou Release), qu'il faut citer avec eux.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "quest/quest_atlas.h"
#include "quest/quest_catalog.h"
#include "quest/quest_chain.h"
#include "quest/quest_chain_attach.h"
#include "quest/quest_chain_view.h"
#include "quest/recommended_catalog.h"

namespace {

// Assez de tours pour lisser l'horloge ; une image n'en fait qu'un.
constexpr int kRounds = 200;
// Chaque variable d'épisode à cette valeur : la plupart des étapes en cours,
// donc le guide, les fiches et le rang composés partout.
constexpr std::int32_t kEveryVariable = 2;
constexpr double kMicrosPerMilli = 1000.0;

[[nodiscard]] std::string ReadTable(const char* name) {
  const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / ".." / ".." /
                                     "dist" / "data" / "yaml_files" / name;
  std::ifstream file(path, std::ios::binary);
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

}  // namespace

TEST_CASE("Banc du journal : recomposer le parcours d'une étape suivie",
          "[quest_journey][.bench]") {
  auto quests = moonclient::QuestCatalog::Parse(ReadTable("quests.yml"), "fr");
  REQUIRE(quests.has_value());
  auto posters = moonclient::RecommendedCatalog::Parse(ReadTable("recommended_quests.yml"), "fr");
  REQUIRE(posters.has_value());
  REQUIRE(posters->ApplyGuides(ReadTable("recommended_guides.yml")).has_value());
  auto atlas = moonclient::QuestAtlas::Parse(ReadTable("quest_atlas.yml"));
  REQUIRE(atlas.has_value());

  std::vector<std::string> names;
  for (const moonclient::RecommendedQuest& poster : posters->entries()) {
    if (poster.chain.has_value()) {
      moonclient::CollectQuestChainVariables(*poster.chain, names);
    }
  }
  std::vector<std::pair<std::string, std::int32_t>> variables;
  for (const std::string& name : names) {
    variables.emplace_back(name, kEveryVariable);
  }
  const moonclient::QuestChainFacts facts{.variables = variables};

  using Clock = std::chrono::steady_clock;
  moonclient::QuestChainBuffers buffers;
  double every_poster_ms = 0.0;
  double worst_poster_ms = 0.0;
  std::size_t chains = 0;
  std::size_t steps = 0;
  for (const moonclient::RecommendedQuest& poster : posters->entries()) {
    if (!poster.chain.has_value()) {
      continue;
    }
    const Clock::time_point before = Clock::now();
    for (int round = 0; round < kRounds; ++round) {
      static_cast<void>(moonclient::ComposeQuestChain(*poster.chain, facts, buffers));
      moonclient::AttachAtlasLinks(*poster.chain, *atlas, &*quests, facts, buffers);
      moonclient::AttachStepProgress(*poster.chain, &*atlas, &*quests, facts, buffers);
    }
    const double one_ms =
        std::chrono::duration<double, std::milli>(Clock::now() - before).count() / kRounds;
    every_poster_ms += one_ms;
    worst_poster_ms = std::max(worst_poster_ms, one_ms);
    ++chains;
    steps += poster.chain->steps.size();
  }
  REQUIRE(chains > 0);
  WARN(std::format(
      "banc du journal : {} parcours, {} étapes ; une étape suivie coûte au pire "
      "{:.1f} µs par image, l'onglet « En cours » {:.1f} µs pour tous les parcours",
      chains, steps, worst_poster_ms * kMicrosPerMilli, every_poster_ms * kMicrosPerMilli));
}
