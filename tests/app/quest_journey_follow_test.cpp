// CE QUE L'AVANCÉE CHANGE AU SUIVI DES ÉTAPES : ce que le journal cesse de
// montrer, ce qui avance, ce qui s'achève, et l'étape qui prend la suite.

#include "quest/quest_journey_follow.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::QuestChain;
using moonclient::QuestChainFacts;
using moonclient::QuestChainLine;
using moonclient::QuestChainStep;
using moonclient::QuestJourneyNews;
using moonclient::QuestStepMark;
using moonclient::QuestStepState;

namespace {

using Variables = std::vector<std::pair<std::string, std::int32_t>>;

constexpr std::size_t kA = 0;
constexpr std::size_t kB = 1;
constexpr std::size_t kC = 2;
constexpr std::size_t kD = 3;
constexpr std::size_t kE = 4;

// Une ligne « a, puis b et c dans l'ordre qu'on veut, puis d », et une seconde
// ligne dont l'étape e attend a. L'étape a se suit par sa variable.
QuestChain TwoLines() {
  QuestChain chain;
  chain.steps = {
      QuestChainStep{.key = "a", .quests = {1}, .variable = "ep_a", .done_at = 10},
      QuestChainStep{.key = "b", .quests = {2}, .after = {"a"}},
      QuestChainStep{.key = "c", .quests = {3}, .after = {"a"}},
      QuestChainStep{.key = "d", .quests = {4}, .after = {"b", "c"}},
      QuestChainStep{.key = "e", .quests = {5}, .variable = "ep_e", .done_at = 10, .after = {"a"}}};
  chain.lines = {QuestChainLine{.key = "main", .stops = {{kA}, {kB, kC}, {kD}}},
                 QuestChainLine{.key = "branch", .stops = {{kE}}}};
  return chain;
}

std::vector<QuestStepMark> Marks(const QuestChain& chain, const Variables& variables,
                                 const std::vector<std::uint32_t>& active = {},
                                 const std::vector<std::uint32_t>& finished = {},
                                 int base_level = 0) {
  return moonclient::MarkQuestChain(chain, QuestChainFacts{.active_quests = active,
                                                           .finished_quests = finished,
                                                           .variables = variables,
                                                           .base_level = base_level});
}

}  // namespace

TEST_CASE("suivi des étapes : une étape qui commence sans quête au journal n'y est pas montrée",
          "[quest_journey]") {
  const QuestChain chain = TwoLines();
  const std::vector<QuestStepMark> idle = Marks(chain, {});
  const std::vector<QuestStepMark> started = Marks(chain, {{"ep_a", 3}});
  REQUIRE(started[kA].state == QuestStepState::kInProgress);
  CHECK(started[kA].value == 3);
  CHECK_FALSE(started[kA].in_journal);
  const QuestJourneyNews news = moonclient::CompareQuestChainMarks(chain, idle, started);
  CHECK(news.unseen == std::vector<std::size_t>{kA});
  CHECK(news.advanced.empty());
  CHECK(news.finished.empty());
  // DÉJÀ DANS CE CAS au relevé d'avant : ce n'est plus une nouvelle.
  CHECK(moonclient::CompareQuestChainMarks(chain, started, started).unseen.empty());
}

TEST_CASE("suivi des étapes : sa quête au journal la montre, sa quête effacée ne la montre plus",
          "[quest_journey]") {
  const QuestChain chain = TwoLines();
  const std::vector<QuestStepMark> idle = Marks(chain, {});
  const std::vector<QuestStepMark> in_journal = Marks(chain, {{"ep_a", 3}}, {1});
  CHECK(in_journal[kA].in_journal);
  CHECK(moonclient::CompareQuestChainMarks(chain, idle, in_journal).unseen.empty());
  // LE SERVEUR EFFACE LA QUÊTE, la variable dit toujours « en cours ».
  const std::vector<QuestStepMark> erased = Marks(chain, {{"ep_a", 3}});
  CHECK(moonclient::CompareQuestChainMarks(chain, in_journal, erased).unseen ==
        std::vector<std::size_t>{kA});
}

TEST_CASE("suivi des étapes : une valeur qui change est une avancée, l'achèvement une fin",
          "[quest_journey]") {
  const QuestChain chain = TwoLines();
  const std::vector<QuestStepMark> at_three = Marks(chain, {{"ep_a", 3}});
  const std::vector<QuestStepMark> at_five = Marks(chain, {{"ep_a", 5}});
  const QuestJourneyNews moved = moonclient::CompareQuestChainMarks(chain, at_three, at_five);
  CHECK(moved.advanced == std::vector<std::size_t>{kA});
  CHECK(moved.unseen.empty());
  CHECK(moved.finished.empty());
  const std::vector<QuestStepMark> done = Marks(chain, {{"ep_a", 10}});
  const QuestJourneyNews ended = moonclient::CompareQuestChainMarks(chain, at_five, done);
  CHECK(ended.finished == std::vector<std::size_t>{kA});
  CHECK(ended.advanced.empty());
  CHECK(moonclient::CompareQuestChainMarks(chain, done, done).finished.empty());
}

TEST_CASE(
    "suivi des étapes : une étape empruntée ne fait pas de nouvelle, deux relevés "
    "étrangers non plus",
    "[quest_journey]") {
  QuestChain chain = TwoLines();
  constexpr std::uint32_t kOtherPoster = 7;
  chain.steps[kE].home_entry_id = kOtherPoster;
  const std::vector<QuestStepMark> idle = Marks(chain, {{"ep_a", 10}});
  const std::vector<QuestStepMark> started = Marks(chain, {{"ep_a", 10}, {"ep_e", 2}});
  REQUIRE(started[kE].state == QuestStepState::kInProgress);
  CHECK(moonclient::CompareQuestChainMarks(chain, idle, started).unseen.empty());
  const std::vector<QuestStepMark> shorter(started.begin(), started.begin() + 2);
  CHECK(moonclient::CompareQuestChainMarks(chain, shorter, started).finished.empty());
}

TEST_CASE("suivi des étapes : la suite se prend sur la ligne, à l'arrêt puis aux suivants",
          "[quest_journey]") {
  const QuestChain chain = TwoLines();
  // a ACHEVÉE : b et c s'ouvrent, la première du fichier prend la suite.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}), kA) == kB);
  // EN COURS PASSE AVANT DISPONIBLE.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}, {3}), kA) == kC);
  // b ACHEVÉE, sa voisine d'arrêt reste à faire.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}, {}, {2}), kB) == kC);
  // L'ARRÊT ENTIER ACHEVÉ : le suivant.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}, {}, {2, 3}), kC) == kD);
  // LA LIGNE FINIE, et personne ne l'attendait : rien.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}, {}, {2, 3, 4}), kD) ==
        std::nullopt);
}

TEST_CASE("suivi des étapes : une suite fermée ne se propose pas, une annexe passe après",
          "[quest_journey]") {
  QuestChain chain = TwoLines();
  constexpr int kLevelAsked = 99;
  constexpr int kLevelHeld = 50;
  chain.steps[kD].base_level = kLevelAsked;
  // d ATTEND UN NIVEAU : après c, rien ne prend la suite.
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}, {}, {2, 3}, kLevelHeld),
                                  kC) == std::nullopt);
  chain.steps[kB].side = true;
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}), kA) == kC);
}

TEST_CASE("suivi des étapes : à défaut de suite sur sa ligne, une étape qui l'attendait",
          "[quest_journey]") {
  // Une ligne d'une seule étape ; l'étape de l'autre ligne l'attendait.
  constexpr std::size_t kWaiting = 1;
  QuestChain chain;
  chain.steps = {QuestChainStep{.key = "a", .quests = {1}, .variable = "ep_a", .done_at = 10},
                 QuestChainStep{.key = "e", .quests = {5}, .after = {"a"}}};
  chain.lines = {QuestChainLine{.key = "main", .stops = {{kA}}},
                 QuestChainLine{.key = "branch", .stops = {{kWaiting}}}};
  CHECK(moonclient::NextStepAfter(chain, Marks(chain, {{"ep_a", 10}}), kA) == kWaiting);
  // UN RELEVÉ D'UN AUTRE PARCOURS ne dit rien.
  CHECK(moonclient::NextStepAfter(chain, std::vector<QuestStepMark>(3), kA) == std::nullopt);
}

TEST_CASE("suivi des étapes : une étape achevée sait toutes ses quêtes faites, pas une marque",
          "[quest_journey]") {
  QuestChain chain = TwoLines();
  chain.steps[kA].quests = {1, 11, 12};
  constexpr std::uint32_t kOtherPoster = 7;
  // a ACHEVÉE PAR SA VARIABLE : ses trois quêtes, effacées ou non par le serveur.
  std::vector<std::uint32_t> done;
  moonclient::CollectQuestsOfDoneSteps(chain, Marks(chain, {{"ep_a", 10}}), done);
  CHECK(done == std::vector<std::uint32_t>{1, 11, 12});
  // EN COURS, elle ne prouve rien.
  done.clear();
  moonclient::CollectQuestsOfDoneSteps(chain, Marks(chain, {{"ep_a", 5}}), done);
  CHECK(done.empty());
  // b AU JOURNAL prouve a, qu'elle demande : la déduction vaut preuve.
  chain.steps[kA].variable.clear();
  moonclient::CollectQuestsOfDoneSteps(chain, Marks(chain, {}, {2}), done);
  CHECK(done == std::vector<std::uint32_t>{1, 11, 12});
  // MARQUÉE PAR LE JOUEUR : sa marque ne vaut que pour le parcours.
  done.clear();
  const std::vector<std::string> marked = {"a"};
  moonclient::CollectQuestsOfDoneSteps(
      chain, moonclient::MarkQuestChain(chain, QuestChainFacts{.marked_steps = marked}), done);
  CHECK(done.empty());
  // EMPRUNTÉE À UNE AUTRE AFFICHE : son affiche la relève.
  chain.steps[kA].home_entry_id = kOtherPoster;
  moonclient::CollectQuestsOfDoneSteps(chain, Marks(chain, {}, {}, {1}), done);
  CHECK(done.empty());
  // UN RELEVÉ D'UN AUTRE PARCOURS ne dit rien.
  moonclient::CollectQuestsOfDoneSteps(chain, std::vector<QuestStepMark>(2), done);
  CHECK(done.empty());
}
