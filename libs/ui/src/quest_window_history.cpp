// L'historique du journal des quêtes : une ligne par quête sortie du journal,
// comment et quand elle en est sortie, et le lien vers l'étape qui l'a
// remplacée. Voir `quest_window_parts.h`.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/chat_link_offer.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "quest_window_parts.h"
#include "ui_scale.h"

namespace ro::ui::quest_window {
namespace {

constexpr float kHistoryRowHeight = 40.0F;
constexpr float kHistoryIconTop = 5.0F;
constexpr float kHistoryTitleTop = 5.0F;
constexpr float kHistoryDateTop = 22.0F;
// L'écart entre la date et le lien vers l'étape suivante.
constexpr float kHistoryLinkGap = 8.0F;

// Assez pour « Sortie le 2026/10/06 16:40 » dans toute langue.
constexpr std::size_t kLineBytes = 160;

// « Achevée le 2026/10/06 16:40 », ou « Sortie le … » quand on ne sait pas
// comment ; la seule fin si la date manque.
[[nodiscard]] std::string LeftText(const QuestHistoryView& entry) {
  std::array<char, kLineBytes> line{};
  if (entry.left_at.empty()) {
    return std::string(entry.ending);
  }
  if (entry.ending.empty()) {
    std::snprintf(line.data(), line.size(), core::Tr("Sortie le %s"), Owned(entry.left_at).c_str());
  } else {
    std::snprintf(line.data(), line.size(), core::Tr("%s le %s"), Owned(entry.ending).c_str(),
                  Owned(entry.left_at).c_str());
  }
  return line.data();
}

void DrawHistoryRow(QuestWindowState& state, const QuestHistoryView& entry, const QuestArt& art,
                    const SkinArt& skin, QuestWindowAction& action) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const Painter paint(ImGui::GetWindowDrawList(), corner, Scale());
  const float width = ArtWidth();
  const bool selected = state.selected == entry.quest_id;
  PaintRowBack(paint, art, width, kHistoryRowHeight, selected,
               Pointed(paint, 0.0F, 0.0F, width, kHistoryRowHeight));
  ImGui::PushID(static_cast<int>(entry.quest_id));
  const char* const forget = core::Tr("Oublier");
  const float button_width = SkinSmallButtonWidth(forget, skin) / Scale();
  const float button_left = width - kRowRightPad - button_width;
  const float button_top =
      std::trunc((kHistoryRowHeight - SkinSmallButtonHeight(skin) / Scale()) * 0.5F);
  ImGui::SetCursorScreenPos(paint.At(button_left, button_top));
  if (SkinSmallButton(forget, skin)) {
    action.forget = entry.quest_id;
  }
  SkinTooltip(core::Tr("Retirer cette quête de l'historique"));
  // LA LIGNE DU BAS : comment et quand la quête est sortie, puis le lien vers
  // l'étape qui l'a remplacée, dans la place qui reste.
  const float text_room = button_left - kRowColumnGap - kRowTextLeft;
  const std::string left_text =
      quest_paint::FitToWidth(paint, LeftText(entry), kRowTextSize, false, text_room);
  const float left_width = left_text.empty() ? 0.0F : paint.TextWidth(left_text, kRowTextSize);
  const float link_left = kRowTextLeft + left_width + (left_text.empty() ? 0.0F : kHistoryLinkGap);
  const float link_room = kRowTextLeft + text_room - link_left;
  std::string link_text;
  if (entry.next_quest_id != 0 && link_room > 0.0F) {
    std::array<char, kLineBytes> next{};
    std::snprintf(next.data(), next.size(), core::Tr("Suite : %s"),
                  Owned(entry.next_title).c_str());
    link_text = quest_paint::FitToWidth(paint, next.data(), kRowTextSize, false, link_room);
  }
  // ⚠ LE LIEN AVANT LA LIGNE : de deux boutons qui se recouvrent, le premier
  // soumis prend le clic, comme « Oublier ».
  bool link_hovered = false;
  if (!link_text.empty()) {
    ImGui::SetCursorScreenPos(paint.At(link_left, kHistoryDateTop));
    if (ImGui::InvisibleButton("##suite", ImVec2(Px(paint.TextWidth(link_text, kRowTextSize)),
                                                 Px(paint.TextHeight(kRowTextSize))))) {
      action.open_quest = entry.next_quest_id;
    }
    link_hovered = ImGui::IsItemHovered();
    if (link_hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
  }
  ImGui::SetCursorScreenPos(corner);
  if (ImGui::InvisibleButton("##ligne", ImVec2(Px(width), Px(kHistoryRowHeight)))) {
    state.selected = entry.quest_id;
    action.selected = entry.quest_id;
  }
  if (OfferChatLink(true)) {
    action.share = QuestShareAsk{.quest_id = entry.quest_id};
  }
  if (RowMenuAsked()) {
    state.row_menu = QuestRowMenu{.armed = true,
                                  .target = QuestShareAsk{.quest_id = entry.quest_id},
                                  .label = Owned(entry.title)};
  }
  if (state.scroll_to_selected && selected) {
    ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleCenterY);
  }
  ImGui::PopID();
  PaintFitted(paint, entry.icon, kRowIconLeft, kHistoryIconTop, kIconWidth, kIconHeight);
  paint.Text(kRowTextLeft, kHistoryTitleTop,
             quest_paint::FitToWidth(paint, entry.title, kRowTitleSize, true, text_room),
             kRowTitleSize, PaperInk(kRowTitleText), true);
  if (!left_text.empty()) {
    paint.Text(kRowTextLeft, kHistoryDateTop, left_text, kRowTextSize, FaintInk());
  }
  if (!link_text.empty()) {
    const ImU32 link_ink = PaperInk(kRowTitleText);
    paint.Text(link_left, kHistoryDateTop, link_text, kRowTextSize, link_ink);
    if (link_hovered) {
      const float underline_top = kHistoryDateTop + paint.TextHeight(kRowTextSize);
      paint.into()->AddLine(
          paint.At(link_left, underline_top),
          paint.At(link_left + paint.TextWidth(link_text, kRowTextSize), underline_top), link_ink,
          kRulePixels * paint.scale());
    }
  }
}

}  // namespace

void DrawHistoryRows(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                     const SkinArt& skin, QuestWindowAction& action) {
  if (view.history.empty()) {
    DrawEmptyText(EmptyListText(state, view));
    return;
  }
  for (const QuestHistoryView& entry : view.history) {
    DrawHistoryRow(state, entry, art, skin, action);
  }
}

}  // namespace ro::ui::quest_window
