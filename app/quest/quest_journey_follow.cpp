#include "quest/quest_journey_follow.h"

#include <algorithm>
#include <string>
#include <utility>

namespace moonclient {
namespace {

// EN COURS SANS QUÊTE AU JOURNAL : ce que le journal ne montre pas.
[[nodiscard]] bool Unseen(const QuestStepMark& mark) {
  return mark.state == QuestStepState::kInProgress && !mark.in_journal;
}

[[nodiscard]] bool ToDo(const QuestStepMark& mark) {
  return mark.state == QuestStepState::kInProgress || mark.state == QuestStepState::kOpen;
}

// LA MEILLEURE DE CES ÉTAPES À FAIRE : en cours avant disponible, l'histoire
// avant les annexes, puis l'ordre du fichier.
[[nodiscard]] std::optional<std::size_t> BestToDo(const QuestChain& chain,
                                                  std::span<const QuestStepMark> marks,
                                                  std::vector<std::size_t> ranks) {
  std::erase_if(ranks, [marks](std::size_t rank) { return !ToDo(marks[rank]); });
  if (ranks.empty()) {
    return std::nullopt;
  }
  const auto order = [&chain, marks](std::size_t rank) {
    return std::pair(chain.steps[rank].side, marks[rank].state != QuestStepState::kInProgress);
  };
  std::ranges::stable_sort(ranks, {}, order);
  return ranks.front();
}

}  // namespace

std::vector<QuestStepMark> MarkQuestChain(const QuestChain& chain, const QuestChainFacts& facts) {
  const std::vector<QuestStepStatus> status = QuestChainStatus(chain, facts);
  std::vector<QuestStepMark> marks(chain.steps.size());
  for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    QuestStepMark& mark = marks[rank];
    mark.state = status[rank].state;
    mark.proof = status[rank].proof;
    mark.value = QuestStepVariable(step, facts);
    mark.current_quest = CurrentQuestOfStep(step, facts);
    mark.in_journal = std::ranges::any_of(step.quests, [&facts](std::uint32_t quest_id) {
      return std::ranges::contains(facts.active_quests, quest_id);
    });
  }
  return marks;
}

QuestJourneyNews CompareQuestChainMarks(const QuestChain& chain,
                                        std::span<const QuestStepMark> before,
                                        std::span<const QuestStepMark> after) {
  QuestJourneyNews news;
  if (before.size() != chain.steps.size() || after.size() != chain.steps.size()) {
    return news;
  }
  for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
    if (chain.steps[rank].home_entry_id != 0) {
      continue;
    }
    const QuestStepMark& was = before[rank];
    const QuestStepMark& now = after[rank];
    if (Unseen(now) && !Unseen(was)) {
      news.unseen.push_back(rank);
    }
    if (was.state == QuestStepState::kInProgress && now.state == QuestStepState::kInProgress &&
        (was.value != now.value || was.current_quest != now.current_quest)) {
      news.advanced.push_back(rank);
    }
    if (now.state == QuestStepState::kDone && was.state != QuestStepState::kDone) {
      news.finished.push_back(rank);
    }
  }
  return news;
}

void CollectQuestsOfDoneSteps(const QuestChain& chain, std::span<const QuestStepMark> marks,
                              std::vector<std::uint32_t>& into) {
  if (marks.size() != chain.steps.size()) {
    return;
  }
  for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    if (step.home_entry_id == 0 && marks[rank].state == QuestStepState::kDone &&
        marks[rank].proof != QuestStepProof::kMarked) {
      into.insert(into.end(), step.quests.begin(), step.quests.end());
    }
  }
}

std::optional<std::size_t> NextStepAfter(const QuestChain& chain,
                                         std::span<const QuestStepMark> marks,
                                         std::size_t finished_rank) {
  if (marks.size() != chain.steps.size() || finished_rank >= chain.steps.size()) {
    return std::nullopt;
  }
  // SUR SA LIGNE : son arrêt d'abord — ses voisines se font dans l'ordre qu'on
  // veut —, puis le premier arrêt suivant où il reste à faire. Un arrêt dont
  // rien n'est encore ouvert arrête la marche : la suite attend autre chose.
  if (const std::optional<std::size_t> line = chain.LineOf(finished_rank); line.has_value()) {
    const std::vector<std::vector<std::size_t>>& stops = chain.lines[*line].stops;
    const auto own = std::ranges::find_if(stops, [finished_rank](const auto& stop) {
      return std::ranges::contains(stop, finished_rank);
    });
    for (auto stop = own; stop != stops.end(); ++stop) {
      const bool all_done = std::ranges::all_of(*stop, [marks](std::size_t rank) {
        return rank >= marks.size() || marks[rank].state == QuestStepState::kDone;
      });
      if (all_done) {
        continue;
      }
      std::vector<std::size_t> ranks;
      for (const std::size_t rank : *stop) {
        if (rank < marks.size() && rank != finished_rank) {
          ranks.push_back(rank);
        }
      }
      if (const std::optional<std::size_t> best = BestToDo(chain, marks, std::move(ranks));
          best.has_value()) {
        return best;
      }
      break;
    }
  }
  // AILLEURS : une étape de ce parcours qui l'attendait.
  const std::string& key = chain.steps[finished_rank].key;
  std::vector<std::size_t> waiting;
  for (std::size_t rank = 0; rank < chain.steps.size(); ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    if (rank != finished_rank && step.home_entry_id == 0 &&
        (std::ranges::contains(step.after, key) ||
         std::ranges::contains(step.after_started, key))) {
      waiting.push_back(rank);
    }
  }
  return BestToDo(chain, marks, std::move(waiting));
}

}  // namespace moonclient
