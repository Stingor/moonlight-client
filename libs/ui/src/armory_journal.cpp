// L'onglet Journal de l'armurerie : les gestes du compte, les plus récents
// d'abord, ceux d'ensemble repliés sous leur en-tête. Voir `armory_parts.h`.

#include "ro/ui/armory_journal.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {

std::vector<ArmoryLogGroup> ArmoryLogGroupsOf(std::span<const ArmoryLogLineView> lines) {
  std::vector<ArmoryLogGroup> groups;
  std::size_t at = 0;
  while (at < lines.size()) {
    const std::uint8_t cause = lines[at].cause;
    if (cause == 0) {
      groups.push_back(ArmoryLogGroup{.head = at});
      ++at;
      continue;
    }
    // LA SUITE DES LIGNES DE MÊME CAUSE, et ce qui la suit.
    std::size_t end = at;
    while (end < lines.size() && lines[end].cause == cause) {
      ++end;
    }
    if (end < lines.size() && lines[end].action == cause && lines[end].cause == 0) {
      groups.push_back(ArmoryLogGroup{.head = end, .first = at, .count = end - at});
      at = end + 1;
      continue;
    }
    for (; at < end; ++at) {
      groups.push_back(ArmoryLogGroup{.head = at});
    }
  }
  return groups;
}

namespace {

enum class JournalColumn : std::uint8_t { kWhen, kWords, kItem, kSet, kWho, kCount };

[[nodiscard]] constexpr int ColumnRank(JournalColumn column) noexcept {
  return static_cast<int>(column);
}

// Les colonnes, en pixels d'art ; le geste prend le reste.
// L'heure tient « jj/mm/aaaa hh:mm » : une ligne d'une autre année le dit.
constexpr float kWhenColumnPixels = 128.0F;
constexpr float kItemColumnPixels = 170.0F;
constexpr float kSetColumnPixels = 110.0F;
constexpr float kWhoColumnPixels = 96.0F;

// UNE LIGNE : son heure, en feuille ou en nœud qui replie les siennes. Vrai
// quand le nœud est ouvert.
[[nodiscard]] bool DrawRow(const ArmoryLogLineView& line, bool folds) {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(ColumnRank(JournalColumn::kWhen));
  // L'IDENTITÉ EST LE CURSEUR : un nœud ouvert le reste quand une page
  // s'ajoute.
  const std::string id = std::to_string(line.cursor);
  ImGui::PushID(id.c_str());
  const ImGuiTreeNodeFlags flags =
      ImGuiTreeNodeFlags_SpanAllColumns |
      (folds ? ImGuiTreeNodeFlags_None
             : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen);
  const bool opened = ImGui::TreeNodeEx("##ligne", flags, "%s", line.when.c_str());
  ImGui::PopID();
  ImGui::TableSetColumnIndex(ColumnRank(JournalColumn::kWords));
  Unformatted(line.words);
  ImGui::TableSetColumnIndex(ColumnRank(JournalColumn::kItem));
  Unformatted(line.item);
  ImGui::TableSetColumnIndex(ColumnRank(JournalColumn::kSet));
  Unformatted(line.set);
  ImGui::TableSetColumnIndex(ColumnRank(JournalColumn::kWho));
  FaintText(line.who);
  return folds && opened;
}

void DrawLines(const ArmoryJournalView& journal, const SkinArt& art, float below) {
  const auto flags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter |
                     ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                     ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
  if (!ImGui::BeginTable("##journal", ColumnRank(JournalColumn::kCount), flags,
                         ImVec2(0.0F, -below))) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  ImGui::TableSetupColumn(core::Tr("Heure"), ImGuiTableColumnFlags_WidthFixed,
                          Px(kWhenColumnPixels));
  ImGui::TableSetupColumn(core::Tr("Geste"), ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(core::Tr("Pièce"), ImGuiTableColumnFlags_WidthFixed,
                          Px(kItemColumnPixels));
  ImGui::TableSetupColumn(core::Tr("Set"), ImGuiTableColumnFlags_WidthFixed, Px(kSetColumnPixels));
  ImGui::TableSetupColumn(core::Tr("Personnage"), ImGuiTableColumnFlags_WidthFixed,
                          Px(kWhoColumnPixels));
  ImGui::TableHeadersRow();
  for (const ArmoryLogGroup& group : ArmoryLogGroupsOf(journal.lines)) {
    if (!DrawRow(journal.lines[group.head], group.count > 0)) {
      continue;
    }
    for (std::size_t member = group.first; member < group.first + group.count; ++member) {
      static_cast<void>(DrawRow(journal.lines[member], false));
    }
    ImGui::TreePop();
  }
  PaintWindowScrollbar(art);
  ImGui::EndTable();
}

}  // namespace

void DrawArmoryJournalTab(const ArmoryView& view, const SkinArt& art, float bottom_room,
                          ArmoryWindowAction& action) {
  const ArmoryJournalView& journal = *view.journal;
  const bool may_ask = !journal.asking && !ArmoryGesturesShut(view);
  ImGui::BeginDisabled(!may_ask);
  if (SkinSmallButton(core::Tr("Actualiser"), art)) {
    action.verb = ArmoryVerb::kLogRefresh;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  if (journal.asking) {
    FaintText(core::Tr("Lecture du journal…"));
  } else if (journal.read && journal.lines.empty()) {
    FaintText(core::Tr("Le journal est vide."));
  } else {
    FaintText(core::Tr("Les gestes du compte, les plus récents d'abord."));
  }
  // « PLUS ANCIENNES » SOUS LA TABLE, à la place que garde le pied.
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  DrawLines(journal, art, bottom_room + SkinSmallButtonHeight(art) + 2.0F * spacing);
  if (journal.more) {
    ImGui::BeginDisabled(!may_ask);
    if (SkinSmallButton(core::Tr("Plus anciennes"), art)) {
      action.verb = ArmoryVerb::kLogOlder;
    }
    ImGui::EndDisabled();
  }
}

}  // namespace ro::ui
