#include "ro/ui/server_event_badges.h"

#include <algorithm>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/ui/minimap_window.h"
#include "ro/ui/skin_widgets.h"

#include "ui_text.h"

namespace ro::ui {
namespace {

// L'écart sous la minimap, et au bord de l'écran quand elle est fermée, en
// pixels.
constexpr float kGapPixels = 4.0F;
constexpr float kScreenMarginPixels = 8.0F;
// Le remplissage d'une pastille, en hauteurs de police.
constexpr float kPadEms = 0.5F;
constexpr float kPadVerticalEms = 0.2F;
// Le rayon de la marque de couleur, en hauteurs de police.
constexpr float kMarkRadiusEms = 0.25F;
// L'écart entre deux pastilles, en hauteurs de police.
constexpr float kRowGapEms = 0.25F;
constexpr float kHalf = 0.5F;
// Ce qui sépare le titre du détail.
constexpr std::string_view kDetailSeparator = " — ";

[[nodiscard]] float BadgeWidth(const ServerEventBadgeView& badge, float font) {
  float width = font * kPadEms * 3.0F + font * kMarkRadiusEms * 2.0F + TextWidth(badge.title);
  if (!badge.detail.empty()) {
    width += TextWidth(kDetailSeparator) + TextWidth(badge.detail);
  }
  if (!badge.countdown.empty()) {
    width += font * kPadEms * 2.0F + TextWidth(badge.countdown);
  }
  return width;
}

// La place que les pastilles prennent : sous la minimap, alignées sur son bord
// droit ; dans le coin haut droit sans elle.
[[nodiscard]] ImVec2 Anchor() {
  const std::string minimap_name = std::string("###") + kMinimapWindowId;
  const ImGuiWindow* const minimap = ImGui::FindWindowByName(minimap_name.c_str());
  if (minimap != nullptr && minimap->WasActive && !minimap->Hidden) {
    return ImVec2(minimap->Pos.x + minimap->Size.x, minimap->Pos.y + minimap->Size.y + kGapPixels);
  }
  return ImVec2(ImGui::GetIO().DisplaySize.x - kScreenMarginPixels, kScreenMarginPixels);
}

void DrawBadge(const ServerEventBadgeView& badge, const SkinLook& look, float row_width) {
  const float font = ImGui::GetFontSize();
  const float pad = font * kPadEms;
  const float height = font + 2.0F * font * kPadVerticalEms;
  const float width = BadgeWidth(badge, font);
  // ⚠ ALIGNÉES À DROITE, comme le bord de la minimap qu'elles suivent.
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + row_width - width);
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  static_cast<void>(ImGui::InvisibleButton("##badge", ImVec2(width, height)));
  const bool hovered = ImGui::IsItemHovered();
  const ImVec2 bottom_right(top_left.x + width, top_left.y + height);

  // 🔴 TOUTES LES COULEURS VIENNENT DE L'HABILLAGE, sous son opacité : le corps
  // et le texte des fenêtres du joueur, et le rôle de chaque marque.
  ImDrawList* const into = ImGui::GetWindowDrawList();
  const float rounding = height * kHalf;
  into->AddRectFilled(top_left, bottom_right, ImGui::GetColorU32(look.body), rounding);
  into->AddRect(top_left, bottom_right, ImGui::GetColorU32(hovered ? look.text : look.border),
                rounding);
  const float middle_y = top_left.y + height * kHalf;
  const float radius = font * kMarkRadiusEms;
  float x = top_left.x + pad;
  into->AddCircleFilled(ImVec2(x + radius, middle_y), radius,
                        ImGui::GetColorU32(look.Tone(badge.tone)));
  x += radius * 2.0F + pad;
  const float text_y = middle_y - font * kHalf;
  const auto put = [&](std::string_view text, ImU32 color) {
    into->AddText(ImVec2(x, text_y), ImGui::GetColorU32(color), text.data(),
                  text.data() + text.size());
    x += TextWidth(text);
  };
  put(badge.title, look.text);
  if (!badge.detail.empty()) {
    put(kDetailSeparator, look.faint_text);
    put(badge.detail, look.faint_text);
  }
  if (!badge.countdown.empty()) {
    x += pad * 2.0F;
    put(badge.countdown, look.text);
  }
  if (hovered && !badge.tooltip.empty()) {
    const std::string tooltip(badge.tooltip);
    SkinTooltip(tooltip.c_str());
  }
}

}  // namespace

void DrawServerEventBadges(std::span<const ServerEventBadgeView> badges, const SkinArt& skin) {
  if (badges.empty()) {
    return;
  }
  const SkinLook& look = skin.look();
  ImGui::SetNextWindowPos(Anchor(), ImGuiCond_Always, ImVec2(1.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, ImGui::GetFontSize() * kRowGapEms));
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * look.opacity);
  constexpr ImGuiWindowFlags kFlags =
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
      ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (ImGui::Begin(kServerEventBadgesId, nullptr, kFlags)) {
    const float font = ImGui::GetFontSize();
    float row_width = 0.0F;
    for (const ServerEventBadgeView& badge : badges) {
      row_width = std::max(row_width, BadgeWidth(badge, font));
    }
    for (std::size_t rank = 0; rank < badges.size(); ++rank) {
      ImGui::PushID(static_cast<int>(rank));
      DrawBadge(badges[rank], look, row_width);
      ImGui::PopID();
    }
  }
  ImGui::End();
  ImGui::PopStyleVar(3);
}

}  // namespace ro::ui
