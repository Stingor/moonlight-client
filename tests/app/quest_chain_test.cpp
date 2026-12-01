// LE PARCOURS D'UNE AFFICHE : l'état de chaque étape selon ce que l'on sait du
// personnage — variables d'épisode, quêtes, marques —, ce qui s'en déduit, et
// les étapes proposées.

#include "quest/quest_chain.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "quest/quest_chain_view.h"

using moonclient::QuestChain;
using moonclient::QuestChainFacts;
using moonclient::QuestChainStatus;
using moonclient::QuestChainStep;
using moonclient::QuestChainSuggestions;
using moonclient::QuestStepProof;
using moonclient::QuestStepState;

namespace {

// Un départ, quatre étapes dont une suffit pour le rapport, une étape qu'il
// suffit d'avoir commencée, et une étape de haut niveau.
QuestChain SampleChain() {
  QuestChain chain;
  chain.steps = {
      QuestChainStep{.key = "start", .quests = {10, 11}, .finished_by = {11}},
      QuestChainStep{
          .key = "a", .quests = {20}, .variable = "ep_a", .done_at = 100, .after = {"start"}},
      QuestChainStep{.key = "b", .quests = {30}, .after = {"start"}},
      QuestChainStep{.key = "report", .quests = {40}, .after = {"a", "b"}, .needs = 1},
      QuestChainStep{.key = "ring", .quests = {50}, .after_started = {"report"}},
      QuestChainStep{.key = "high", .quests = {60}, .after = {"start"}, .base_level = 140},
  };
  return chain;
}

}  // namespace

TEST_CASE("parcours : rien de connu, seul le départ est disponible", "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const auto status = QuestChainStatus(chain, QuestChainFacts{});
  CHECK(status[0].state == QuestStepState::kOpen);
  CHECK(status[1].state == QuestStepState::kLocked);
  CHECK(status[3].state == QuestStepState::kLocked);
  // Le niveau inconnu ne ferme rien : seule la suite le fait.
  CHECK_FALSE(status[5].level_short);
}

TEST_CASE("parcours : une quête achevée ouvre la suite, une quête au journal la met en cours",
          "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const std::vector<std::uint32_t> finished = {11};
  const std::vector<std::uint32_t> active = {30};
  const auto status = QuestChainStatus(
      chain, QuestChainFacts{.active_quests = active, .finished_quests = finished});
  CHECK(status[0].state == QuestStepState::kDone);
  CHECK(status[0].proof == QuestStepProof::kQuest);
  CHECK(status[1].state == QuestStepState::kOpen);
  CHECK(status[2].state == QuestStepState::kInProgress);
  // Une seule des deux suffit au rapport, et aucune n'est achevée.
  CHECK(status[3].state == QuestStepState::kLocked);
  CHECK(status[3].after_needed == 1);
  CHECK(status[3].after_done == 0);
  // 10 achevée ne compte pas : seule 11 achève le départ.
  const std::vector<std::uint32_t> only_first = {10};
  CHECK(QuestChainStatus(chain, QuestChainFacts{.finished_quests = only_first})[0].state ==
        QuestStepState::kOpen);
}

TEST_CASE("parcours : la variable d'épisode prime sur les quêtes", "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const std::vector<std::uint32_t> finished = {11, 20};
  std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_a", 15}};
  auto status =
      QuestChainStatus(chain, QuestChainFacts{.finished_quests = finished, .variables = variables});
  // La quête 20 est achevée, mais la variable dit qu'il reste à faire.
  CHECK(status[1].state == QuestStepState::kInProgress);
  variables[0].second = 100;
  status =
      QuestChainStatus(chain, QuestChainFacts{.finished_quests = finished, .variables = variables});
  CHECK(status[1].state == QuestStepState::kDone);
  CHECK(status[1].proof == QuestStepProof::kQuest);
  // Une des deux suffit : le rapport s'ouvre.
  CHECK(status[3].state == QuestStepState::kOpen);
  // UNE VARIABLE À ZÉRO ne dit rien : les quêtes jugent.
  variables[0].second = 0;
  status =
      QuestChainStatus(chain, QuestChainFacts{.finished_quests = finished, .variables = variables});
  CHECK(status[1].state == QuestStepState::kDone);
}

TEST_CASE("parcours : une étape atteinte prouve celles qu'elle demande toutes", "[quest_chain]") {
  const QuestChain chain = SampleChain();
  // Le rapport est au journal : il demande « une des deux », et ne prouve donc
  // ni a ni b ; mais a et b demandent le départ, que rien ne prouve encore.
  const std::vector<std::uint32_t> active = {40};
  auto status = QuestChainStatus(chain, QuestChainFacts{.active_quests = active});
  CHECK(status[3].state == QuestStepState::kInProgress);
  CHECK(status[1].state == QuestStepState::kLocked);
  CHECK(status[2].state == QuestStepState::kLocked);
  // b au journal prouve le départ, qu'elle demande en entier.
  const std::vector<std::uint32_t> on_b = {30};
  status = QuestChainStatus(chain, QuestChainFacts{.active_quests = on_b});
  CHECK(status[0].state == QuestStepState::kDone);
  CHECK(status[0].proof == QuestStepProof::kInferred);
}

TEST_CASE("parcours : sous `started_at`, la variable ne dit rien", "[quest_chain]") {
  QuestChain chain = SampleChain();
  chain.steps[1].started_at = 2;
  std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_a", 1}};
  auto status = QuestChainStatus(chain, QuestChainFacts{.variables = variables});
  // Posée trop tôt : l'étape n'est pas atteinte, et ne prouve donc pas le départ.
  CHECK(status[1].state == QuestStepState::kLocked);
  CHECK(status[0].state == QuestStepState::kOpen);
  variables[0].second = 2;
  status = QuestChainStatus(chain, QuestChainFacts{.variables = variables});
  CHECK(status[1].state == QuestStepState::kInProgress);
  CHECK(status[0].state == QuestStepState::kDone);
}

TEST_CASE("parcours : la déduction ne dément pas une variable qui dit « en cours »",
          "[quest_chain]") {
  // Le rapport, au journal, demande a seule : la déduction porterait sur elle.
  QuestChain chain = SampleChain();
  chain.steps[3].after = {"a"};
  chain.steps[3].needs = 0;
  const std::vector<std::uint32_t> active = {40};
  const std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_a", 15}};
  const auto status =
      QuestChainStatus(chain, QuestChainFacts{.active_quests = active, .variables = variables});
  CHECK(status[3].state == QuestStepState::kInProgress);
  CHECK(status[1].state == QuestStepState::kInProgress);
  // Le départ, que rien ne dit, se déduit toujours de a.
  CHECK(status[0].state == QuestStepState::kDone);
  CHECK(status[0].proof == QuestStepProof::kInferred);
}

TEST_CASE("parcours : la marque du joueur achève, une quête au journal l'emporte",
          "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const std::vector<std::string> marked = {"start", "b"};
  auto status = QuestChainStatus(chain, QuestChainFacts{.marked_steps = marked});
  CHECK(status[0].proof == QuestStepProof::kMarked);
  CHECK(status[2].state == QuestStepState::kDone);
  CHECK(status[3].state == QuestStepState::kOpen);
  const std::vector<std::uint32_t> active = {30};
  status =
      QuestChainStatus(chain, QuestChainFacts{.active_quests = active, .marked_steps = marked});
  CHECK(status[2].state == QuestStepState::kInProgress);
}

TEST_CASE("parcours : une quête d'attente au journal dit l'étape faite, pas en cours",
          "[quest_chain]") {
  // Une instance répétable : 70 est son délai, posé à l'entrée ; 71 sa chasse,
  // effacée à la récompense.
  QuestChain chain;
  chain.steps = {QuestChainStep{.key = "room", .quests = {70, 71}, .side = true}};
  const std::vector<std::uint32_t> waiting = {70};
  auto status = QuestChainStatus(chain, QuestChainFacts{.waiting_quests = waiting});
  CHECK(status[0].state == QuestStepState::kDone);
  CHECK(status[0].proof == QuestStepProof::kQuest);
  CHECK(QuestChainSuggestions(chain, status).empty());
  // Dans l'instance, la chasse au journal la met en cours.
  const std::vector<std::uint32_t> hunting = {71};
  status =
      QuestChainStatus(chain, QuestChainFacts{.active_quests = hunting, .waiting_quests = waiting});
  CHECK(status[0].state == QuestStepState::kInProgress);
}

TEST_CASE("parcours : commencée suffit, et le niveau ferme une étape", "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const std::vector<std::uint32_t> finished = {11};
  const std::vector<std::uint32_t> active = {40};
  auto status = QuestChainStatus(
      chain,
      QuestChainFacts{.active_quests = active, .finished_quests = finished, .base_level = 120});
  CHECK(status[4].state == QuestStepState::kOpen);
  CHECK(status[4].started_done == 1);
  CHECK(status[5].level_short);
  CHECK(status[5].state == QuestStepState::kLocked);
  status = QuestChainStatus(chain, QuestChainFacts{.finished_quests = finished, .base_level = 150});
  CHECK(status[4].state == QuestStepState::kLocked);
  CHECK(status[5].state == QuestStepState::kOpen);
}

TEST_CASE("parcours : la vue dit d'où part une ligne, son avancée, et ce qui se marque",
          "[quest_chain]") {
  QuestChain chain = SampleChain();
  chain.steps[0].hint = "ligne 1\nligne 2";
  chain.lines = {moonclient::QuestChainLine{.title = "Départ", .stops = {{0}}},
                 moonclient::QuestChainLine{.title = "Suite", .stops = {{1, 2}, {3}}}};
  const std::vector<std::uint32_t> finished = {11};
  const std::vector<std::uint32_t> active = {30};
  const std::vector<std::string> marked = {"a"};
  moonclient::QuestChainBuffers buffers;
  const QuestChainFacts facts{
      .active_quests = active, .finished_quests = finished, .marked_steps = marked};
  const ro::ui::QuestChainView& view = moonclient::ComposeQuestChain(chain, facts, buffers);
  REQUIRE(view.steps.size() == chain.steps.size());
  CHECK(view.done == 2);
  CHECK(view.steps[0].hint.size() == 2);
  // Prouvée par sa quête : rien à marquer.
  CHECK_FALSE(view.steps[0].markable);
  // Marquée par le joueur : la marque s'ôte.
  CHECK(view.steps[1].marked);
  CHECK(view.steps[1].markable);
  // En cours : sa quête s'ouvre dans le journal.
  CHECK(view.steps[2].journal_quest_id == 30);
  CHECK_FALSE(view.steps[2].markable);
  REQUIRE(view.lines.size() == 2);
  CHECK(view.lines[1].done == 1);
  CHECK(view.lines[1].total == 3);
  REQUIRE(view.lines[1].stops.size() == 2);
  CHECK(view.lines[1].stops[0].size() == 2);
  // La ligne « Suite » part du départ, qui est sur une autre ligne.
  REQUIRE(view.lines[1].departs_from.size() == 1);
  CHECK(view.lines[1].departs_from[0] == 0);
  CHECK(view.lines[0].departs_from.empty());
  CHECK(view.line_of_step[3] == 1);
  // Les étapes hors ligne n'en ont pas : leur rang est celui d'après la dernière.
  CHECK(view.line_of_step[4] == chain.lines.size());
}

TEST_CASE("parcours : en cours, l'étape montre le PNJ de son avancée", "[quest_chain]") {
  QuestChain chain = SampleChain();
  QuestChainStep& step = chain.steps[1];
  step.npc = moonclient::QuestNpc{.map_name = "depart"};
  // Par valeur croissante, comme la lecture du fichier le rend.
  step.guide = {moonclient::QuestGuideStop{
                    .from_value = 10,
                    .npcs = {moonclient::QuestNpc{
                                 .map_name = "dix", .cell_x = 4, .cell_y = 5, .name = "Hisie"},
                             moonclient::QuestNpc{.map_name = "autre"}}},
                moonclient::QuestGuideStop{.from_value = 20,
                                           .npcs = {moonclient::QuestNpc{.map_name = "vingt"}}},
                moonclient::QuestGuideStop{.from_value = 30}};
  const std::vector<std::uint32_t> finished = {11};
  std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_a", 15}};
  const QuestChainFacts facts{.finished_quests = finished, .variables = variables};
  moonclient::QuestChainBuffers buffers;
  const auto row = [&]() -> const ro::ui::QuestChainStepView& {
    return moonclient::ComposeQuestChain(chain, facts, buffers).steps[1];
  };
  const auto shown = [&]() -> std::string {
    return row().npc.has_value() ? std::string(row().npc->map_name) : "";
  };
  // Chaque arrêt vaut de sa valeur jusqu'au suivant ; ses autres PNJ suivent.
  CHECK(shown() == "dix");
  CHECK(row().npc->label == "Hisie · dix (4, 5)");
  REQUIRE(row().other_npcs.size() == 1);
  CHECK(row().other_npcs[0].map_name == "autre");
  // POUR LE STAFF : la variable, sa valeur et sa plage.
  CHECK(row().variable == "ep_a");
  CHECK(row().variable_value == std::optional<std::int32_t>{15});
  CHECK(row().done_at == 100);
  variables[0].second = 20;
  CHECK(shown() == "vingt");
  CHECK(row().other_npcs.empty());
  // UN ARRÊT SANS PNJ le dit, plutôt que de garder celui d'avant.
  variables[0].second = 35;
  CHECK(shown().empty());
  CHECK(row().npc_unknown);
  // Sous le premier arrêt, le PNJ de départ.
  variables[0].second = 5;
  CHECK(shown() == "depart");
  CHECK_FALSE(row().npc_unknown);
  // Achevée, l'étape redit d'où elle part.
  variables[0].second = 100;
  CHECK(shown() == "depart");
  // Variable inconnue : aucun arrêt, le PNJ de départ.
  variables.clear();
  const QuestChainFacts unknown{.finished_quests = finished, .variables = variables};
  CHECK(moonclient::GuideStopOf(step, unknown) == nullptr);
}

TEST_CASE("parcours : on propose d'abord ce qui est en cours, puis ce qui est disponible",
          "[quest_chain]") {
  const QuestChain chain = SampleChain();
  const std::vector<std::uint32_t> finished = {11};
  const std::vector<std::uint32_t> active = {30};
  const auto status = QuestChainStatus(
      chain, QuestChainFacts{.active_quests = active, .finished_quests = finished});
  const std::vector<std::size_t> suggested = QuestChainSuggestions(chain, status);
  REQUIRE(suggested.size() == 3);
  CHECK(suggested[0] == 2);
  CHECK(suggested[1] == 1);
  CHECK(suggested[2] == 5);
}

TEST_CASE("parcours : une étape empruntée juge ce qui l'attend sans compter dans l'avancée",
          "[quest_chain]") {
  QuestChain chain;
  chain.steps = {
      QuestChainStep{.key = "ring", .quests = {50}, .after = {"onward"}},
      QuestChainStep{.key = "onward", .quests = {10}, .home_entry_id = 113},
  };
  chain.lines = {moonclient::QuestChainLine{.title = "Roi sage", .stops = {{0}}}};
  moonclient::QuestChainBuffers buffers;
  // RIEN DE CONNU : l'empruntée serait disponible, mais ne se propose pas ici.
  const QuestChainFacts nothing;
  const ro::ui::QuestChainView& locked = moonclient::ComposeQuestChain(chain, nothing, buffers);
  CHECK(locked.total == 1);
  CHECK(locked.done == 0);
  CHECK(locked.suggestions.empty());
  CHECK(locked.steps[1].home_entry_id == 113);
  // ACHEVÉE SUR SON AFFICHE : elle ouvre celle qui l'attend.
  const std::vector<std::uint32_t> finished = {10};
  const QuestChainFacts home_done{.finished_quests = finished};
  const ro::ui::QuestChainView& open = moonclient::ComposeQuestChain(chain, home_done, buffers);
  CHECK(open.done == 0);
  REQUIRE(open.suggestions.size() == 1);
  CHECK(open.suggestions[0] == 0);
  REQUIRE(open.lines.size() == 1);
  REQUIRE(open.lines[0].departs_from.size() == 1);
  CHECK(open.lines[0].departs_from[0] == 1);
}

TEST_CASE("parcours : une annexe ne compte pas dans l'avancée et se propose en dernier",
          "[quest_chain]") {
  QuestChain chain = SampleChain();
  // b, ouverte, devient une annexe ; a reste à faire.
  chain.steps[2].side = true;
  chain.lines = {moonclient::QuestChainLine{.title = "Suite", .stops = {{1, 2}, {3}}},
                 moonclient::QuestChainLine{.title = "Annexes", .stops = {{2}}}};
  const std::vector<std::uint32_t> finished = {11};
  const QuestChainFacts facts{.finished_quests = finished};
  moonclient::QuestChainBuffers buffers;
  const ro::ui::QuestChainView& view = moonclient::ComposeQuestChain(chain, facts, buffers);
  // Six étapes, une annexe : cinq comptent, dont le départ achevé.
  CHECK(view.total == 5);
  CHECK(view.done == 1);
  CHECK(view.steps[2].side);
  CHECK(moonclient::TallyQuestChain(chain, facts).total == 5);
  REQUIRE(view.lines.size() == 2);
  CHECK(view.lines[0].total == 2);
  CHECK(view.lines[1].total == 0);
  // a et high, disponibles, avant l'annexe b, pourtant plus haut dans le fichier.
  REQUIRE(view.suggestions.size() == 3);
  CHECK(view.suggestions[0] == 1);
  CHECK(view.suggestions[1] == 5);
  CHECK(view.suggestions[2] == 2);
  // ACHEVÉE, une annexe ne s'ajoute pas à l'avancée.
  const std::vector<std::uint32_t> with_b = {11, 30};
  CHECK(moonclient::TallyQuestChain(chain, QuestChainFacts{.finished_quests = with_b}).done == 1);
}

TEST_CASE("parcours : l'avancée seule compte comme la vue, et dit une étape en cours",
          "[quest_chain]") {
  QuestChain chain = SampleChain();
  chain.steps.push_back(QuestChainStep{.key = "borrowed", .quests = {70}, .home_entry_id = 113});
  const std::vector<std::uint32_t> finished = {11, 70};
  const std::vector<std::uint32_t> active = {30};
  const QuestChainFacts facts{.active_quests = active, .finished_quests = finished};
  moonclient::QuestChainBuffers buffers;
  const ro::ui::QuestChainView& view = moonclient::ComposeQuestChain(chain, facts, buffers);
  const ro::ui::QuestChainTally tally = moonclient::TallyQuestChain(chain, facts);
  CHECK(tally.done == view.done);
  CHECK(tally.total == view.total);
  // L'étape empruntée, achevée, n'y compte pas.
  CHECK(tally.total == 6);
  CHECK(tally.done == 1);
  CHECK(tally.started);
  CHECK_FALSE(moonclient::TallyQuestChain(chain, QuestChainFacts{}).started);
}

TEST_CASE("parcours : un détour au-dessus de sa fin laisse l'étape en cours", "[quest_chain]") {
  QuestChain chain = SampleChain();
  // L'étape finit à 100, mais ses scripts passent par 161 et 171 avant d'y venir.
  chain.steps[1].detours = {161, 171};
  std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_a", 161}};
  CHECK(QuestChainStatus(chain, QuestChainFacts{.variables = variables})[1].state ==
        QuestStepState::kInProgress);
  variables[0].second = 100;
  CHECK(QuestChainStatus(chain, QuestChainFacts{.variables = variables})[1].state ==
        QuestStepState::kDone);
  // AU-DESSUS DE LA FIN, hors détour : achevée, comme toute valeur passée la fin.
  variables[0].second = 162;
  CHECK(QuestChainStatus(chain, QuestChainFacts{.variables = variables})[1].state ==
        QuestStepState::kDone);
}
