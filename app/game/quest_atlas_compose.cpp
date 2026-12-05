// L'ONGLET « ATLAS » DU JOURNAL : les quêtes que le serveur sert, filtrées et
// rangées par région, et où le personnage en est. Voir `quest_stage.h`.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ro/core/i18n.h"

#include "game/braces_filled.h"
#include "game/quest_stage.h"
#include "quest/quest_rules.h"

namespace moonclient {
namespace {

[[nodiscard]] bool Holds(const std::vector<std::uint32_t>& sorted, std::uint32_t quest_id) {
  return std::ranges::binary_search(sorted, quest_id);
}

[[nodiscard]] bool Passes(ro::ui::QuestAtlasFilter filter, ro::ui::QuestAtlasLook look) {
  switch (filter) {
    case ro::ui::QuestAtlasFilter::kAll:
      return true;
    case ro::ui::QuestAtlasFilter::kToDo:
      return look == ro::ui::QuestAtlasLook::kToDo;
    case ro::ui::QuestAtlasFilter::kInProgress:
      return look == ro::ui::QuestAtlasLook::kInProgress;
    case ro::ui::QuestAtlasFilter::kDone:
      return look == ro::ui::QuestAtlasLook::kDone;
  }
  return true;
}

}  // namespace

QuestStage::AtlasFacts QuestStage::AtlasFactsNow() const {
  AtlasFacts facts;
  for (const ro::sim::QuestRecord& quest : log_.quests()) {
    facts.active.push_back(quest.quest_id);
  }
  // ACHEVÉES : ce que le serveur dit — toutes les quêtes achevées du
  // personnage —, et ce que ce client a vu sortir achevé ou remplacé.
  if (const std::optional<ro::sim::QuestStanding>& standing = log_.standing();
      standing.has_value()) {
    facts.finished = standing->finished_quests;
  }
  if (const RememberedQuests* kept = memory_.Of(character_); kept != nullptr) {
    facts.marked = kept->atlas_marks;
    for (const QuestHistoryEntry& left : kept->history) {
      if (left.ending.has_value() && (left.ending->reason == ro::sim::QuestEndReason::kCompleted ||
                                      left.ending->reason == ro::sim::QuestEndReason::kReplaced)) {
        facts.finished.push_back(left.quest_id);
      }
    }
  }
  // ET CE QUE LES PARCOURS PROUVENT : une étape recommandée que sa variable dit
  // achevée sait toutes ses quêtes faites, quand le serveur les a effacées.
  facts.finished.insert(facts.finished.end(), journey_done_quests_.begin(),
                        journey_done_quests_.end());
  // DÉPASSÉES : une étape qu'un `changequest` a remplacée n'est plus nulle part
  // au serveur ; une quête atteinte qui la remplace la dit faite.
  if (atlas_ != nullptr) {
    std::vector<std::uint32_t> reached = facts.active;
    reached.insert(reached.end(), facts.finished.begin(), facts.finished.end());
    const std::vector<std::uint32_t> overtaken = atlas_->Overtaken(reached);
    facts.finished.insert(facts.finished.end(), overtaken.begin(), overtaken.end());
    reached.insert(reached.end(), overtaken.begin(), overtaken.end());
    facts.bypassed = atlas_->Bypassed(reached);
  }
  std::ranges::sort(facts.active);
  std::ranges::sort(facts.finished);
  std::ranges::sort(facts.marked);
  return facts;
}

std::optional<ro::ui::QuestNpcView> QuestStage::NpcViewOf(const AtlasGiver* giver) {
  if (giver == nullptr) {
    return std::nullopt;
  }
  const std::string where =
      BracesFilled("{} ({}, {})",
                   {giver->map_name, std::to_string(giver->cell_x), std::to_string(giver->cell_y)});
  return ro::ui::QuestNpcView{
      .label = texts_.emplace_back(
          giver->name.empty() ? where : BracesFilled("{} · {}", {giver->name, where})),
      .map_name = giver->map_name,
      .cell_x = giver->cell_x,
      .cell_y = giver->cell_y};
}

void QuestStage::ComposeAtlasRow(const AtlasQuest& entry, const AtlasFacts& facts,
                                 AtlasRowDepth depth, std::uint32_t chosen_step,
                                 ro::ui::QuestAtlasRowView& into) {
  into = ro::ui::QuestAtlasRowView{};
  into.entry_id = entry.first_quest_id;
  // UNE FIN NON EMPRUNTÉE ne compte pas parmi les étapes à achever.
  into.steps = entry.steps.size();
  bool marked = false;
  for (const std::uint32_t step : entry.steps) {
    if (Holds(facts.bypassed, step)) {
      --into.steps;
    }
    if (Holds(facts.finished, step)) {
      ++into.steps_done;
    }
    if (into.journal_quest_id == 0 && Holds(facts.active, step)) {
      into.journal_quest_id = step;
    }
    marked = marked || Holds(facts.marked, step);
  }
  // LA MARQUE DU JOUEUR NE VAUT QU'À DÉFAUT DU SERVEUR : une quête au journal
  // ou prouvée faite ne la lit pas, et ne l'offre pas.
  if (into.journal_quest_id != 0) {
    into.look = ro::ui::QuestAtlasLook::kInProgress;
  } else if (into.steps_done > 0) {
    into.look = ro::ui::QuestAtlasLook::kDone;
  } else {
    into.markable = true;
    into.marked = marked;
    if (marked) {
      into.look = ro::ui::QuestAtlasLook::kDone;
    }
  }
  if (depth == AtlasRowDepth::kCounted) {
    return;
  }
  into.title = texts_.emplace_back(TitleOf(entry.first_quest_id));
  if (const QuestInfo* info = catalog_ != nullptr ? catalog_->Find(entry.first_quest_id) : nullptr;
      info != nullptr) {
    into.icon = IconOf(info->icon);
    if (const QuestIcon* icon = catalog_->FindIcon(info->icon); icon != nullptr) {
      into.icon_label = icon->label;
    }
  }
  if (entry.giver.has_value()) {
    const AtlasGiver& giver = *entry.giver;
    into.place = texts_.emplace_back(giver.name.empty()
                                         ? giver.map_name
                                         : BracesFilled("{} · {}", {giver.name, giver.map_name}));
  }
  if (depth != AtlasRowDepth::kDetailed) {
    return;
  }
  into.npc = NpcViewOf(entry.giver.has_value() ? &*entry.giver : nullptr);
  into.wiki_address = entry.wiki_address;
  into.wiki_whole_episode = entry.wiki_whole_episode;
  // L'ÉTAPE MONTRÉE : celle que le joueur a choisie, à défaut celle au
  // journal, à défaut la première.
  into.shown_step = std::ranges::contains(entry.steps, chosen_step) ? chosen_step
                    : into.journal_quest_id != 0                    ? into.journal_quest_id
                                                                    : entry.first_quest_id;
  std::vector<ro::ui::QuestAtlasStepView>& steps = atlas_step_lists_.emplace_back();
  for (const std::uint32_t step : entry.steps) {
    ro::ui::QuestAtlasLook look = ro::ui::QuestAtlasLook::kToDo;
    if (Holds(facts.active, step)) {
      look = ro::ui::QuestAtlasLook::kInProgress;
    } else if (Holds(facts.finished, step)) {
      look = ro::ui::QuestAtlasLook::kDone;
    }
    steps.push_back(ro::ui::QuestAtlasStepView{.quest_id = step,
                                               .title = texts_.emplace_back(TitleOf(step)),
                                               .look = look,
                                               .bypassed = Holds(facts.bypassed, step)});
  }
  into.step_list = steps;
  ComposeQuestFacts(into.shown_step, std::string_view(), atlas_step_row_);
  into.step = &atlas_step_row_;
  into.step_giver = NpcViewOf(entry.GiverOfStep(into.shown_step));
  // UNE CHASSE PAR MONSTRE ET PAR NOMBRE : deux lignes de l'étape qui
  // demandent la même ne se lisent qu'une fois.
  std::vector<ro::ui::QuestAtlasHuntView>& hunts = atlas_hunt_lists_.emplace_back();
  for (const AtlasHunt& hunt : entry.hunts) {
    if (hunt.quest_id != into.shown_step) {
      continue;
    }
    const bool seen = std::ranges::any_of(hunts, [&hunt](const ro::ui::QuestAtlasHuntView& shown) {
      return shown.mob_id == hunt.mob_id && shown.count == hunt.count;
    });
    if (!seen) {
      hunts.push_back(ro::ui::QuestAtlasHuntView{
          .mob_id = hunt.mob_id, .mob_name = hunt.mob_name, .count = hunt.count});
    }
  }
  into.hunts = hunts;
}

void QuestStage::ComposeAtlas(const ro::ui::QuestWindowState& state) {
  if (atlas_ == nullptr) {
    view_.atlas_problem = atlas_problem_;
    return;
  }
  const std::string_view search(state.search.data());
  // UNE ENTRÉE RÉPOND AUSSI PAR LE NOM DE L'ARC qui la porte, que le titre de
  // ses quêtes ne dit pas.
  const std::vector<std::uint32_t> named_by_arc = recommended_ != nullptr
                                                      ? QuestsNamedByArc(*recommended_, search)
                                                      : std::vector<std::uint32_t>();
  const AtlasFacts facts = AtlasFactsNow();
  // « SUR CETTE CARTE » : le PNJ à voir pour la quête — celui de l'étape qui
  // suit celle du journal, sinon celui qui la donne — se tient où est le
  // joueur. Une carte inconnue n'en garde aucune.
  const auto here = [this, &facts](const AtlasQuest& entry) {
    const auto held = std::ranges::find_if(
        entry.steps, [&facts](std::uint32_t step) { return Holds(facts.active, step); });
    const AtlasGiver* to_see = entry.GiverToSee(held != entry.steps.end() ? *held : 0);
    return to_see != nullptr && to_see->map_name == map_name_;
  };
  const auto label_of = [](const AtlasRegion& region) -> std::string_view {
    if (region.key == kAtlasInstanceRegion) {
      return ro::core::Tr("Instances");
    }
    return region.name.empty() ? std::string_view(region.key) : std::string_view(region.name);
  };
  // LES LIGNES SE RANGENT RÉGION PAR RÉGION, dans l'ordre de l'atlas : une
  // région est une tranche contiguë de `atlas_rows_`.
  std::vector<std::pair<std::size_t, std::size_t>> slices;
  for (std::size_t region_rank = 0; region_rank < atlas_->regions().size(); ++region_rank) {
    const AtlasRegion& region = atlas_->regions()[region_rank];
    const std::size_t first = atlas_rows_.size();
    // UNE RÉGION REPLIÉE ne montre que son compte : ses lignes ne composent que
    // leur état, que le filtre lit. Une recherche les déplie toutes, « Sur
    // cette carte » aussi.
    const bool shown =
        !search.empty() || state.atlas_here ||
        std::ranges::find(state.unfolded_regions, region.key) != state.unfolded_regions.end();
    for (const std::size_t quest_rank : atlas_->QuestsIn(region_rank)) {
      const AtlasQuest& entry = atlas_->quests()[quest_rank];
      const QuestInfo* info = catalog_ != nullptr ? catalog_->Find(entry.first_quest_id) : nullptr;
      if (!QuestInCategory(info, catalog_, state.category) ||
          (!AtlasMatches(entry, catalog_, label_of(region), search) &&
           !AtlasNamedByArc(entry, named_by_arc)) ||
          (state.atlas_here && !here(entry))) {
        continue;
      }
      ro::ui::QuestAtlasRowView row;
      AtlasRowDepth depth = shown ? AtlasRowDepth::kListed : AtlasRowDepth::kCounted;
      if (entry.first_quest_id == state.selected_atlas) {
        depth = AtlasRowDepth::kDetailed;
      }
      ComposeAtlasRow(entry, facts, depth, state.selected_atlas_step, row);
      if (Passes(state.atlas_filter, row.look)) {
        atlas_rows_.push_back(row);
      }
    }
    slices.emplace_back(first, atlas_rows_.size() - first);
  }
  // ⚠ LES SPANS SE PRENNENT ICI, `atlas_rows_` NE BOUGERA PLUS.
  for (std::size_t rank = 0; rank < slices.size(); ++rank) {
    const auto [first, count] = slices[rank];
    if (count == 0) {
      continue;
    }
    const AtlasRegion& region = atlas_->regions()[rank];
    atlas_groups_.push_back(ro::ui::QuestAtlasGroupView{
        .key = region.key,
        .label = label_of(region),
        .rows = std::span<const ro::ui::QuestAtlasRowView>(atlas_rows_).subspan(first, count)});
  }
  view_.atlas_groups = atlas_groups_;
  if (state.selected_atlas == 0) {
    return;
  }
  const auto chosen =
      std::ranges::find(atlas_rows_, state.selected_atlas, &ro::ui::QuestAtlasRowView::entry_id);
  if (chosen != atlas_rows_.end()) {
    view_.selected_atlas = &*chosen;
  } else if (const AtlasQuest* entry = atlas_->Find(state.selected_atlas); entry != nullptr) {
    // CHOISIE MAIS CACHÉE par un filtre ou la recherche : son détail reste.
    ComposeAtlasRow(*entry, facts, AtlasRowDepth::kDetailed, state.selected_atlas_step,
                    selected_atlas_row_);
    view_.selected_atlas = &selected_atlas_row_;
  }
}

}  // namespace moonclient
