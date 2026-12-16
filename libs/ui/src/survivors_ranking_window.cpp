#include "ro/ui/survivors_ranking_window.h"

#include <cstdio>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/survivors_hud.h"
#include "ro/ui/survivors_records_window.h"
#include "ro/ui/window_bounds.h"
#include "ro/ui/window_name.h"

#include "survivors_meta_text.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

inline constexpr const char* kRankingTitle = core::TrText("Classement des Survivants");

constexpr float kFirstWidth = 560.0F;
constexpr float kFirstHeight = 520.0F;
constexpr std::size_t kCellSize = 48;
constexpr std::size_t kLineSize = 96;
constexpr std::int64_t kSecondsPerMinute = 60;
// Rang, nom, score, temps, niveau, partie vérifiée.
constexpr int kColumns = 6;
constexpr ImGuiTableFlags kTableFlags =
    ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH;

// L'arène montrée : une case par arène classée, ou son seul nom.
void DrawArenas(SurvivorsRankingState& state, const SurvivorsRankingView& view,
                const SkinArt& art) {
  if (view.arenas.size() <= 1) {
    if (*view.arena_name != '\0') ImGui::Text(core::Tr("Arène : %s"), view.arena_name);
    return;
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(core::Tr("Arène"));
  for (const SurvivorsArenaChoice& choice : view.arenas) {
    ImGui::SameLine();
    ImGui::PushID(choice.arena_id);
    const bool chosen = choice.arena_id == view.arena_id;
    if (SkinRadio(choice.name, chosen, art) && !chosen) state.arena_id = choice.arena_id;
    ImGui::PopID();
  }
}

// La classe montrée : une case par classe classée, ou son seul nom.
void DrawClasses(SurvivorsRankingState& state, const SurvivorsRankingView& view,
                 const SkinArt& art) {
  if (view.classes.size() <= 1) {
    if (*view.class_name != '\0') ImGui::Text(core::Tr("Classe : %s"), view.class_name);
    return;
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(core::Tr("Classe"));
  for (const SurvivorsClassChoice& choice : view.classes) {
    ImGui::SameLine();
    ImGui::PushID(choice.class_id);
    const bool chosen = choice.class_id == view.class_id;
    if (SkinRadio(choice.name, chosen, art) && !chosen) state.class_id = choice.class_id;
    ImGui::PopID();
  }
}

[[nodiscard]] SurvivorsRankingTab NextTab(SurvivorsRankingTab tab) noexcept {
  switch (tab) {
    case SurvivorsRankingTab::kRanked:
      return SurvivorsRankingTab::kChallenge;
    case SurvivorsRankingTab::kChallenge:
      return SurvivorsRankingTab::kNight;
    case SurvivorsRankingTab::kNight:
      break;
  }
  return SurvivorsRankingTab::kRanked;
}

// Le score d'une ligne : un nombre, ou le temps d'une Nuit.
void PutScore(std::array<char, kCellSize>& cell, std::uint64_t score, bool night) {
  std::snprintf(cell.data(), cell.size(), "%s",
                night ? SurvivorsClockText(score).data() : SurvivorsZeny(score).data());
}

void DrawTabs(SurvivorsRankingState& state, SurvivorsRankingAsk& asked, const SkinArt& art) {
  SurvivorsRankingTab chosen = state.tab;
  const auto tab = [&state, &chosen, &art](const char* label, SurvivorsRankingTab which) {
    if (SkinToggleButton(label, state.tab == which, art)) chosen = which;
  };
  tab(core::Tr("Partie classée"), SurvivorsRankingTab::kRanked);
  ImGui::SameLine();
  tab(core::Tr("Défi de la semaine"), SurvivorsRankingTab::kChallenge);
  ImGui::SameLine();
  tab(core::Tr("Nuit sans fin"), SurvivorsRankingTab::kNight);
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
      ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
    chosen = NextTab(state.tab);
  }
  if (chosen != state.tab) {
    state.tab = chosen;
    asked.tab_changed = true;
  }
}

void DrawTable(const SurvivorsRankingPage& page, bool night) {
  if (!ImGui::BeginTable("##ranking", kColumns, kTableFlags)) return;
  ImGui::TableSetupColumn(core::Tr("Rang"));
  ImGui::TableSetupColumn(core::Tr("Personnage"), ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(night ? core::Tr("Nuit") : core::Tr("Score"));
  ImGui::TableSetupColumn(core::Tr("Temps"));
  ImGui::TableSetupColumn(core::Tr("Niveau"));
  ImGui::TableSetupColumn(core::Tr("Vérifiée"));
  ImGui::TableHeadersRow();
  std::array<char, kCellSize> cell = {};
  for (const SurvivorsRankingRow& row : page.rows) {
    ImGui::TableNextRow();
    if (page.own_rank > 0 && row.rank == page.own_rank) {
      ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, kSurvivorsOwnRowBack);
      ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, kSurvivorsOwnRowBack);
    }
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(SurvivorsRankText(row.rank).data());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(row.name);
    ImGui::TableNextColumn();
    PutScore(cell, row.score, night);
    ImGui::TextUnformatted(cell.data());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(SurvivorsClockText(row.survived_ms).data());
    ImGui::TableNextColumn();
    std::snprintf(cell.data(), cell.size(), "%d", row.level);
    ImGui::TextUnformatted(cell.data());
    ImGui::TableNextColumn();
    // Une partie que le serveur n'a pas encore rejouée laisse sa case vide.
    if (row.verified) ImGui::TextUnformatted(core::Tr("Oui"));
  }
  ImGui::EndTable();
}

// La place du joueur quand sa ligne n'est pas dans le tableau.
void DrawOwnLine(const SurvivorsRankingPage& page, bool night) {
  std::array<char, kLineSize> line = {};
  std::array<char, kCellSize> score = {};
  switch (SurvivorsOwnPlaceOf(page)) {
    case SurvivorsOwnPlace::kInTable:
      return;
    case SurvivorsOwnPlace::kPinned:
      ImGui::Separator();
      PutScore(score, page.own_score, night);
      std::snprintf(line.data(), line.size(), core::Tr("Vous : %s — %s"),
                    SurvivorsRankText(page.own_rank).data(), score.data());
      ImGui::TextUnformatted(line.data());
      return;
    case SurvivorsOwnPlace::kUnranked:
      ImGui::Separator();
      FaintText(core::Tr("Vous n'êtes pas encore classé."));
      return;
  }
}

void DrawPage(const SurvivorsRankingPage& page, bool night) {
  if (!page.received) {
    FaintText(core::Tr("Demande au serveur…"));
    return;
  }
  if (page.rows.empty()) {
    FaintText(night ? core::Tr("Aucune Nuit classée.") : core::Tr("Aucune partie classée."));
  } else {
    DrawTable(page, night);
  }
  DrawOwnLine(page, night);
}

void DrawAge(const SurvivorsRankingPage& page) {
  if (!page.received) return;
  std::array<char, kLineSize> line = {};
  if (page.age_s < kSecondsPerMinute) {
    std::snprintf(line.data(), line.size(), core::Tr("il y a %d s"), static_cast<int>(page.age_s));
  } else {
    std::snprintf(line.data(), line.size(), core::Tr("il y a %d min"),
                  static_cast<int>(page.age_s / kSecondsPerMinute));
  }
  ImGui::SameLine();
  FaintText(line.data());
}

}  // namespace

SurvivorsOwnPlace SurvivorsOwnPlaceOf(const SurvivorsRankingPage& page) noexcept {
  if (page.own_rank <= 0) return SurvivorsOwnPlace::kUnranked;
  for (const SurvivorsRankingRow& row : page.rows) {
    if (row.rank == page.own_rank) return SurvivorsOwnPlace::kInTable;
  }
  return SurvivorsOwnPlace::kPinned;
}

SurvivorsRankingAsk DrawSurvivorsRankingWindow(SurvivorsRankingState& state,
                                               const SurvivorsRankingView& view,
                                               const SkinArt& art) {
  SurvivorsRankingAsk asked;
  if (!state.open) return asked;
  static WindowName name(kRankingTitle, kSurvivorsRankingId);
  ImGui::SetNextWindowSize(ImVec2(kFirstWidth, kFirstHeight), ImGuiCond_FirstUseEver);
  ConstrainNextWindowToScreen(name.Get());
  if (!BeginSkinnedWindow(name.Get(), &state.open, art)) {
    EndSkinnedWindow();
    return asked;
  }
  std::array<char, kLineSize> line = {};
  std::snprintf(line.data(), line.size(), core::Tr("Règles %d"), view.ruleset);
  FaintText(line.data());
  DrawArenas(state, view, art);
  DrawClasses(state, view, art);
  DrawTabs(state, asked, art);
  ImGui::Separator();
  const bool night = state.tab == SurvivorsRankingTab::kNight;
  const bool challenge = state.tab == SurvivorsRankingTab::kChallenge;
  if (night) {
    FaintText(core::Tr("Le temps tenu après la victoire d'une partie classée."));
  }
  if (challenge) {
    ImGui::TextUnformatted(SurvivorsWeekText(view.week_year, view.week_number).data());
  }
  const SurvivorsRankingPage& page = night ? view.night : challenge ? view.challenge : view.ranked;
  DrawPage(page, night);
  ImGui::Separator();
  if (!view.refresh_ready) ImGui::BeginDisabled();
  const bool refresh = SkinSmallButton(core::Tr("Actualiser"), art);
  if (!view.refresh_ready) ImGui::EndDisabled();
  ImGui::SameLine();
  if (SkinSmallButton(core::Tr("Fermer"), art)) state.open = false;
  DrawAge(page);
  EndSkinnedWindow();
  asked.refresh = refresh && view.refresh_ready;
  return asked;
}

}  // namespace ro::ui
