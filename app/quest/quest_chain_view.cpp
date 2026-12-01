#include "quest/quest_chain_view.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

[[nodiscard]] ro::ui::QuestStepLook LookOf(QuestStepState state) {
  switch (state) {
    case QuestStepState::kDone:
      return ro::ui::QuestStepLook::kDone;
    case QuestStepState::kInProgress:
      return ro::ui::QuestStepLook::kInProgress;
    case QuestStepState::kOpen:
      return ro::ui::QuestStepLook::kOpen;
    case QuestStepState::kLocked:
      return ro::ui::QuestStepLook::kLocked;
  }
  return ro::ui::QuestStepLook::kLocked;
}

[[nodiscard]] const char* ProofText(QuestStepProof proof) {
  switch (proof) {
    case QuestStepProof::kMarked:
      return ro::core::Tr("Marquée achevée par vous.");
    case QuestStepProof::kInferred:
      return ro::core::Tr("Achevée : une étape qui la suit est commencée.");
    case QuestStepProof::kNone:
    case QuestStepProof::kQuest:
      return "";
  }
  return "";
}

// Les lignes d'un texte, coupées sur ses fins de ligne ; un texte vide n'en a
// aucune.
[[nodiscard]] std::vector<std::string> LinesOf(std::string_view text) {
  std::vector<std::string> lines;
  if (text.empty()) {
    return lines;
  }
  std::size_t start = 0;
  while (true) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.emplace_back(text.substr(start));
      return lines;
    }
    lines.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }
}

[[nodiscard]] std::vector<std::size_t> RanksOf(const QuestChain& chain,
                                               const std::vector<std::string>& keys) {
  std::vector<std::size_t> ranks;
  for (const std::string& key : keys) {
    if (const std::optional<std::size_t> rank = chain.RankOf(key); rank.has_value()) {
      ranks.push_back(*rank);
    }
  }
  return ranks;
}

// Ce qui compte dans une avancée : ni une étape empruntée à une autre affiche,
// ni une annexe.
[[nodiscard]] bool Counted(const QuestChainStep& step) {
  return step.home_entry_id == 0 && !step.side;
}

// LE COMPTE D'UN PARCOURS : ses étapes qui comptent.
[[nodiscard]] ro::ui::QuestChainTally TallyOf(const QuestChain& chain,
                                              std::span<const QuestStepStatus> status) {
  ro::ui::QuestChainTally tally;
  for (std::size_t rank = 0; rank < chain.steps.size() && rank < status.size(); ++rank) {
    if (!Counted(chain.steps[rank])) {
      continue;
    }
    ++tally.total;
    if (status[rank].state == QuestStepState::kDone) {
      ++tally.done;
    } else if (status[rank].state == QuestStepState::kInProgress) {
      tally.started = true;
    }
  }
  return tally;
}

// « Hisie · ecl_tdun04 (32, 35) », ou sans nom quand il n'est pas dit.
[[nodiscard]] ro::ui::QuestNpcView NpcView(const QuestNpc& npc, std::deque<std::string>& texts) {
  std::string label = npc.name.empty() ? std::string() : npc.name + " · ";
  label +=
      npc.map_name + " (" + std::to_string(npc.cell_x) + ", " + std::to_string(npc.cell_y) + ")";
  return ro::ui::QuestNpcView{.label = texts.emplace_back(std::move(label)),
                              .map_name = npc.map_name,
                              .cell_x = npc.cell_x,
                              .cell_y = npc.cell_y};
}

// LES PNJ QU'UNE ÉTAPE MONTRE : en cours, ceux de son guide à la valeur dite —
// aucun s'il n'en nomme pas —, sinon son PNJ de départ.
void PlaceNpcs(const QuestChainStep& step, const QuestStepStatus& known,
               const QuestChainFacts& facts, QuestChainBuffers& into,
               ro::ui::QuestChainStepView& row) {
  const QuestGuideStop* stop =
      known.state == QuestStepState::kInProgress ? GuideStopOf(step, facts) : nullptr;
  if (stop == nullptr) {
    if (step.npc.has_value()) {
      row.npc = NpcView(*step.npc, into.texts);
    }
    return;
  }
  if (stop->npcs.empty()) {
    row.npc_unknown = true;
    return;
  }
  row.npc = NpcView(stop->npcs.front(), into.texts);
  std::vector<ro::ui::QuestNpcView>& others = into.npc_lists.emplace_back();
  for (std::size_t rank = 1; rank < stop->npcs.size(); ++rank) {
    others.push_back(NpcView(stop->npcs[rank], into.texts));
  }
  row.other_npcs = others;
}

}  // namespace

ro::ui::QuestChainTally TallyQuestChain(const QuestChain& chain, const QuestChainFacts& facts) {
  return TallyOf(chain, QuestChainStatus(chain, facts));
}

void QuestChainBuffers::Clear() {
  view = ro::ui::QuestChainView{};
  steps.clear();
  lines.clear();
  rank_lists.clear();
  stop_lists.clear();
  hint_lists.clear();
  texts.clear();
  atlas_lists.clear();
  npc_lists.clear();
  variables.clear();
  line_of_step.clear();
  suggestions.clear();
}

const ro::ui::QuestChainView& ComposeQuestChain(const QuestChain& chain,
                                                const QuestChainFacts& facts,
                                                QuestChainBuffers& into) {
  into.Clear();
  const std::vector<QuestStepStatus> status = QuestChainStatus(chain, facts);
  const std::size_t count = chain.steps.size();

  into.line_of_step.assign(count, chain.lines.size());
  for (std::size_t rank = 0; rank < count; ++rank) {
    if (const std::optional<std::size_t> line = chain.LineOf(rank); line.has_value()) {
      into.line_of_step[rank] = *line;
    }
  }

  const ro::ui::QuestChainTally tally = TallyOf(chain, status);
  into.steps.reserve(count);
  for (std::size_t rank = 0; rank < count; ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    const QuestStepStatus& known = status[rank];
    ro::ui::QuestChainStepView row{
        .key = step.key,
        .title = step.title,
        .episode = step.episode,
        .hint = into.hint_lists.emplace_back(LinesOf(step.hint)),
        .look = LookOf(known.state),
        .proof = ProofText(known.proof),
        .marked = std::ranges::contains(facts.marked_steps, step.key),
        // UNE ÉTAPE EN COURS OU PROUVÉE par le serveur ne se marque pas : la
        // marque ne dirait rien de plus, et l'ôter ne changerait rien.
        .markable = known.state != QuestStepState::kInProgress &&
                    known.proof != QuestStepProof::kQuest &&
                    known.proof != QuestStepProof::kInferred,
        .after = into.rank_lists.emplace_back(RanksOf(chain, step.after)),
        .after_done = known.after_done,
        .after_needed = known.after_needed,
        .after_started = into.rank_lists.emplace_back(RanksOf(chain, step.after_started)),
        .started_done = known.started_done,
        .base_level = step.base_level,
        .level_short = known.level_short,
        .side = step.side,
        .home_entry_id = step.home_entry_id};
    PlaceNpcs(step, known, facts, into, row);
    row.variable = step.variable;
    row.variable_value = QuestStepVariable(step, facts);
    row.started_at = step.started_at;
    row.done_at = step.done_at;
    // Le lien du journal : la quête à faire, sinon celle dont le délai court.
    for (const std::span<const std::uint32_t> journal :
         {facts.active_quests, facts.waiting_quests}) {
      const auto found = std::ranges::find_if(step.quests, [journal](std::uint32_t quest_id) {
        return std::ranges::contains(journal, quest_id);
      });
      if (found != step.quests.end()) {
        row.journal_quest_id = *found;
        break;
      }
    }
    into.steps.push_back(row);
  }

  into.lines.reserve(chain.lines.size());
  for (std::size_t line_rank = 0; line_rank < chain.lines.size(); ++line_rank) {
    const QuestChainLine& line = chain.lines[line_rank];
    std::vector<std::span<const std::size_t>>& stops = into.stop_lists.emplace_back();
    std::size_t line_done = 0;
    std::size_t line_total = 0;
    for (const std::vector<std::size_t>& stop : line.stops) {
      stops.emplace_back(stop);
      for (const std::size_t rank : stop) {
        if (rank < count && chain.steps[rank].side) {
          continue;
        }
        ++line_total;
        if (rank < count && status[rank].state == QuestStepState::kDone) {
          ++line_done;
        }
      }
    }
    // D'OÙ PART LA LIGNE : ce que son premier arrêt demande sur d'autres lignes.
    std::vector<std::size_t>& departs = into.rank_lists.emplace_back();
    if (!line.stops.empty()) {
      for (const std::size_t rank : line.stops.front()) {
        for (const std::span<const std::size_t> before :
             {into.steps[rank].after, into.steps[rank].after_started}) {
          for (const std::size_t other : before) {
            if (into.line_of_step[other] != line_rank && !std::ranges::contains(departs, other)) {
              departs.push_back(other);
            }
          }
        }
      }
    }
    into.lines.push_back(ro::ui::QuestChainLineView{.title = line.title,
                                                    .color_rgb = line.color_rgb,
                                                    .stops = stops,
                                                    .departs_from = departs,
                                                    .done = line_done,
                                                    .total = line_total});
  }

  into.suggestions = QuestChainSuggestions(chain, status);
  std::erase_if(into.suggestions,
                [&](std::size_t rank) { return chain.steps[rank].home_entry_id != 0; });
  std::vector<std::string> names;
  CollectQuestChainVariables(chain, names);
  for (const std::string& name : names) {
    const auto told =
        std::ranges::find(facts.variables, name, &std::pair<std::string, std::int32_t>::first);
    into.variables.push_back(
        name + " = " +
        (told != facts.variables.end() ? std::to_string(told->second) : std::string("?")));
  }
  into.view = ro::ui::QuestChainView{.title = chain.title,
                                     .steps = into.steps,
                                     .lines = into.lines,
                                     .line_of_step = into.line_of_step,
                                     .suggestions = into.suggestions,
                                     .variables = into.variables,
                                     .done = tally.done,
                                     .total = tally.total};
  return into.view;
}

}  // namespace moonclient
