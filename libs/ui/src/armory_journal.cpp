// L'onglet Journal de l'armurerie : les gestes du compte, les plus récents
// d'abord, ceux d'ensemble repliés sous leur en-tête. Voir `armory_parts.h`.

#include "ro/ui/armory_journal.h"

#include <algorithm>
#include <array>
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

// LES COLONNES SE PARTAGENT CE QUE L'HEURE LAISSE, en parts de la largeur :
// aucune ne prend la place d'une autre quand la fenêtre se rétrécit. L'heure
// se mesure. Chacune garde au moins son plancher, en pixels d'art.
struct StretchColumn {
  float share = 0.0F;
  float least_pixels = 0.0F;
};

constexpr std::size_t kStretchColumnCount = static_cast<std::size_t>(JournalColumn::kCount) -
                                            static_cast<std::size_t>(JournalColumn::kWords);

// Dans l'ordre des colonnes, depuis le geste.
constexpr std::array<StretchColumn, kStretchColumnCount> kStretchColumns = {{
    {.share = 240.0F, .least_pixels = 120.0F},
    {.share = 170.0F, .least_pixels = 64.0F},
    {.share = 110.0F, .least_pixels = 64.0F},
    {.share = 96.0F, .least_pixels = 64.0F},
}};

[[nodiscard]] constexpr float ShareOf(JournalColumn column) noexcept {
  return kStretchColumns[static_cast<std::size_t>(column) -
                         static_cast<std::size_t>(JournalColumn::kWords)]
      .share;
}

// LA PLACE QU'ELLES DEMANDENT ENSEMBLE : le partage étant au prorata, c'est
// la colonne dont le plancher pèse le plus contre sa part qui la fixe.
[[nodiscard]] constexpr float LeastStretchRoomPixels() noexcept {
  float shares = 0.0F;
  for (const StretchColumn& column : kStretchColumns) {
    shares += column.share;
  }
  float room = 0.0F;
  for (const StretchColumn& column : kStretchColumns) {
    room = std::max(room, column.least_pixels * shares / column.share);
  }
  return room;
}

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

void DrawLines(ArmoryWindowState& state, const ArmoryJournalView& journal, const SkinArt& art,
               float below) {
  // L'HEURE SE MESURE SUR LES LIGNES MONTRÉES, flèche du nœud comprise : sa
  // largeur suit la police, l'échelle, et l'année qu'une ligne ancienne dit.
  float when_width = TextWidth(core::Tr("Heure"));
  for (const ArmoryLogLineView& line : journal.lines) {
    when_width = std::max(when_width, TextWidth(line.when) + ImGui::GetTreeNodeToLabelSpacing());
  }
  NoteArmoryLeastWidth(state, ImGui::GetCursorScreenPos().x +
                                  ArmoryTableMargins(ColumnRank(JournalColumn::kCount)) +
                                  when_width + Px(LeastStretchRoomPixels()));
  const auto flags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter |
                     ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                     ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
  if (!ImGui::BeginTable("##journal", ColumnRank(JournalColumn::kCount), flags,
                         ImVec2(0.0F, -below))) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  // SANS POIGNÉE : une colonne qu'on peut tirer garde sa largeur d'une image à
  // l'autre, et ne suivrait plus sa mesure.
  ImGui::TableSetupColumn(core::Tr("Heure"),
                          ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize,
                          when_width);
  ImGui::TableSetupColumn(core::Tr("Geste"), ImGuiTableColumnFlags_WidthStretch,
                          ShareOf(JournalColumn::kWords));
  ImGui::TableSetupColumn(core::Tr("Pièce"), ImGuiTableColumnFlags_WidthStretch,
                          ShareOf(JournalColumn::kItem));
  ImGui::TableSetupColumn(core::Tr("Set"), ImGuiTableColumnFlags_WidthStretch,
                          ShareOf(JournalColumn::kSet));
  ImGui::TableSetupColumn(core::Tr("Personnage"), ImGuiTableColumnFlags_WidthStretch,
                          ShareOf(JournalColumn::kWho));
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

void DrawArmoryJournalTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                          float bottom_room, ArmoryWindowAction& action) {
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
  DrawLines(state, journal, art, bottom_room + SkinSmallButtonHeight(art) + 2.0F * spacing);
  if (journal.more) {
    ImGui::BeginDisabled(!may_ask);
    if (SkinSmallButton(core::Tr("Plus anciennes"), art)) {
      action.verb = ArmoryVerb::kLogOlder;
    }
    ImGui::EndDisabled();
  }
}

}  // namespace ro::ui
