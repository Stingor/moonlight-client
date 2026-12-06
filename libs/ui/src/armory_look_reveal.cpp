// LE PANNEAU DE RÉVÉLATION de l'armurerie : les looks qu'un geste du joueur
// vient d'ouvrir, leur vignette passant de la silhouette à la couleur. Voir
// `ArmoryRevealView`.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/i18n.h"

#include "armory_parts.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// LA VIGNETTE, en pixels d'art : celle de la grille des looks.
constexpr float kVignetteScale = 0.75F;
constexpr float kPaddingPixels = 8.0F;
constexpr float kGapPixels = 6.0F;
// Le panneau ne descend pas sous cette largeur : la phrase doit y tenir en
// quelques lignes.
constexpr float kLeastWidthPixels = 260.0F;
// Sa distance au bord de la fenêtre.
constexpr float kMarginPixels = 6.0F;
constexpr float kRoundingPixels = 5.0F;
constexpr ImU32 kEdgeColor = IM_COL32(214, 170, 60, 255);
constexpr float kEdgeThicknessPixels = 2.0F;

[[nodiscard]] ImVec2 VignetteSize() {
  return ImVec2(Px(kArmoryMannequinWidthPixels * kVignetteScale),
                Px(kArmoryMannequinHeightPixels * kVignetteScale));
}

// « Look 37 / 2820 ».
[[nodiscard]] std::array<char, 64> RankText(int rank, int total) {
  std::array<char, 64> text = {};
  std::snprintf(text.data(), text.size(), core::Tr("Look %d / %d"), rank, total);
  return text;
}

}  // namespace

void DrawArmoryLookReveal(const ArmoryRevealView& reveal, float footer_height,
                          ArmoryWindowAction& action) {
  if (reveal.looks.empty()) {
    return;
  }
  const ImVec2 vignette = VignetteSize();
  const float padding = Px(kPaddingPixels);
  const float gap = Px(kGapPixels);
  const float line = ImGui::GetTextLineHeightWithSpacing();
  const auto count = static_cast<float>(reveal.looks.size());
  const float row_width = count * vignette.x + (count - 1.0F) * gap;
  const float inner_width = std::max(row_width, Px(kLeastWidthPixels));
  const float notice_height =
      ImGui::CalcTextSize(reveal.notice.data(), reveal.notice.data() + reveal.notice.size(), false,
                          inner_width)
          .y;
  const float more_height = reveal.more > 0 ? line : 0.0F;
  const ImVec2 size(inner_width + 2.0F * padding,
                    padding + vignette.y + 2.0F * line + more_height + notice_height + padding);

  // EN BAS À DROITE, au-dessus du pied : par-dessus l'onglet, quel qu'il soit.
  const ImGuiWindow* const window = ImGui::GetCurrentWindow();
  const float margin = Px(kMarginPixels);
  const ImVec2 at(window->InnerRect.Max.x - size.x - margin,
                  window->InnerRect.Max.y - footer_height - size.y - margin);
  ImGui::SetCursorScreenPos(at);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
  const bool shown =
      ImGui::BeginChild("##revelation", size, ImGuiChildFlags_None,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleColor();
  if (shown) {
    ImDrawList* const into = ImGui::GetWindowDrawList();
    const ImVec2 far(at.x + size.x, at.y + size.y);
    // Le trait se pose tout entier dans le panneau : son milieu est à une
    // demi-épaisseur du bord.
    const float edge = Px(kEdgeThicknessPixels);
    into->AddRect(ImVec2(at.x + edge * 0.5F, at.y + edge * 0.5F),
                  ImVec2(far.x - edge * 0.5F, far.y - edge * 0.5F), kEdgeColor, Px(kRoundingPixels),
                  0, edge);
    const float left = at.x + padding + (inner_width - row_width) * 0.5F;
    const float top = at.y + padding;
    const ImU32 text = ImGui::GetColorU32(ImGuiCol_Text);
    const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    for (std::size_t rank = 0; rank < reveal.looks.size(); ++rank) {
      const ArmoryLookRevealView& shown_look = reveal.looks[rank];
      const float x = left + static_cast<float>(rank) * (vignette.x + gap);
      DrawArmoryLookVignette(into, shown_look.look, ImVec2(x, top), vignette,
                             ArmoryLookFadeTint(shown_look.colour));
      const float name_y = top + vignette.y + ImGui::GetStyle().ItemSpacing.y;
      DrawArmoryClippedText(into, ImVec2(x, name_y), vignette.x, text, shown_look.look.name);
      const std::array<char, 64> rank_text = RankText(shown_look.rank, reveal.total);
      DrawArmoryClippedText(into, ImVec2(x, name_y + line), vignette.x, faint, rank_text.data());
    }
    float below = top + vignette.y + 2.0F * line;
    if (reveal.more > 0) {
      std::array<char, 64> more = {};
      if (reveal.more == 1) {
        std::snprintf(more.data(), more.size(), "%s", core::Tr("+1 look"));
      } else {
        std::snprintf(more.data(), more.size(), core::Tr("+%d looks"), reveal.more);
      }
      into->AddText(ImVec2(at.x + padding, below), faint, more.data());
      below += line;
    }
    into->AddText(nullptr, 0.0F, ImVec2(at.x + padding, below), text, reveal.notice.data(),
                  reveal.notice.data() + reveal.notice.size(), inner_width);
    // UN CLIC N'IMPORTE OÙ SUR LUI le ferme ; il ne retient rien d'autre.
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      action.reveal_closed = true;
    }
  }
  ImGui::EndChild();
}

}  // namespace ro::ui
