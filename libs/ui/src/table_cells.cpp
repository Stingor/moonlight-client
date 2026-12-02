// Les cellules de table. Voir l'en-tête.

#include "table_cells.h"

#include <algorithm>
#include <utility>

#include "ro/core/printed.h"
#include "ro/ui/skin_tooltip.h"

#include "ui_text.h"

namespace ro::ui {

namespace {

constexpr double kThousandthsPerPercent = 1000.0;

}  // namespace

MapLinkGesture MapLinkCell(std::string_view label) {
  // Sans l'opacité de la fenêtre : `CellText` la pose en couleur de texte, et
  // ImGui l'applique en écrivant.
  CellText(label, ImGui::ColorConvertFloat4ToU32(ImGui::GetStyleColorVec4(ImGuiCol_TextLink)));
  const bool hovered = ImGui::IsItemHovered();
  DecorateLink(hovered);
  // Un lien se suit au relâchement, comme tout lien du client.
  return MapLinkGesture{.hovered = hovered,
                        .released = hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left),
                        .menu = hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)};
}

void MapLinkCell(const std::string& map_name, const std::string& label, MapLinkMenu& menu,
                 MapLinkAsk& asked) {
  const MapLinkGesture place = MapLinkCell(label);
  if (place.hovered) {
    asked.hovered_map = map_name;
  }
  if (place.released) {
    (ImGui::GetIO().KeyShift ? asked.link_map : asked.guide_map) = map_name;
  }
  if (place.menu) {
    menu = MapLinkMenu{.armed = true, .map = map_name, .label = label};
  }
}

void DrawMapLinkMenu(const char* popup_id, MapLinkMenu& menu, bool staff_warp, MapLinkAsk& asked) {
  if (std::exchange(menu.armed, false)) {
    ImGui::OpenPopup(popup_id);
  }
  const ChatLinkAsk chosen = DrawChatLinkMenu(popup_id, ChatLinkKind::kPlace, 0, 0, menu.label, {},
                                              nullptr, nullptr, {}, nullptr, staff_warp);
  if (chosen.gesture == ChatLinkGesture::kDescribe) {
    asked.guide_map = menu.map;
  } else if (chosen.gesture != ChatLinkGesture::kNothing) {
    asked.menu_gesture = chosen.gesture;
    asked.menu_map = menu.map;
  }
}

std::string MapDropRateText(std::uint32_t rate_thousandths) {
  return core::Printed("%.3f%%", static_cast<double>(rate_thousandths) / kThousandthsPerPercent);
}

float WidestText(std::initializer_list<std::string_view> texts) {
  float widest = 0.0F;
  for (const std::string_view text : texts) {
    widest = std::max(widest, TextWidth(text));
  }
  return widest;
}

float SortedHeaderWidth(std::string_view label) {
  // La flèche d'ImGui tient dans une hauteur de police, marge comprise.
  return TextWidth(label) + ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.x;
}

float AmountColumnWidth(std::string_view header) {
  return std::max(TextWidth(header), TextWidth(kWidestStackAmount));
}

float SortedAmountColumnWidth(std::string_view header) {
  return SortedAmountColumnWidth(header, kWidestStackAmount);
}

float SortedAmountColumnWidth(std::string_view header, std::string_view widest) {
  return std::max(SortedHeaderWidth(header), TextWidth(widest));
}

bool OverflowsCell(std::string_view text) {
  return TextWidth(text) > ImGui::GetContentRegionAvail().x;
}

void TooltipWhole(std::string_view text) {
  SkinTooltipFormat("%.*s", static_cast<int>(text.size()), text.data());
}

void CellText(std::string_view text, ImU32 color) {
  const bool overflows = OverflowsCell(text);
  if (color != 0) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
  }
  Unformatted(text);
  if (color != 0) {
    ImGui::PopStyleColor();
  }
  if (overflows && ImGui::IsItemHovered()) {
    TooltipWhole(text);
  }
}

}  // namespace ro::ui
