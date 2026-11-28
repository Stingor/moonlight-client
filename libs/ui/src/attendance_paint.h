#pragma once

// LES BRIQUES DE PEINTURE DE LA FENÊTRE DE PRÉSENCE : ses mesures, ses
// couleurs, et le pinceau qui pose tout en pixels d'interface depuis une
// origine.
//
// En-tête PRIVÉ de `libs/ui/src`, pour `attendance_window.cpp` seul.

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <string_view>

#include <imgui.h>

#include "ro/ui/skin_art.h"

#include "ui_scale.h"

namespace ro::ui::attendance {

// ── LES MESURES, en pixels d'interface avant mise à l'échelle ──────────────

inline constexpr float kWidth = 540.0F;
inline constexpr float kPad = 10.0F;
inline constexpr float kInner = kWidth - 2.0F * kPad;
inline constexpr float kGap = 8.0F;

inline constexpr float kHeaderHeight = 42.0F;
inline constexpr float kTrackHeight = 26.0F;
inline constexpr float kTrackBar = 8.0F;
inline constexpr float kTrackBarMilestone = 12.0F;
inline constexpr float kTrackGap = 2.0F;

inline constexpr float kHeroHeight = 92.0F;
inline constexpr float kHeroIcon = 40.0F;
inline constexpr float kHeroButtonWidth = 140.0F;
inline constexpr float kHeroButtonHeight = 34.0F;
inline constexpr float kStripHeight = 26.0F;
inline constexpr float kStripIcon = 22.0F;

// La grille : une semaine par rang, six jours puis le palier, deux fois plus
// large ; huit largeurs de case et sept écarts font la largeur intérieure.
inline constexpr int kDaysPerWeek = 7;
inline constexpr float kCellGap = 6.0F;
inline constexpr float kCellHeight = 68.0F;
inline constexpr float kCellSlots = 8.0F;
inline constexpr float kCellWidth = (kInner - (kCellSlots - 1.0F) * kCellGap) / kCellSlots;
inline constexpr float kMilestoneWidth = 2.0F * kCellWidth + kCellGap;
inline constexpr float kCellIcon = 30.0F;
inline constexpr float kCellIconTop = 22.0F;
inline constexpr float kCellIconGap = 12.0F;
inline constexpr float kFooterHeight = 22.0F;

inline constexpr float kRound = 6.0F;
inline constexpr float kRoundSmall = 4.0F;
inline constexpr float kAccent = 4.0F;
inline constexpr float kBorder = 1.0F;
inline constexpr float kBorderThick = 2.0F;
inline constexpr float kInset = 4.0F;
inline constexpr float kLineGap = 3.0F;
inline constexpr float kPillPadX = 4.0F;
inline constexpr float kPillPadY = 1.0F;
inline constexpr float kPipStep = 12.0F;
inline constexpr float kPipRadius = 4.0F;
inline constexpr float kMarkRadius = 7.0F;
inline constexpr float kStarRadius = 5.0F;
inline constexpr float kStarInner = 0.45F;
inline constexpr int kStarPoints = 5;
inline constexpr float kHelpRadius = 8.0F;
// Un libellé de bouton plus long passe à la petite taille.
inline constexpr std::size_t kLongLabel = 18;
// Ce qu'on retire d'un nom trop long à chaque essai, et ce qui le remplace.
inline constexpr std::size_t kTrimStep = 4;
inline constexpr std::string_view kEllipsis = "…";

// Les tailles de texte.
inline constexpr float kTextTitle = 17.0F;
inline constexpr float kTextHero = 15.0F;
inline constexpr float kTextBody = 13.0F;
inline constexpr float kTextSmall = 11.0F;
inline constexpr float kTextTiny = 10.0F;

// LE PULS : une période, et les bornes de l'alpha.
inline constexpr double kPulsePeriodS = 1.4;
inline constexpr float kPulseLow = 0.35F;
inline constexpr float kPulseHigh = 1.0F;
inline constexpr float kHalf = 0.5F;
inline constexpr float kFaint = 0.25F;
inline constexpr double kTwoPi = 6.283185307179586;
inline constexpr double kQuarterTurn = kTwoPi / 4.0;
inline constexpr float kAlphaScale = 255.0F;
inline constexpr ImU32 kAlphaMask = IM_COL32(0, 0, 0, 255);

// ── LES COULEURS ────────────────────────────────────────────────────────────
//
// 🔴 DEUX PALETTES, et c'est le papier de l'habillage qui choisit : des
// couleurs choisies pour un fond sombre faisaient un trou noir dans un skin
// clair ou sépia. Ce qui se lit sur une pastille sombre ou sur un bouton bleu
// (`pill_text`, `button_text`) reste blanc dans les deux.
struct Palette {
  ImU32 text = 0;
  ImU32 quiet = 0;
  ImU32 shadow = 0;
  ImU32 gold = 0;
  ImU32 gold_deep = 0;
  ImU32 cyan = 0;
  ImU32 green = 0;
  ImU32 blue = 0;
  ImU32 red = 0;
  ImU32 tick = 0;
  ImU32 card_top = 0;
  ImU32 card_bottom = 0;
  ImU32 cell = 0;
  ImU32 cell_milestone_top = 0;
  ImU32 cell_milestone_bottom = 0;
  ImU32 cell_border = 0;
  ImU32 claimed_veil = 0;
  ImU32 out_veil = 0;
  ImU32 pill = 0;
  ImU32 track_ahead = 0;
  ImU32 track_out = 0;
  ImU32 button = 0;
  ImU32 button_top = 0;
  ImU32 button_collect = 0;
  ImU32 button_collect_top = 0;
  ImU32 button_off = 0;
  ImU32 icon_plain = 0;
  ImU32 icon_dim = 0;
  ImU32 icon_gone = 0;
  ImU32 pill_text = 0;
  ImU32 pill_accent = 0;
  ImU32 button_text = 0;
  ImU32 points_text = 0;
};

inline constexpr Palette kDarkPalette{
    .text = IM_COL32(228, 230, 238, 255),
    .quiet = IM_COL32(150, 156, 174, 255),
    .shadow = IM_COL32(0, 0, 0, 200),
    .gold = IM_COL32(238, 196, 92, 255),
    .gold_deep = IM_COL32(120, 88, 30, 255),
    .cyan = IM_COL32(110, 205, 255, 255),
    .green = IM_COL32(104, 206, 128, 255),
    .blue = IM_COL32(120, 160, 255, 255),
    .red = IM_COL32(214, 96, 84, 255),
    .tick = IM_COL32(16, 24, 18, 255),
    .card_top = IM_COL32(44, 52, 82, 250),
    .card_bottom = IM_COL32(26, 30, 46, 250),
    .cell = IM_COL32(36, 40, 56, 240),
    .cell_milestone_top = IM_COL32(70, 56, 30, 245),
    .cell_milestone_bottom = IM_COL32(40, 34, 26, 245),
    .cell_border = IM_COL32(72, 78, 100, 255),
    .claimed_veil = IM_COL32(10, 14, 20, 150),
    .out_veil = IM_COL32(12, 12, 14, 170),
    .pill = IM_COL32(8, 10, 16, 215),
    .track_ahead = IM_COL32(70, 76, 98, 255),
    .track_out = IM_COL32(74, 42, 44, 255),
    .button = IM_COL32(52, 128, 196, 255),
    .button_top = IM_COL32(86, 170, 236, 255),
    .button_collect = IM_COL32(70, 92, 190, 255),
    .button_collect_top = IM_COL32(110, 134, 236, 255),
    .button_off = IM_COL32(58, 62, 78, 255),
    .icon_plain = IM_COL32(255, 255, 255, 255),
    .icon_dim = IM_COL32(255, 255, 255, 110),
    .icon_gone = IM_COL32(150, 150, 150, 70),
    .pill_text = IM_COL32(236, 238, 244, 255),
    .pill_accent = IM_COL32(110, 205, 255, 255),
    .button_text = IM_COL32(244, 246, 250, 255),
    .points_text = IM_COL32(244, 236, 214, 255),
};

// SUR UN PAPIER CLAIR : des cartes crème, une encre sombre, des teintes plus
// profondes pour qu'elles se lisent sur le blanc, et des voiles clairs.
inline constexpr Palette kLightPalette{
    .text = IM_COL32(40, 44, 58, 255),
    .quiet = IM_COL32(108, 110, 124, 255),
    .shadow = IM_COL32(255, 255, 255, 0),
    .gold = IM_COL32(168, 112, 16, 255),
    .gold_deep = IM_COL32(236, 200, 120, 255),
    .cyan = IM_COL32(18, 128, 190, 255),
    .green = IM_COL32(44, 150, 72, 255),
    .blue = IM_COL32(60, 98, 210, 255),
    .red = IM_COL32(186, 58, 48, 255),
    .tick = IM_COL32(255, 255, 255, 255),
    .card_top = IM_COL32(255, 252, 244, 250),
    .card_bottom = IM_COL32(238, 231, 216, 250),
    .cell = IM_COL32(250, 247, 240, 245),
    .cell_milestone_top = IM_COL32(252, 236, 188, 250),
    .cell_milestone_bottom = IM_COL32(238, 214, 158, 250),
    .cell_border = IM_COL32(196, 186, 166, 255),
    .claimed_veil = IM_COL32(255, 255, 255, 150),
    .out_veil = IM_COL32(226, 222, 216, 190),
    .pill = IM_COL32(54, 58, 74, 220),
    .track_ahead = IM_COL32(214, 206, 190, 255),
    .track_out = IM_COL32(230, 188, 182, 255),
    .button = IM_COL32(44, 116, 186, 255),
    .button_top = IM_COL32(78, 156, 226, 255),
    .button_collect = IM_COL32(66, 86, 182, 255),
    .button_collect_top = IM_COL32(100, 124, 226, 255),
    .button_off = IM_COL32(206, 200, 190, 255),
    .icon_plain = IM_COL32(255, 255, 255, 255),
    .icon_dim = IM_COL32(255, 255, 255, 120),
    .icon_gone = IM_COL32(160, 160, 160, 80),
    .pill_text = IM_COL32(244, 246, 250, 255),
    .pill_accent = IM_COL32(130, 214, 255, 255),
    .button_text = IM_COL32(250, 250, 252, 255),
    .points_text = IM_COL32(64, 44, 8, 255),
};

[[nodiscard]] inline const Palette& PaletteFor(ImU32 paper) {
  return PaperIsDark(paper) ? kDarkPalette : kLightPalette;
}

// ── LE PINCEAU ──────────────────────────────────────────────────────────────

[[nodiscard]] inline float Pulse() {
  const double phase = ImGui::GetTime() / kPulsePeriodS * kTwoPi;
  const float wave = (static_cast<float>(std::sin(phase)) + 1.0F) * kHalf;
  return kPulseLow + (kPulseHigh - kPulseLow) * wave;
}

[[nodiscard]] inline ImU32 WithAlpha(ImU32 color, float alpha) {
  const auto a = static_cast<ImU32>(std::clamp(alpha, 0.0F, 1.0F) * kAlphaScale);
  return (color & ~kAlphaMask) | (a << IM_COL32_A_SHIFT);
}

// Tout se pose en pixels d'interface depuis une origine ; l'échelle s'applique
// à chaque coordonnée.
class Painter {
 public:
  Painter(ImDrawList* into, ImVec2 origin, const Palette& colors)
      : into_(into), origin_(origin), scale_(Scale()), colors_(&colors) {}

  [[nodiscard]] ImVec2 At(float x, float y) const {
    return ImVec2(origin_.x + x * scale_, origin_.y + y * scale_);
  }
  [[nodiscard]] ImDrawList* into() const { return into_; }
  [[nodiscard]] float scale() const { return scale_; }
  [[nodiscard]] const Palette& colors() const { return *colors_; }

  void Fill(float x, float y, float w, float h, ImU32 color, float round = 0.0F) const {
    into_->AddRectFilled(At(x, y), At(x + w, y + h), color, round * scale_);
  }
  void Gradient(float x, float y, float w, float h, ImU32 top, ImU32 bottom) const {
    into_->AddRectFilledMultiColor(At(x, y), At(x + w, y + h), top, top, bottom, bottom);
  }
  void Frame(float x, float y, float w, float h, ImU32 color, float round, float thick) const {
    into_->AddRect(At(x, y), At(x + w, y + h), color, round * scale_, 0, thick * scale_);
  }
  [[nodiscard]] float TextWidth(std::string_view text, float size) const {
    const ImVec2 measured = ImGui::GetFont()->CalcTextSizeA(size * scale_, FLT_MAX, 0.0F,
                                                            text.data(), text.data() + text.size());
    return measured.x / scale_;
  }
  void Text(float x, float y, std::string_view text, float size, ImU32 color) const {
    into_->AddText(ImGui::GetFont(), size * scale_, At(x, y), color, text.data(),
                   text.data() + text.size());
  }
  // Une ombre d'un pixel : le texte se lit sur l'icône comme sur le fond.
  void TextShadow(float x, float y, std::string_view text, float size, ImU32 color) const {
    Text(x + 1.0F, y + 1.0F, text, size, colors_->shadow);
    Text(x, y, text, size, color);
  }
  void TextRight(float right, float y, std::string_view text, float size, ImU32 color) const {
    Text(right - TextWidth(text, size), y, text, size, color);
  }
  [[nodiscard]] float PillWidth(std::string_view text, float size) const {
    return TextWidth(text, size) + 2.0F * kPillPadX;
  }
  // Une pastille : le texte sur un fond arrondi. Rend sa largeur.
  float Pill(float x, float y, std::string_view text, float size, ImU32 background,
             ImU32 color) const {
    const float w = PillWidth(text, size);
    const float h = size + 2.0F * kPillPadY;
    Fill(x, y, w, h, background, h * kHalf);
    Text(x + kPillPadX, y + kPillPadY, text, size, color);
    return w;
  }
  void Icon(const SkinImage& icon, float x, float y, float side, ImU32 tint) const {
    if (!icon.usable()) {
      Frame(x, y, side, side, WithAlpha(colors_->quiet, kHalf), kRoundSmall, kBorder);
      return;
    }
    into_->AddImage(icon.id, At(x, y), At(x + side, y + side), ImVec2(0.0F, 0.0F),
                    ImVec2(1.0F, 1.0F), tint);
  }
  // Une coche dans un rond : un jour pris.
  void Check(float cx, float cy, ImU32 color) const {
    into_->AddCircleFilled(At(cx, cy), kMarkRadius * scale_, color);
    const std::array<ImVec2, 3> tick = {At(cx - 3.5F, cy), At(cx - 1.0F, cy + 2.5F),
                                        At(cx + 3.5F, cy - 2.5F)};
    into_->AddPolyline(tick.data(), static_cast<int>(tick.size()), colors_->tick, 0,
                       kBorderThick * scale_);
  }
  // Une étoile à cinq branches, en éventail depuis son centre : un palier.
  void Star(float cx, float cy, float radius, ImU32 color) const {
    std::array<ImVec2, 2 * kStarPoints> rim{};
    for (std::size_t i = 0; i < rim.size(); ++i) {
      const double angle =
          -kQuarterTurn + kTwoPi * static_cast<double>(i) / static_cast<double>(rim.size());
      const float r = (i % 2 == 0) ? radius : radius * kStarInner;
      rim[i] = At(cx + r * static_cast<float>(std::cos(angle)),
                  cy + r * static_cast<float>(std::sin(angle)));
    }
    for (std::size_t i = 0; i < rim.size(); ++i) {
      into_->AddTriangleFilled(At(cx, cy), rim[i], rim[(i + 1) % rim.size()], color);
    }
  }
  struct Hit {
    bool clicked = false;
    bool right_clicked = false;
    bool hovered = false;
  };
  // Une zone qui se clique ; rend ce que la souris y a fait.
  [[nodiscard]] Hit Zone(const char* id, float x, float y, float w, float h) const {
    ImGui::SetCursorScreenPos(At(x, y));
    Hit hit;
    hit.clicked = ImGui::InvisibleButton(id, ImVec2(w * scale_, h * scale_));
    hit.hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    hit.right_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
    return hit;
  }

 private:
  ImDrawList* into_;
  ImVec2 origin_;
  float scale_;
  const Palette* colors_;
};

}  // namespace ro::ui::attendance
