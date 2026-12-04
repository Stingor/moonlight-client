#include "quest/quest_bug_report.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <string>

#include "ro/core/i18n.h"
#include "ro/net/bug_report.h"

namespace moonclient {
namespace {

using ro::ui::QuestTab;

// CE QUE LE RAPPORT GARDE, du plus riche au plus sobre : le premier qui tient
// dans le contexte part.
enum class Detail : std::uint8_t {
  kFull,
  // Sans noms de monstres, titres raccourcis.
  kTerse,
  // Sans chasses ni textes : identifiants, états et comptes.
  kBare,
};
constexpr std::array kDetails = {Detail::kFull, Detail::kTerse, Detail::kBare};

// Les bornes d'un texte selon le détail, en octets.
constexpr std::size_t kTitleFullBytes = 64;
constexpr std::size_t kTitleTerseBytes = 32;
constexpr std::size_t kMobNameBytes = 24;
constexpr std::size_t kSearchBytes = 48;
constexpr std::size_t kProblemBytes = 96;
// Les chasses détaillées d'une quête ; les autres se comptent.
constexpr std::size_t kMostHunts = 5;
// Les étapes de l'atlas que le rapport nomme comme étant au journal.
constexpr std::size_t kMostStepsInJournal = 4;

[[nodiscard]] const char* TabWord(QuestTab tab) {
  switch (tab) {
    case QuestTab::kActive:
      return "active";
    case QuestTab::kSuspended:
      return "suspended";
    case QuestTab::kHistory:
      return "history";
    case QuestTab::kRecommended:
      return "recommended";
    case QuestTab::kWaiting:
      return "waiting";
    case QuestTab::kAtlas:
      return "atlas";
  }
  return "?";
}

[[nodiscard]] const char* SortWord(ro::ui::QuestSort sort) {
  switch (sort) {
    case ro::ui::QuestSort::kRecent:
      return "recent";
    case ro::ui::QuestSort::kTimeLeft:
      return "time_left";
    case ro::ui::QuestSort::kName:
      return "name";
    case ro::ui::QuestSort::kProgress:
      return "progress";
  }
  return "?";
}

[[nodiscard]] const char* AtlasFilterWord(ro::ui::QuestAtlasFilter filter) {
  switch (filter) {
    case ro::ui::QuestAtlasFilter::kAll:
      return "all";
    case ro::ui::QuestAtlasFilter::kToDo:
      return "to_do";
    case ro::ui::QuestAtlasFilter::kInProgress:
      return "in_progress";
    case ro::ui::QuestAtlasFilter::kDone:
      return "done";
  }
  return "?";
}

[[nodiscard]] const char* EndingWord(ro::sim::QuestEndReason reason) {
  switch (reason) {
    case ro::sim::QuestEndReason::kCompleted:
      return "completed";
    case ro::sim::QuestEndReason::kErased:
      return "erased";
    case ro::sim::QuestEndReason::kReplaced:
      return "replaced";
    case ro::sim::QuestEndReason::kRetired:
      return "retired";
  }
  return "?";
}

// LES ONGLETS DU JOURNAL, où `selected` désigne une quête.
[[nodiscard]] bool ShowsJournalQuest(QuestTab tab) {
  return tab == QuestTab::kActive || tab == QuestTab::kSuspended || tab == QuestTab::kWaiting ||
         tab == QuestTab::kHistory;
}

[[nodiscard]] bool Contains(const std::vector<std::uint32_t>& ids, std::uint32_t id) {
  return std::ranges::find(ids, id) != ids.end();
}

// Ce que le serveur a dit de son achèvement : `null` tant qu'il n'a rien dit.
[[nodiscard]] const char* FinishedOnServer(const ro::sim::QuestLog& log, std::uint32_t quest_id) {
  if (!log.standing().has_value()) {
    return "null";
  }
  return JsonFlag(Contains(log.standing()->finished_quests, quest_id));
}

[[nodiscard]] std::string Title(const QuestCatalog* catalog, std::uint32_t quest_id,
                                std::size_t most_bytes) {
  const QuestInfo* info = catalog != nullptr ? catalog->Find(quest_id) : nullptr;
  return info != nullptr ? JsonClipped(info->title, most_bytes) : std::string();
}

[[nodiscard]] std::string WindowFields(const QuestBugScene& scene, Detail detail) {
  const ro::ui::QuestWindowState& window = *scene.window;
  const ro::sim::QuestLog& log = *scene.log;
  const auto active = std::ranges::count_if(
      log.quests(), [](const ro::sim::QuestRecord& quest) { return quest.active; });
  std::string fields = std::format(
      R"("quest_window":{{"tab":"{}","sort":"{}","category":"{}","grouped":{},"journal":{},)"
      R"("active":{},"list_received":{},"standing_known":{})",
      TabWord(window.tab), SortWord(window.sort), JsonClipped(window.category, kSearchBytes),
      JsonFlag(window.group_by_category), log.quests().size(), active,
      JsonFlag(scene.list_received), JsonFlag(log.standing().has_value()));
  if (scene.kept != nullptr) {
    fields += std::format(R"(,"tracked":{},"history":{})", scene.kept->tracked.size(),
                          scene.kept->history.size());
  } else {
    fields += R"(,"character_known":false)";
  }
  const std::string_view search = window.search.data();
  if (detail != Detail::kBare && !search.empty()) {
    fields += std::format(R"(,"search":"{}")", JsonClipped(search, kSearchBytes));
  }
  fields += '}';
  // UN FICHIER QUI MANQUE explique à lui seul un journal sans titres ou un
  // onglet vide.
  if (scene.catalog == nullptr) {
    fields +=
        std::format(R"(,"catalog_problem":"{}")",
                    detail == Detail::kBare ? std::string("?")
                                            : JsonClipped(scene.catalog_problem, kProblemBytes));
  }
  if (scene.atlas == nullptr && window.tab == QuestTab::kAtlas) {
    fields +=
        std::format(R"(,"atlas_problem":"{}")",
                    detail == Detail::kBare ? std::string("?")
                                            : JsonClipped(scene.atlas_problem, kProblemBytes));
  }
  return fields;
}

[[nodiscard]] std::string HuntFields(const ro::sim::QuestRecord& quest, Detail detail) {
  if (detail == Detail::kBare) {
    const auto done = std::ranges::count_if(
        quest.hunts, [](const ro::sim::QuestHunt& hunt) { return hunt.done(); });
    return std::format(R"(,"hunts_done":{},"hunts":{})", done, quest.hunts.size());
  }
  std::string fields = R"(,"hunts":[)";
  const std::size_t shown = std::min(quest.hunts.size(), kMostHunts);
  for (std::size_t rank = 0; rank < shown; ++rank) {
    const ro::sim::QuestHunt& hunt = quest.hunts[rank];
    fields += std::format(R"({}{{"hunt_id":{},"mob_id":{},"mob_type":{},"killed":{},"total":{})",
                          rank == 0 ? "" : ",", hunt.hunt_id, hunt.mob_id, hunt.mob_type,
                          hunt.killed, hunt.total);
    if (hunt.level_min != 0 || hunt.level_max != 0) {
      fields += std::format(R"(,"levels":[{},{}])", hunt.level_min, hunt.level_max);
    }
    if (detail == Detail::kFull && !hunt.mob_name.empty()) {
      fields += std::format(R"(,"name":"{}")", JsonClipped(hunt.mob_name, kMobNameBytes));
    }
    fields += '}';
  }
  fields += ']';
  if (quest.hunts.size() > shown) {
    fields += std::format(R"(,"hunts_more":{})", quest.hunts.size() - shown);
  }
  return fields;
}

[[nodiscard]] std::string Spot(std::string_view key, const std::string& map_name, int cell_x,
                               int cell_y) {
  return std::format(R"(,"{}":{{"map":"{}","x":{},"y":{}}})", key, JsonEscaped(map_name), cell_x,
                     cell_y);
}

// LA QUÊTE CHOISIE AU JOURNAL OU DANS L'HISTORIQUE.
[[nodiscard]] std::string JournalQuestFields(const QuestBugScene& scene, std::uint32_t quest_id,
                                             Detail detail) {
  const ro::sim::QuestLog& log = *scene.log;
  const QuestInfo* info = scene.catalog != nullptr ? scene.catalog->Find(quest_id) : nullptr;
  std::string fields = std::format(R"("quest":{{"quest_id":{})", quest_id);
  if (detail != Detail::kBare) {
    fields += std::format(R"(,"title":"{}")",
                          Title(scene.catalog, quest_id,
                                detail == Detail::kFull ? kTitleFullBytes : kTitleTerseBytes));
  }
  fields += std::format(R"(,"in_catalog":{})", JsonFlag(info != nullptr));
  if (info != nullptr && info->cooldown) {
    fields += R"(,"cooldown":true)";
  }
  const ro::sim::QuestRecord* quest = log.Find(quest_id);
  fields += std::format(R"(,"in_journal":{})", JsonFlag(quest != nullptr));
  if (quest != nullptr) {
    fields += std::format(R"(,"active":{},"started_unix_s":{},"expires_unix_s":{})",
                          JsonFlag(quest->active), quest->started_unix_s, quest->expires_unix_s);
    if (quest->expires_unix_s != 0) {
      fields += std::format(R"(,"seconds_left":{})",
                            static_cast<std::int64_t>(quest->expires_unix_s) - scene.now_unix_s);
    }
    fields += HuntFields(*quest, detail);
  }
  fields += std::format(R"(,"finished_on_server":{})", FinishedOnServer(log, quest_id));
  if (scene.kept != nullptr) {
    fields += std::format(R"(,"tracked":{})", JsonFlag(Contains(scene.kept->tracked, quest_id)));
    const auto left =
        std::ranges::find(scene.kept->history, quest_id, &QuestHistoryEntry::quest_id);
    if (left != scene.kept->history.end()) {
      fields += std::format(R"(,"left":{{"left_unix_s":{})", left->left_unix_s);
      if (left->ending.has_value()) {
        fields += std::format(R"(,"ending":"{}")", EndingWord(left->ending->reason));
        if (left->ending->next_quest_id != 0) {
          fields += std::format(R"(,"next_quest_id":{})", left->ending->next_quest_id);
        }
      }
      fields += '}';
    }
  }
  if (scene.selected_npc.has_value()) {
    const QuestNpc& npc = *scene.selected_npc;
    fields += Spot("npc", npc.map_name, npc.cell_x, npc.cell_y);
  }
  if (scene.selected_place.has_value()) {
    const QuestPlace& place = *scene.selected_place;
    fields += Spot("place", place.map_name, place.cell_x, place.cell_y);
  }
  if (scene.selected_retouched) {
    fields += R"(,"staff_retouched":true)";
  }
  if (const AtlasQuest* entry =
          scene.atlas != nullptr ? scene.atlas->FindByStep(quest_id) : nullptr;
      entry != nullptr) {
    const auto rank = std::ranges::find(entry->steps, quest_id) - entry->steps.begin();
    fields +=
        std::format(R"(,"atlas":{{"first_quest_id":{},"step":{},"steps":{},"linear":{}}})",
                    entry->first_quest_id, rank + 1, entry->steps.size(), JsonFlag(entry->linear));
  }
  fields += '}';
  return fields;
}

// L'AFFICHE RECOMMANDÉE CHOISIE, et l'étape dépliée de son parcours.
[[nodiscard]] std::string RecommendedFields(const QuestBugScene& scene, Detail detail) {
  const ro::ui::QuestWindowState& window = *scene.window;
  const RecommendedQuest* poster =
      scene.recommended != nullptr ? scene.recommended->Find(window.selected_recommended) : nullptr;
  std::string fields = std::format(R"("recommended":{{"entry_id":{},"known":{})",
                                   window.selected_recommended, JsonFlag(poster != nullptr));
  if (poster == nullptr) {
    return fields + '}';
  }
  if (detail != Detail::kBare) {
    fields += std::format(
        R"(,"title":"{}")",
        JsonClipped(poster->title, detail == Detail::kFull ? kTitleFullBytes : kTitleTerseBytes));
  }
  fields += std::format(R"(,"has_chain":{})", JsonFlag(poster->chain.has_value()));
  const QuestChainStep* step = nullptr;
  if (poster->chain.has_value() && !window.chain_step_open.empty()) {
    if (const std::optional<std::size_t> rank = poster->chain->RankOf(window.chain_step_open);
        rank.has_value()) {
      step = &poster->chain->steps[*rank];
    }
  }
  if (!window.chain_step_open.empty()) {
    fields += std::format(R"(,"step":{{"key":"{}","known":{})",
                          JsonClipped(window.chain_step_open, kTitleTerseBytes),
                          JsonFlag(step != nullptr));
    if (step != nullptr) {
      if (scene.kept != nullptr) {
        const auto marks = scene.kept->chain_marks.find(poster->entry_id);
        const bool marked = marks != scene.kept->chain_marks.end() &&
                            std::ranges::find(marks->second, step->key) != marks->second.end();
        fields += std::format(R"(,"marked":{})", JsonFlag(marked));
      }
      fields += R"(,"quests":[)";
      for (std::size_t rank = 0; rank < step->quests.size(); ++rank) {
        const std::uint32_t quest_id = step->quests[rank];
        fields += std::format(R"({}{{"quest_id":{},"in_journal":{},"finished_on_server":{}}})",
                              rank == 0 ? "" : ",", quest_id,
                              JsonFlag(scene.log->Find(quest_id) != nullptr),
                              FinishedOnServer(*scene.log, quest_id));
      }
      fields += ']';
      if (!step->variable.empty()) {
        const std::optional<std::int32_t> value =
            scene.log->standing().has_value() ? scene.log->standing()->VariableOf(step->variable)
                                              : std::nullopt;
        fields += std::format(R"(,"variable":"{}","value":{},"started_at":{},"done_at":{})",
                              JsonClipped(step->variable, kTitleTerseBytes),
                              value.has_value() ? std::to_string(*value) : std::string("null"),
                              step->started_at, step->done_at);
      }
    }
    fields += '}';
  }
  return fields + '}';
}

// LA QUÊTE CHOISIE DANS L'ATLAS : l'entrée, l'étape regardée, celles au journal.
[[nodiscard]] std::string AtlasFields(const QuestBugScene& scene, Detail detail) {
  const ro::ui::QuestWindowState& window = *scene.window;
  std::string fields = std::format(R"("atlas":{{"filter":"{}","here":{},"first_quest_id":{})",
                                   AtlasFilterWord(window.atlas_filter),
                                   JsonFlag(window.atlas_here), window.selected_atlas);
  const AtlasQuest* entry = scene.atlas != nullptr && window.selected_atlas != 0
                                ? scene.atlas->Find(window.selected_atlas)
                                : nullptr;
  if (entry == nullptr) {
    return fields + '}';
  }
  if (detail != Detail::kBare) {
    fields += std::format(R"(,"title":"{}","region":"{}")",
                          Title(scene.catalog, entry->first_quest_id,
                                detail == Detail::kFull ? kTitleFullBytes : kTitleTerseBytes),
                          JsonClipped(entry->region, kTitleTerseBytes));
  }
  fields += std::format(R"(,"steps":{},"linear":{},"chosen_step":{})", entry->steps.size(),
                        JsonFlag(entry->linear), window.selected_atlas_step);
  if (scene.kept != nullptr) {
    const bool marked = std::ranges::any_of(entry->steps, [&scene](std::uint32_t step) {
      return Contains(scene.kept->atlas_marks, step);
    });
    fields += std::format(R"(,"marked":{})", JsonFlag(marked));
  }
  fields += R"(,"steps_in_journal":[)";
  std::size_t named = 0;
  for (const std::uint32_t step : entry->steps) {
    if (named < kMostStepsInJournal && scene.log->Find(step) != nullptr) {
      fields += std::format("{}{}", named == 0 ? "" : ",", step);
      ++named;
    }
  }
  fields += ']';
  if (scene.log->standing().has_value()) {
    const auto finished = std::ranges::count_if(entry->steps, [&scene](std::uint32_t step) {
      return Contains(scene.log->standing()->finished_quests, step);
    });
    fields += std::format(R"(,"steps_finished_on_server":{})", finished);
  }
  return fields + '}';
}

[[nodiscard]] std::string Fields(const QuestBugScene& scene, Detail detail) {
  const ro::ui::QuestWindowState& window = *scene.window;
  std::string fields = WindowFields(scene, detail);
  if (ShowsJournalQuest(window.tab) && window.selected != 0) {
    fields += ',';
    fields += JournalQuestFields(scene, window.selected, detail);
  } else if (window.tab == QuestTab::kRecommended && window.selected_recommended != 0) {
    fields += ',';
    fields += RecommendedFields(scene, detail);
  } else if (window.tab == QuestTab::kAtlas) {
    fields += ',';
    fields += AtlasFields(scene, detail);
  }
  return fields;
}

// Le titre d'une quête pour le libellé : le catalogue, sinon « ? ».
[[nodiscard]] std::string LabelTitle(const QuestCatalog* catalog, std::uint32_t quest_id) {
  const QuestInfo* info = catalog != nullptr ? catalog->Find(quest_id) : nullptr;
  return info != nullptr && !info->title.empty() ? info->title : std::string("?");
}

[[nodiscard]] std::string Label(const QuestBugScene& scene) {
  const ro::ui::QuestWindowState& window = *scene.window;
  std::array<char, kBugReportLabelBytes> label{};
  if (ShowsJournalQuest(window.tab) && window.selected != 0) {
    std::snprintf(label.data(), label.size(), ro::core::Tr("Quête : %s (#%u)"),
                  LabelTitle(scene.catalog, window.selected).c_str(),
                  static_cast<unsigned>(window.selected));
  } else if (window.tab == QuestTab::kRecommended && window.selected_recommended != 0) {
    const RecommendedQuest* poster = scene.recommended != nullptr
                                         ? scene.recommended->Find(window.selected_recommended)
                                         : nullptr;
    std::snprintf(label.data(), label.size(), ro::core::Tr("Quête recommandée : %s (#%u)"),
                  poster != nullptr && !poster->title.empty() ? poster->title.c_str() : "?",
                  static_cast<unsigned>(window.selected_recommended));
  } else if (window.tab == QuestTab::kAtlas && window.selected_atlas != 0) {
    std::snprintf(label.data(), label.size(), ro::core::Tr("Atlas des quêtes : %s (#%u)"),
                  LabelTitle(scene.catalog, window.selected_atlas).c_str(),
                  static_cast<unsigned>(window.selected_atlas));
  } else {
    std::snprintf(label.data(), label.size(), "%s", ro::core::Tr("Journal des quêtes"));
  }
  return label.data();
}

}  // namespace

BugReportContext QuestBugReport(const QuestBugScene& scene) {
  BugReportContext report;
  for (const Detail detail : kDetails) {
    report = FieldsBugReport(Label(scene), Fields(scene, detail));
    if (report.json.size() <= ro::net::kBugReportContextMostBytes) {
      break;
    }
  }
  report.category = static_cast<std::uint8_t>(ro::net::BugReportCategory::kQuest);
  return report;
}

}  // namespace moonclient
