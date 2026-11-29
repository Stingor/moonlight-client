// CE QU'UNE ÉTAPE DE PARCOURS APPREND APRÈS COUP : la quête où l'on en est, son
// rang, les fiches de l'atlas qu'elle traverse, et le PNJ que l'atlas désigne
// quand son guide ne dit rien.

#include "quest/quest_chain_attach.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using moonclient::QuestAtlas;
using moonclient::QuestChain;
using moonclient::QuestChainFacts;
using moonclient::QuestChainStep;

namespace {

// Deux fiches : la première pose ses étapes par deux PNJ, la seconde par un.
constexpr const char* kAtlas = R"(version: 1
regions:
  "eclage": "Eclage"
quests:
  7434:
    region: "eclage"
    giver: {name: "Mayor", map: "ecl_in03", x: 41, y: 90}
    steps: [7434, 7435]
    givers:
      7435: {name: "Hisie", map: "ecl_tdun04", x: 32, y: 35}
  7445:
    region: "eclage"
    giver: {name: "Hisie", map: "ecl_tdun04", x: 32, y: 35}
    steps: [7445, 7446]
    givers:
      7446: {name: "Chief", map: "ecl_in03", x: 245, y: 93}
)";

// Une étape de quatre quêtes, achevée par la dernière, que suit une variable.
QuestChain OneStep() {
  QuestChain chain;
  chain.steps = {QuestChainStep{.key = "arc",
                                .quests = {7434, 7435, 7445, 7446},
                                .finished_by = {7446},
                                .variable = "ep_arc",
                                .done_at = 100}};
  return chain;
}

}  // namespace

TEST_CASE("parcours : la quête où l'on en est se lit au journal, puis aux achevées",
          "[quest_chain]") {
  const QuestChainStep step = OneStep().steps.front();
  const std::vector<std::uint32_t> active = {7445};
  const std::vector<std::uint32_t> finished = {7434, 7435};
  CHECK(moonclient::CurrentQuestOfStep(step, QuestChainFacts{.active_quests = active}) == 7445);
  // HORS DU JOURNAL : celle qui suit la dernière achevée.
  CHECK(moonclient::CurrentQuestOfStep(step, QuestChainFacts{.finished_quests = finished}) == 7445);
  // RIEN DE SU : la première.
  CHECK(moonclient::CurrentQuestOfStep(step, QuestChainFacts{}) == 7434);
  // TOUT ACHEVÉ : la dernière.
  const std::vector<std::uint32_t> all = {7446};
  CHECK(moonclient::CurrentQuestOfStep(step, QuestChainFacts{.finished_quests = all}) == 7446);
}

TEST_CASE("parcours : une étape en cours dit sa quête, ses fiches et le PNJ de l'atlas",
          "[quest_chain]") {
  auto atlas = QuestAtlas::Parse(kAtlas);
  REQUIRE(atlas.has_value());
  const QuestChain chain = OneStep();
  const std::vector<std::uint32_t> active = {7445};
  const std::vector<std::uint32_t> finished = {7434};
  const QuestChainFacts facts{.active_quests = active, .finished_quests = finished};
  moonclient::QuestChainBuffers buffers;
  const ro::ui::QuestChainView& view = moonclient::ComposeQuestChain(chain, facts, buffers);
  REQUIRE(view.steps.front().look == ro::ui::QuestStepLook::kInProgress);
  moonclient::AttachAtlasLinks(chain, *atlas, nullptr, facts, buffers);
  moonclient::AttachStepProgress(chain, &*atlas, nullptr, facts, buffers);
  const ro::ui::QuestChainStepView& row = view.steps.front();

  // LA FICHE OÙ L'ON EN EST passe en tête, ouverte sur la quête au journal.
  REQUIRE(row.atlas.size() == 2);
  CHECK(row.atlas[0].first_quest_id == 7445);
  CHECK(row.atlas[0].step_quest_id == 7445);
  CHECK(row.atlas[1].first_quest_id == 7434);
  // SON RANG parmi les quêtes de l'étape.
  CHECK(row.current_rank == 3);
  CHECK(row.quest_count == 4);
  // AU JOURNAL, le PNJ est celui qui pose la quête suivante.
  REQUIRE(row.npc.has_value());
  CHECK(row.npc->map_name == "ecl_in03");
  CHECK(row.npc->label == "Chief · ecl_in03 (245, 93)");
}

TEST_CASE("parcours : hors du journal, l'atlas désigne qui pose la quête à prendre",
          "[quest_chain]") {
  auto atlas = QuestAtlas::Parse(kAtlas);
  REQUIRE(atlas.has_value());
  const QuestChain chain = OneStep();
  // 7435 achevée, rien au journal, la variable dit l'étape en cours : on en
  // est à 7445, que Hisie pose.
  const std::vector<std::uint32_t> finished = {7434, 7435};
  const std::vector<std::pair<std::string, std::int32_t>> variables = {{"ep_arc", 5}};
  const QuestChainFacts facts{.finished_quests = finished, .variables = variables};
  moonclient::QuestChainBuffers buffers;
  const ro::ui::QuestChainView& view = moonclient::ComposeQuestChain(chain, facts, buffers);
  REQUIRE(view.steps.front().look == ro::ui::QuestStepLook::kInProgress);
  moonclient::AttachStepProgress(chain, &*atlas, nullptr, facts, buffers);
  const ro::ui::QuestChainStepView& row = view.steps.front();
  CHECK(row.current_rank == 3);
  REQUIRE(row.npc.has_value());
  CHECK(row.npc->map_name == "ecl_tdun04");
}
