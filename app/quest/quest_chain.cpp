#include "quest/quest_chain.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace moonclient {
namespace {

[[nodiscard]] bool AnyIn(std::span<const std::uint32_t> wanted,
                         std::span<const std::uint32_t> known) {
  return std::ranges::any_of(
      wanted, [known](std::uint32_t quest_id) { return std::ranges::contains(known, quest_id); });
}

[[nodiscard]] std::optional<std::int32_t> VariableOf(const QuestChainFacts& facts,
                                                     std::string_view name) {
  if (name.empty()) {
    return std::nullopt;
  }
  const auto found = std::ranges::find_if(
      facts.variables, [name](const auto& variable) { return variable.first == name; });
  if (found == facts.variables.end()) {
    return std::nullopt;
  }
  return found->second;
}

// Les rangs des étapes de ces clés ; une clé inconnue, ou la sienne, ne compte pas.
[[nodiscard]] std::vector<std::size_t> RanksOf(const QuestChain& chain,
                                               std::span<const std::string> keys,
                                               std::size_t own_rank) {
  std::vector<std::size_t> ranks;
  for (const std::string& key : keys) {
    if (const std::optional<std::size_t> found = chain.RankOf(key);
        found.has_value() && *found != own_rank) {
      ranks.push_back(*found);
    }
  }
  return ranks;
}

// Combien des étapes demandées suffisent : toutes, ou `needs` d'entre elles.
[[nodiscard]] std::size_t NeededOf(const QuestChainStep& step, std::size_t known_after) {
  return step.needs == 0 ? known_after : std::min(step.needs, known_after);
}

}  // namespace

std::optional<std::size_t> QuestChain::RankOf(std::string_view key) const {
  const auto found = std::ranges::find(steps, key, &QuestChainStep::key);
  if (found == steps.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - steps.begin());
}

std::optional<std::size_t> QuestChain::LineOf(std::size_t step_rank) const {
  for (std::size_t line = 0; line < lines.size(); ++line) {
    for (const std::vector<std::size_t>& stop : lines[line].stops) {
      if (std::ranges::contains(stop, step_rank)) {
        return line;
      }
    }
  }
  return std::nullopt;
}

std::vector<QuestStepStatus> QuestChainStatus(const QuestChain& chain,
                                              const QuestChainFacts& facts) {
  const std::size_t count = chain.steps.size();
  std::vector<QuestStepStatus> status(count);
  std::vector<std::vector<std::size_t>> after(count);
  std::vector<std::vector<std::size_t>> after_started(count);
  for (std::size_t rank = 0; rank < count; ++rank) {
    after[rank] = RanksOf(chain, chain.steps[rank].after, rank);
    after_started[rank] = RanksOf(chain, chain.steps[rank].after_started, rank);
  }

  // CE QUI SE VOIT : la variable de l'étape, quand le serveur l'a dite et qu'elle
  // a bougé ; sinon une quête achevée, qui l'emporte sur une quête au journal
  // (le serveur peut redonner une quête de l'étape à qui l'a finie), qui
  // l'emporte sur une quête d'attente, qui l'emporte sur la marque du joueur.
  std::vector<bool> told(count, false);
  for (std::size_t rank = 0; rank < count; ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    if (const std::optional<std::int32_t> value = VariableOf(facts, step.variable);
        value.has_value() && *value > 0 && *value >= step.started_at) {
      told[rank] = true;
      if (*value >= step.done_at && !std::ranges::contains(step.detours, *value)) {
        status[rank].state = QuestStepState::kDone;
        status[rank].proof = QuestStepProof::kQuest;
      } else {
        status[rank].state = QuestStepState::kInProgress;
      }
      continue;
    }
    const std::span<const std::uint32_t> finishing =
        step.finished_by.empty() ? std::span(step.quests) : std::span(step.finished_by);
    if (AnyIn(finishing, facts.finished_quests)) {
      status[rank].state = QuestStepState::kDone;
      status[rank].proof = QuestStepProof::kQuest;
    } else if (AnyIn(step.quests, facts.active_quests)) {
      status[rank].state = QuestStepState::kInProgress;
    } else if (AnyIn(step.quests, facts.waiting_quests)) {
      status[rank].state = QuestStepState::kDone;
      status[rank].proof = QuestStepProof::kQuest;
    } else if (std::ranges::contains(facts.marked_steps, step.key)) {
      status[rank].state = QuestStepState::kDone;
      status[rank].proof = QuestStepProof::kMarked;
    }
  }

  // CE QUI SE DÉDUIT : une étape atteinte prouve celles qu'elle demande, quand
  // elle les demande toutes. « 3 des 4 » ne dit pas lesquelles. ⚠ UNE ÉTAPE
  // QUE SA VARIABLE DIT EN COURS LE RESTE : le serveur la sait, la déduction ne
  // fait que supposer — et des scripts posent la variable d'une étape sans en
  // vérifier les prérequis.
  for (bool changed = true; changed;) {
    changed = false;
    for (std::size_t rank = 0; rank < count; ++rank) {
      const bool reached = status[rank].state == QuestStepState::kDone ||
                           status[rank].state == QuestStepState::kInProgress;
      if (!reached || NeededOf(chain.steps[rank], after[rank].size()) < after[rank].size()) {
        continue;
      }
      for (const std::size_t before : after[rank]) {
        if (status[before].state != QuestStepState::kDone && !told[before]) {
          status[before].state = QuestStepState::kDone;
          status[before].proof = QuestStepProof::kInferred;
          changed = true;
        }
      }
    }
  }

  for (std::size_t rank = 0; rank < count; ++rank) {
    const QuestChainStep& step = chain.steps[rank];
    QuestStepStatus& into = status[rank];
    into.after_needed = NeededOf(step, after[rank].size());
    into.after_done =
        static_cast<std::size_t>(std::ranges::count_if(after[rank], [&](std::size_t before) {
          return status[before].state == QuestStepState::kDone;
        }));
    into.started_needed = after_started[rank].size();
    into.started_done = static_cast<std::size_t>(
        std::ranges::count_if(after_started[rank], [&](std::size_t before) {
          return status[before].state == QuestStepState::kDone ||
                 status[before].state == QuestStepState::kInProgress;
        }));
    into.level_short =
        step.base_level > 0 && facts.base_level > 0 && facts.base_level < step.base_level;
    if (into.state == QuestStepState::kLocked && into.after_done >= into.after_needed &&
        into.started_done >= into.started_needed && !into.level_short) {
      into.state = QuestStepState::kOpen;
    }
  }
  return status;
}

std::uint32_t CurrentQuestOfStep(const QuestChainStep& step, const QuestChainFacts& facts) {
  for (const std::uint32_t quest_id : step.quests) {
    if (std::ranges::contains(facts.active_quests, quest_id)) {
      return quest_id;
    }
  }
  for (std::size_t rank = step.quests.size(); rank > 0; --rank) {
    if (std::ranges::contains(facts.finished_quests, step.quests[rank - 1])) {
      return rank < step.quests.size() ? step.quests[rank] : step.quests[rank - 1];
    }
  }
  return step.quests.empty() ? 0 : step.quests.front();
}

std::optional<std::int32_t> QuestStepVariable(const QuestChainStep& step,
                                              const QuestChainFacts& facts) {
  return VariableOf(facts, step.variable);
}

const QuestGuideStop* GuideStopOf(const QuestChainStep& step, const QuestChainFacts& facts) {
  const std::optional<std::int32_t> value = VariableOf(facts, step.variable);
  if (!value.has_value()) {
    return nullptr;
  }
  const QuestGuideStop* shown = nullptr;
  for (const QuestGuideStop& stop : step.guide) {
    if (stop.from_value > *value) {
      break;
    }
    shown = &stop;
  }
  return shown;
}

void CollectQuestChainVariables(const QuestChain& chain, std::vector<std::string>& into) {
  for (const QuestChainStep& step : chain.steps) {
    if (!step.variable.empty() && !std::ranges::contains(into, step.variable)) {
      into.push_back(step.variable);
    }
  }
}

std::vector<std::size_t> QuestChainSuggestions(const QuestChain& chain,
                                               std::span<const QuestStepStatus> status) {
  std::vector<std::size_t> suggested;
  const std::size_t count = std::min(chain.steps.size(), status.size());
  for (const bool side : {false, true}) {
    for (const QuestStepState wanted : {QuestStepState::kInProgress, QuestStepState::kOpen}) {
      for (std::size_t rank = 0; rank < count; ++rank) {
        if (chain.steps[rank].side == side && status[rank].state == wanted) {
          suggested.push_back(rank);
        }
      }
    }
  }
  return suggested;
}

}  // namespace moonclient
