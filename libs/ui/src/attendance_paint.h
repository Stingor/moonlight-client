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
inline constexpr float kHelpWrapEm = 26.0F;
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

inline constexpr ImU32 kText = IM_COL32(228, 230, 238, 255);
inline constexpr ImU32 kQuiet = IM_COL32(150, 156, 174, 255);
inline constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 200);
inline constexpr ImU32 kGold = IM_COL32(238, 196, 92, 255);
inline constexpr ImU32 kGoldDeep = IM_COL32(120, 88, 30, 255);
inline constexpr ImU32 kCyan = IM_COL32(110, 205, 255, 255);
inline constexpr ImU32 kGreen = IM_COL32(104, 206, 128, 255);
inline constexpr ImU32 kBlue = IM_COL32(120, 160, 255, 255);
inline constexpr ImU32 kRed = IM_COL32(214, 96, 84, 255);
inline constexpr ImU32 kTick = IM_COL32(16, 24, 18, 255);

inline constexpr ImU32 kCardTop = IM_COL32(44, 52, 82, 250);
inline constexpr ImU32 kCardBottom = IM_COL32(26, 30, 46, 250);
inline constexpr ImU32 kCell = IM_COL32(36, 40, 56, 240);
inline constexpr ImU32 kCellMilestoneTop = IM_COL32(70, 56, 30, 245);
inline constexpr ImU32 kCellMilestoneBottom = IM_COL32(40, 34, 26, 245);
inline constexpr ImU32 kCellBorder = IM_COL32(72, 78, 100, 255);
inline constexpr ImU32 kClaimedVeil = IM_COL32(10, 14, 20, 150);
inline constexpr ImU32 kOutVeil = IM_COL32(12, 12, 14, 170);
inline constexpr ImU32 kPill = IM_COL32(8, 10, 16, 215);
inline constexpr ImU32 kTrackAhead = IM_COL32(70, 76, 98, 255);
inline constexpr ImU32 kTrackOut = IM_COL32(74, 42, 44, 255);
inline constexpr ImU32 kButton = IM_COL32(52, 128, 196, 255);
inline constexpr ImU32 kButtonTop = IM_COL32(86, 170, 236, 255);
inline constexpr ImU32 kButtonCollect = IM_COL32(70, 92, 190, 255);
inline constexpr ImU32 kButtonCollectTop = IM_COL32(110, 134, 236, 255);
inline constexpr ImU32 kButtonOff = IM_COL32(58, 62, 78, 255);
inline constexpr ImU32 kIconPlain = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 kIconDim = IM_COL32(255, 255, 255, 110);
inline constexpr ImU32 kIconGone = IM_COL32(150, 150, 150, 70);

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
  Painter(ImDrawList* into, ImVec2 origin) : into_(into), origin_(origin), scale_(Scale()) {}

  [[nodiscard]] ImVec2 At(float x, float y) const {
    return ImVec2(origin_.x + x * scale_, origin_.y + y * scale_);
  }
  [[nodiscard]] ImDrawList* into() const { return into_; }
  [[nodiscard]] float scale() const { return scale_; }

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
    Text(x + 1.0F, y + 1.0F, text, size, kShadow);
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
      Frame(x, y, side, side, WithAlpha(kQuiet, kHalf), kRoundSmall, kBorder);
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
    into_->AddPolyline(tick.data(), static_cast<int>(tick.size()), kTick, 0, kBorderThick * scale_);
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
};

}  // namespace ro::ui::attendance
