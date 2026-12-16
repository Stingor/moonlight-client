#include "ro/ui/survivors_hud.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <utility>
#include <vector>

#include <imgui_internal.h>

#include "ro/core/i18n.h"
#include "ro/ui/entity_bars.h"
#include "ro/ui/skin_tooltip.h"

#include "survivors_text.h"

namespace ro::ui {
namespace {

constexpr std::uint64_t kMsPerSecond = 1000;
constexpr std::uint64_t kSecondsPerMinute = 60;

// La barre d'expérience, collée en haut de l'écran.
constexpr float kExpBarHeight = 10.0F;
constexpr ImU32 kExpBarBack = IM_COL32(20, 24, 40, 200);
constexpr ImU32 kExpBarFill = IM_COL32(90, 150, 255, 255);
// La marge de tout ce qui se pose sous la barre.
constexpr float kMargin = 8.0F;
// Les cases de skills et de cartes.
constexpr float kSlotSize = 32.0F;
constexpr float kSlotGap = 4.0F;
constexpr ImU32 kSlotBack = IM_COL32(0, 0, 0, 140);
constexpr ImU32 kSlotEdge = IM_COL32(255, 255, 255, 90);
// Le cerne d'une posture qui dure.
constexpr ImU32 kSlotActiveEdge = IM_COL32(255, 210, 90, 255);
constexpr float kSlotActiveEdgeThickness = 2.0F;
// Les icônes des charges et des vies, sous les compteurs.
constexpr float kChargeIconSide = 20.0F;
// Le texte sur la scène : blanc à l'ombre noire décalée d'un pixel.
constexpr ImU32 kTextColor = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kShadowColor = IM_COL32(0, 0, 0, 220);
constexpr float kShadowOffset = 1.0F;
// L'or vif des annonces : la Nuit se lit d'un coup d'œil.
constexpr ImU32 kNightClockColor = IM_COL32(255, 215, 90, 255);
constexpr ImU32 kFaintColor = IM_COL32(200, 200, 210, 220);
// La barre du boss : une part de la largeur de l'écran, centrée.
constexpr float kBossBarWidthShare = 0.4F;
constexpr float kBossBarHeight = 10.0F;
constexpr ImU32 kBossBarBack = IM_COL32(40, 10, 10, 210);
constexpr ImU32 kBossBarFill = IM_COL32(220, 40, 40, 255);
// Les flèches de bord : un triangle, rentré du bord pour rester lisible.
constexpr float kArrowInset = 28.0F;
constexpr float kArrowLength = 18.0F;
constexpr float kArrowHalfWidth = 9.0F;
constexpr ImU32 kBossArrow = IM_COL32(230, 50, 50, 255);
constexpr ImU32 kChestArrow = IM_COL32(90, 170, 255, 255);
constexpr ImU32 kMeetingArrow = IM_COL32(120, 230, 120, 255);
constexpr ImU32 kTreasureArrow = IM_COL32(255, 200, 40, 255);
constexpr float kArrowIconSide = 24.0F;
constexpr float kArrowIconGap = 4.0F;
// Hors d'une fenêtre, la pointe s'en tient à cette distance : l'icône se peint
// derrière elle, plus loin encore de la fenêtre.
constexpr float kArrowClearance = kArrowHalfWidth + kArrowIconGap;
// Une fenêtre qui couvre au moins cette part de l'écran est un fond, pas un
// panneau.
constexpr float kBackdropShare = 0.9F;
constexpr std::size_t kNumberTextSize = 48;
// La vignette de la carte ramassée : sa hauteur à l'écran, la largeur suivant
// l'illustration, et la part de sa vie qu'elle met à entrer, puis à sortir.
constexpr float kCardVignetteHeight = 150.0F;
constexpr float kCardSlideShare = 0.1F;
// La légende au-dessus de la vignette, en or clair.
constexpr float kCardCaptionGap = 4.0F;
constexpr ImU32 kCardCaptionColor = IM_COL32(255, 230, 150, 255);

constexpr float kTeamNoticeHeightShare = 0.18F;
constexpr ImU32 kTeamNoticeColor = IM_COL32(255, 210, 90, 255);
// L'annonce d'un boss de passage, en or, sous celle de l'équipe.
constexpr float kTreasureNoticeHeightShare = 0.23F;
constexpr ImU32 kTreasureNoticeColor = IM_COL32(255, 200, 40, 255);

void ShadowedText(ImDrawList& draw, ImVec2 at, ImU32 color, const char* text) {
  draw.AddText(ImVec2(at.x + kShadowOffset, at.y + kShadowOffset), kShadowColor, text);
  draw.AddText(at, color, text);
}

void DrawBar(ImDrawList& draw, ImVec2 top_left, ImVec2 bottom_right, float fill, ImU32 back,
             ImU32 ink) {
  draw.AddRectFilled(top_left, bottom_right, back);
  const float shown = std::clamp(fill, 0.0F, 1.0F);
  if (shown > 0.0F) {
    const float right = top_left.x + (bottom_right.x - top_left.x) * shown;
    draw.AddRectFilled(top_left, ImVec2(right, bottom_right.y), ink);
  }
}

// L'infobulle d'une case : son nom et son niveau, puis ce qu'elle fait.
void DrawSlotTooltip(const SurvivorsHudSlot& slot) {
  SkinTooltipFormat(core::Tr("%s, niveau %d\n%s"), slot.name, slot.level,
                    slot.description[0] != '\0' ? SurvivorsText(slot.description) : "");
}

// Une rangée de cases depuis `corner` ; rend l'abscisse qui suit la dernière.
float DrawSlots(ImDrawList& draw, ImVec2 corner, std::span<const SurvivorsHudSlot> slots) {
  float left = corner.x;
  std::array<char, kNumberTextSize> level = {};
  for (const SurvivorsHudSlot& slot : slots) {
    const ImVec2 top_left(left, corner.y);
    const ImVec2 bottom_right(left + kSlotSize, corner.y + kSlotSize);
    draw.AddRectFilled(top_left, bottom_right, kSlotBack);
    if (slot.icon != 0) {
      draw.AddImage(slot.icon, top_left, bottom_right);
    }
    if (slot.active) {
      draw.AddRect(top_left, bottom_right, kSlotActiveEdge, 0.0F, ImDrawFlags_None,
                   kSlotActiveEdgeThickness);
    } else {
      draw.AddRect(top_left, bottom_right, kSlotEdge);
    }
    std::snprintf(level.data(), level.size(), "%d", slot.level);
    const ImVec2 size = ImGui::CalcTextSize(level.data());
    ShadowedText(draw, ImVec2(bottom_right.x - size.x - 1.0F, bottom_right.y - size.y), kTextColor,
                 level.data());
    left += kSlotSize + kSlotGap;
  }
  return left;
}

// Une rangée d'icônes comptées, alignée à droite sur `right`.
void DrawCountedIcon(ImDrawList& draw, float right, float top, ImTextureID icon, int count) {
  std::array<char, kNumberTextSize> text = {};
  std::snprintf(text.data(), text.size(), "%d", count);
  const ImVec2 size = ImGui::CalcTextSize(text.data());
  const float icon_left = right - size.x - kSlotGap - kChargeIconSide;
  const ImVec2 top_left(icon_left, top);
  const ImVec2 bottom_right(icon_left + kChargeIconSide, top + kChargeIconSide);
  draw.AddRectFilled(top_left, bottom_right, kSlotBack);
  if (icon != 0) draw.AddImage(icon, top_left, bottom_right);
  ShadowedText(draw, ImVec2(right - size.x, top + (kChargeIconSide - size.y) * 0.5F), kTextColor,
               text.data());
}

// Sous les compteurs : une ligne par charge, puis les vies ; rend l'ordonnée
// sous la dernière ligne.
float DrawChargesAndLives(ImDrawList& draw, const SurvivorsHudView& view, float right, float top) {
  for (const SurvivorsHudCharge& charge : view.charges) {
    DrawCountedIcon(draw, right, top, charge.icon, charge.count);
    top += kChargeIconSide + kSlotGap;
  }
  if (view.lives > 0) {
    DrawCountedIcon(draw, right, top, view.life_icon, view.lives);
    top += kChargeIconSide + kSlotGap;
  }
  return top;
}

// Le temps tenu dans la Nuit, sous le minuteur ; rend la hauteur prise.
float DrawNightClock(ImDrawList& draw, const SurvivorsHudView& view, float middle_x, float top) {
  if (!view.night_ms.has_value()) return 0.0F;
  std::array<char, kNumberTextSize> line = {};
  std::snprintf(line.data(), line.size(), core::Tr("Nuit %s"),
                SurvivorsClockText(*view.night_ms).data());
  const ImVec2 size = ImGui::CalcTextSize(line.data());
  ShadowedText(draw, ImVec2(middle_x - size.x * 0.5F, top), kNightClockColor, line.data());
  return size.y;
}

// La marque discrète de la partie sous le minuteur ; rend la hauteur prise.
float DrawRunMark(ImDrawList& draw, const SurvivorsHudView& view, float middle_x, float top) {
  std::array<char, kNumberTextSize> mark = {};
  if (view.ranked) {
    std::snprintf(mark.data(), mark.size(), "%s", core::Tr("Classée"));
  } else if (view.challenge) {
    std::snprintf(mark.data(), mark.size(), "%s", core::Tr("Défi"));
  } else if (view.cursed_water > 0) {
    std::snprintf(mark.data(), mark.size(), core::Tr("Cursed Water %d"), view.cursed_water);
  } else {
    return 0.0F;
  }
  const ImVec2 size = ImGui::CalcTextSize(mark.data());
  ShadowedText(draw, ImVec2(middle_x - size.x * 0.5F, top), kFaintColor, mark.data());
  return size.y;
}

// Le coin droit : tués, Zeny, messages privés, une ligne chacun, alignés à
// droite ; rend l'ordonnée sous la dernière ligne.
float DrawCounters(ImDrawList& draw, const SurvivorsHudView& view, float right, float top) {
  std::array<char, kNumberTextSize> line = {};
  const float line_height = ImGui::GetTextLineHeight();
  const auto put = [&](ImU32 color) {
    const ImVec2 size = ImGui::CalcTextSize(line.data());
    ShadowedText(draw, ImVec2(right - size.x, top), color, line.data());
    top += line_height;
  };
  std::snprintf(line.data(), line.size(), core::Tr("Tués : %u"), view.kills);
  put(kTextColor);
  std::snprintf(line.data(), line.size(), core::Tr("Zeny : %u"), view.zeny);
  put(kTextColor);
  if (view.unread_whispers > 0) {
    std::snprintf(line.data(), line.size(), core::Tr("Messages privés : %d"), view.unread_whispers);
    put(kFaintColor);
  }
  return top;
}

void DrawArrow(ImDrawList& draw, const EdgeArrowPlace& place, ImU32 color) {
  const float along_x = std::cos(place.angle_radians);
  const float along_y = std::sin(place.angle_radians);
  const ImVec2 back(place.tip.x - along_x * kArrowLength, place.tip.y - along_y * kArrowLength);
  const ImVec2 left(back.x - along_y * kArrowHalfWidth, back.y + along_x * kArrowHalfWidth);
  const ImVec2 right(back.x + along_y * kArrowHalfWidth, back.y - along_x * kArrowHalfWidth);
  draw.AddTriangleFilled(place.tip, left, right, color);
  draw.AddTriangle(place.tip, left, right, kShadowColor);
}

// L'illustration de la carte ramassée, sortie du bord droit selon sa vie,
// posée au-dessus de la marge du bas. Au-dessus d'elle, alignées sur son bord
// droit, les lignes qui disent où elle va : une carte ramassée n'agit pas dans
// la partie, elle entre à l'Album.
void DrawFoundCard(ImDrawList& draw, const SurvivorsHudCard& card, ImVec2 far) {
  if (card.illustration == 0 || card.size.x <= 0.0F || card.size.y <= 0.0F) return;
  const float slide = SurvivorsCardSlide(card.fraction);
  if (slide <= 0.0F) return;
  const float width = kCardVignetteHeight * card.size.x / card.size.y;
  const ImVec2 top_left(far.x - (width + kMargin) * slide, far.y - kMargin - kCardVignetteHeight);
  const ImVec2 bottom_right(top_left.x + width, top_left.y + kCardVignetteHeight);
  draw.AddRectFilled(top_left, bottom_right, kSlotBack);
  draw.AddImage(card.illustration, top_left, bottom_right);
  draw.AddRect(top_left, bottom_right, kSlotEdge);
  const std::array<const char*, 2> lines = {core::Tr("Ajoutée à l'Album"),
                                            core::Tr("pour vos prochaines parties")};
  float line_top =
      top_left.y - kCardCaptionGap - ImGui::GetTextLineHeight() * static_cast<float>(lines.size());
  for (const char* line : lines) {
    const float line_width = ImGui::CalcTextSize(line).x;
    ShadowedText(draw, ImVec2(bottom_right.x - line_width, line_top), kCardCaptionColor, line);
    line_top += ImGui::GetTextLineHeight();
  }
}

constexpr float kAllyListMarginPx = 12.0F;
constexpr float kAllyListTopPx = 96.0F;
constexpr float kAllyBarWidthPx = 120.0F;
constexpr float kAllyGapPx = 6.0F;
constexpr ImU32 kAllyNameColor = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kAllyDownColor = IM_COL32(255, 80, 80, 255);
// La classe d'un allié suit son nom, en or clair, lisible sur l'arène.
constexpr float kAllyClassGapPx = 6.0F;
constexpr ImU32 kAllyClassColor = IM_COL32(240, 200, 120, 255);

void DrawHeroGauge(ImDrawList& draw, ImVec2 feet, float fill) {
  const EntityBarLook look;
  const ImVec2 top_left(feet.x - look.width_pixels * 0.5F, feet.y + look.offset_pixels);
  const ImVec2 bottom_right(top_left.x + look.width_pixels, top_left.y + look.height_pixels);
  const float shown = std::clamp(fill, 0.0F, 1.0F);
  PaintEntityBar(draw, top_left, bottom_right, shown, EntityBarFillColor(look, shown), look);
}

// La jauge sous chaque allié visible, et, en haut à gauche, chacun avec ses PV : un
// allié à terre l'est écrit en rouge.
void DrawAllies(ImDrawList& draw, std::span<const SurvivorsHudAlly> allies, ImVec2 corner) {
  ImVec2 at(corner.x + kAllyListMarginPx, corner.y + kAllyListTopPx);
  for (const SurvivorsHudAlly& ally : allies) {
    if (ally.feet_px.has_value() && !ally.down) DrawHeroGauge(draw, *ally.feet_px, ally.fill);
    draw.AddText(at, ally.down ? kAllyDownColor : kAllyNameColor, ally.name);
    if (ally.class_name[0] != '\0') {
      const float name_width = ImGui::CalcTextSize(ally.name).x;
      draw.AddText(ImVec2(at.x + name_width + kAllyClassGapPx, at.y), kAllyClassColor,
                   ally.class_name);
    }
    const EntityBarLook look;
    const ImVec2 bar_top(at.x, at.y + ImGui::GetTextLineHeight());
    const ImVec2 bar_end(bar_top.x + kAllyBarWidthPx, bar_top.y + look.height_pixels);
    const float shown = ally.down ? 0.0F : std::clamp(ally.fill, 0.0F, 1.0F);
    PaintEntityBar(draw, bar_top, bar_end, shown, EntityBarFillColor(look, shown), look);
    at.y += ImGui::GetTextLineHeight() + look.height_pixels + kAllyGapPx;
  }
}

}  // namespace

const SurvivorsHudSlot* SurvivorsSlotAt(std::span<const SurvivorsHudSlot> slots, ImVec2 corner,
                                        ImVec2 mouse_px) noexcept {
  if (mouse_px.y < corner.y || mouse_px.y >= corner.y + kSlotSize) return nullptr;
  float left = corner.x;
  for (const SurvivorsHudSlot& slot : slots) {
    if (mouse_px.x >= left && mouse_px.x < left + kSlotSize) return &slot;
    left += kSlotSize + kSlotGap;
  }
  return nullptr;
}

float SurvivorsCardSlide(float fraction) noexcept {
  if (fraction <= 0.0F || fraction >= 1.0F) return 0.0F;
  return std::min({fraction / kCardSlideShare, (1.0F - fraction) / kCardSlideShare, 1.0F});
}

std::array<char, kSurvivorsClockTextSize> SurvivorsClockText(std::uint64_t clock_ms) {
  const std::uint64_t seconds = clock_ms / kMsPerSecond;
  std::array<char, kSurvivorsClockTextSize> text = {};
  std::snprintf(text.data(), text.size(), "%02llu:%02llu",
                static_cast<unsigned long long>(seconds / kSecondsPerMinute),
                static_cast<unsigned long long>(seconds % kSecondsPerMinute));
  return text;
}

std::optional<EdgeArrowPlace> PlaceEdgeArrow(ImVec2 frame_min, ImVec2 frame_max, float inset_px,
                                             ImVec2 target) {
  return PlaceEdgeArrow(frame_min, frame_max, inset_px, target, {}, 0.0F);
}

namespace {

[[nodiscard]] bool Inside(ImVec2 point, ImVec2 low, ImVec2 high) noexcept {
  return point.x >= low.x && point.x <= high.x && point.y >= low.y && point.y <= high.y;
}

// La fraction du chemin `from` + `toward` × t, t dans [0, 1], où la droite
// entre dans le rectangle [low, high] ; rien si elle n'y entre pas, ou si elle
// part de dedans.
[[nodiscard]] std::optional<float> EntryInto(ImVec2 from, ImVec2 toward, ImVec2 low,
                                             ImVec2 high) noexcept {
  if (Inside(from, low, high)) return std::nullopt;
  float enter = 0.0F;
  float leave = 1.0F;
  const std::array<float, 2> starts = {from.x, from.y};
  const std::array<float, 2> steps = {toward.x, toward.y};
  const std::array<float, 2> lows = {low.x, low.y};
  const std::array<float, 2> highs = {high.x, high.y};
  for (std::size_t axis = 0; axis < starts.size(); ++axis) {
    if (steps[axis] == 0.0F) {
      if (starts[axis] < lows[axis] || starts[axis] > highs[axis]) return std::nullopt;
      continue;
    }
    float near = (lows[axis] - starts[axis]) / steps[axis];
    float far = (highs[axis] - starts[axis]) / steps[axis];
    if (near > far) std::swap(near, far);
    enter = std::max(enter, near);
    leave = std::min(leave, far);
  }
  if (enter > leave) return std::nullopt;
  return enter;
}

}  // namespace

std::optional<EdgeArrowPlace> PlaceEdgeArrow(ImVec2 frame_min, ImVec2 frame_max, float inset_px,
                                             ImVec2 target,
                                             std::span<const SurvivorsHudRect> covered,
                                             float clearance_px) {
  const ImVec2 low(frame_min.x + inset_px, frame_min.y + inset_px);
  const ImVec2 high(frame_max.x - inset_px, frame_max.y - inset_px);
  if (low.x >= high.x || low.y >= high.y) {
    return std::nullopt;
  }
  const auto grown = [clearance_px](const SurvivorsHudRect& rect) {
    return SurvivorsHudRect{.min = ImVec2(rect.min.x - clearance_px, rect.min.y - clearance_px),
                            .max = ImVec2(rect.max.x + clearance_px, rect.max.y + clearance_px)};
  };
  const bool hidden = std::ranges::any_of(covered, [&](const SurvivorsHudRect& rect) {
    const SurvivorsHudRect wide = grown(rect);
    return Inside(target, wide.min, wide.max);
  });
  if (Inside(target, low, high) && !hidden) {
    return std::nullopt;
  }
  const ImVec2 center((low.x + high.x) * 0.5F, (low.y + high.y) * 0.5F);
  const float toward_x = target.x - center.x;
  const float toward_y = target.y - center.y;
  // La plus petite fraction du chemin qui atteint un bord : la droite sort du
  // cadre par ce bord-là.
  float reach = 1.0F;
  if (toward_x != 0.0F) {
    reach = std::min(reach, ((toward_x > 0.0F ? high.x : low.x) - center.x) / toward_x);
  }
  if (toward_y != 0.0F) {
    reach = std::min(reach, ((toward_y > 0.0F ? high.y : low.y) - center.y) / toward_y);
  }
  // Puis la flèche recule hors de chaque fenêtre que sa droite traverse.
  const ImVec2 toward(toward_x, toward_y);
  for (const SurvivorsHudRect& rect : covered) {
    const SurvivorsHudRect wide = grown(rect);
    if (const std::optional<float> entry = EntryInto(center, toward, wide.min, wide.max)) {
      reach = std::min(reach, *entry);
    }
  }
  return EdgeArrowPlace{
      .tip = ImVec2(center.x + toward_x * reach, center.y + toward_y * reach),
      .angle_radians = std::atan2(toward_y, toward_x),
  };
}

namespace {

[[nodiscard]] ImU32 ArrowColorOf(SurvivorsEdgeKind kind) noexcept {
  switch (kind) {
    case SurvivorsEdgeKind::kBoss:
      return kBossArrow;
    case SurvivorsEdgeKind::kChest:
      return kChestArrow;
    case SurvivorsEdgeKind::kTreasure:
      return kTreasureArrow;
    case SurvivorsEdgeKind::kMeeting:
      return kMeetingArrow;
  }
  return kChestArrow;
}

// LES FENÊTRES QUI COUVRENT L'ÉCRAN à l'image précédente : la chatbox, les
// panneaux restés ouverts. Le HUD se peint dessous ; une flèche de bord doit en
// sortir. Ni fenêtre enfant, ni bulle, ni menu, ni fenêtre qui couvre presque
// tout l'écran : celle-là n'est qu'un fond.
[[nodiscard]] std::vector<SurvivorsHudRect> CoveredRects(ImVec2 screen_size) {
  std::vector<SurvivorsHudRect> covered;
  const ImGuiContext* context = ImGui::GetCurrentContext();
  if (context == nullptr) return covered;
  constexpr ImGuiWindowFlags kNotAPanel =
      ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup;
  for (const ImGuiWindow* window : context->Windows) {
    if (!window->WasActive || window->Hidden || (window->Flags & kNotAPanel) != 0) continue;
    if (window->Size.x * window->Size.y >= kBackdropShare * screen_size.x * screen_size.y) {
      continue;
    }
    covered.push_back(SurvivorsHudRect{
        .min = window->Pos,
        .max = ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y)});
  }
  return covered;
}

// L'icône d'une cible, derrière sa flèche, du côté du centre de l'écran.
void DrawArrowIcon(ImDrawList& draw, const EdgeArrowPlace& place, ImTextureID icon) {
  const float behind = kArrowLength + kArrowIconGap + kArrowIconSide * 0.5F;
  const ImVec2 center(place.tip.x - std::cos(place.angle_radians) * behind,
                      place.tip.y - std::sin(place.angle_radians) * behind);
  const float half = kArrowIconSide * 0.5F;
  draw.AddImage(icon, ImVec2(center.x - half, center.y - half),
                ImVec2(center.x + half, center.y + half));
}

}  // namespace

void DrawSurvivorsHud(const SurvivorsHudView& view) {
  ImDrawList& draw = *ImGui::GetBackgroundDrawList();
  const ImGuiViewport* screen = ImGui::GetMainViewport();
  const ImVec2 origin = screen->Pos;
  const ImVec2 far(origin.x + screen->Size.x, origin.y + screen->Size.y);

  DrawBar(draw, origin, ImVec2(far.x, origin.y + kExpBarHeight), view.exp_fill, kExpBarBack,
          kExpBarFill);
  std::array<char, kNumberTextSize> level = {};
  std::snprintf(level.data(), level.size(), core::Tr("Niv. %u"), static_cast<unsigned>(view.level));
  const float below_bar = origin.y + kExpBarHeight + kMargin;
  ShadowedText(draw, ImVec2(origin.x + kMargin, below_bar), kTextColor, level.data());

  const std::array<char, kSurvivorsClockTextSize> clock = SurvivorsClockText(view.clock_ms);
  const ImVec2 clock_size = ImGui::CalcTextSize(clock.data());
  const float middle_x = (origin.x + far.x) * 0.5F;
  ShadowedText(draw, ImVec2(middle_x - clock_size.x * 0.5F, below_bar), kTextColor, clock.data());

  const float night_height = DrawNightClock(draw, view, middle_x, below_bar + clock_size.y);
  const float mark_height =
      night_height + DrawRunMark(draw, view, middle_x, below_bar + clock_size.y + night_height);
  if (view.boss_name != nullptr) {
    const float half = screen->Size.x * kBossBarWidthShare * 0.5F;
    const float name_top = below_bar + clock_size.y + mark_height + kMargin;
    const ImVec2 name_size = ImGui::CalcTextSize(view.boss_name);
    ShadowedText(draw, ImVec2(middle_x - name_size.x * 0.5F, name_top), kTextColor, view.boss_name);
    const float bar_top = name_top + name_size.y;
    DrawBar(draw, ImVec2(middle_x - half, bar_top),
            ImVec2(middle_x + half, bar_top + kBossBarHeight), view.boss_fill, kBossBarBack,
            kBossBarFill);
  }

  const float slots_top = below_bar + ImGui::GetTextLineHeight() + kMargin;
  const ImVec2 skills_corner(origin.x + kMargin, slots_top);
  const float after_skills = DrawSlots(draw, skills_corner, view.skills);
  const ImVec2 cards_corner(after_skills + kMargin, slots_top);
  DrawSlots(draw, cards_corner, view.cards);
  // Une fenêtre posée sur la case la garde pour elle.
  if (!ImGui::GetIO().WantCaptureMouse) {
    const ImVec2 mouse_px = ImGui::GetIO().MousePos;
    const SurvivorsHudSlot* hovered = SurvivorsSlotAt(view.skills, skills_corner, mouse_px);
    if (hovered == nullptr) hovered = SurvivorsSlotAt(view.cards, cards_corner, mouse_px);
    if (hovered != nullptr) DrawSlotTooltip(*hovered);
  }
  const float below_counters = DrawCounters(draw, view, far.x - kMargin, below_bar);
  const float below_charges =
      DrawChargesAndLives(draw, view, far.x - kMargin, below_counters + kSlotGap);
  const float below_minimap =
      view.minimap.shown
          ? DrawSurvivorsMinimap(draw, ImVec2(far.x - kMargin, below_charges + kSlotGap),
                                 view.minimap, view.clock_ms)
          : below_charges;
  DrawSurvivorsHudEffects(draw, view.effects, far.x - kMargin, below_minimap + kSlotGap);

  const std::vector<SurvivorsHudRect> covered =
      view.edge_targets.empty() ? std::vector<SurvivorsHudRect>{} : CoveredRects(screen->Size);
  for (const SurvivorsEdgeTarget& target : view.edge_targets) {
    if (const std::optional<EdgeArrowPlace> place =
            PlaceEdgeArrow(origin, far, kArrowInset, target.screen_px, covered, kArrowClearance)) {
      DrawArrow(draw, *place, ArrowColorOf(target.kind));
      if (target.icon != 0) DrawArrowIcon(draw, *place, target.icon);
    }
  }
  if (view.hero_feet_px.has_value()) {
    DrawHeroGauge(draw, *view.hero_feet_px, view.hero_fill);
  }
  DrawAllies(draw, view.allies, screen->Pos);
  if (view.team_notice != nullptr) {
    const char* const notice = SurvivorsText(view.team_notice);
    const float notice_width = ImGui::CalcTextSize(notice).x;
    ShadowedText(draw,
                 ImVec2(screen->GetCenter().x - notice_width / 2.0F,
                        origin.y + screen->Size.y * kTeamNoticeHeightShare),
                 kTeamNoticeColor, notice);
  }
  if (view.treasure_notice != nullptr) {
    const float notice_width = ImGui::CalcTextSize(view.treasure_notice).x;
    ShadowedText(draw,
                 ImVec2(screen->GetCenter().x - notice_width / 2.0F,
                        origin.y + screen->Size.y * kTreasureNoticeHeightShare),
                 kTreasureNoticeColor, view.treasure_notice);
  }
  // Sans pieds connus, les avis se posent au centre de l'écran, où se tient
  // le héros que la caméra suit.
  DrawSurvivorsHudNotices(draw, view.notices,
                          view.hero_feet_px.value_or(ImVec2(screen->GetCenter())));
  DrawFoundCard(draw, view.found_card, far);
}

}  // namespace ro::ui
