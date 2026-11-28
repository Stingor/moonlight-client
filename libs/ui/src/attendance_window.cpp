// La fenêtre de présence. Voir l'en-tête.

#include "ro/ui/attendance_window.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"

#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// Une semaine par rang : 28 jours font quatre rangs.
constexpr int kDaysPerRow = 7;

// Les mesures d'une case, en pixels d'interface avant mise à l'échelle.
constexpr float kCellSide = 58.0F;
constexpr float kCellGap = 6.0F;
constexpr float kCellRounding = 5.0F;
constexpr float kIconSide = 24.0F;
constexpr float kBorderThin = 1.0F;
constexpr float kBorderThick = 2.0F;
// La marque d'un jour pris : une coche dans le coin haut droit.
constexpr float kMarkInset = 4.0F;
constexpr float kMarkRadius = 4.0F;

// LE PULS DE LA CASE DU JOUR : une période, et l'amplitude de l'alpha.
constexpr double kPulsePeriodS = 1.2;
constexpr float kPulseLow = 0.45F;
constexpr float kPulseHigh = 1.0F;
constexpr float kHalf = 0.5F;
constexpr double kTwoPi = 6.283185307179586;

constexpr ImU32 kCellFill = IM_COL32(40, 42, 52, 235);
constexpr ImU32 kCellFillClaimed = IM_COL32(30, 55, 38, 235);
constexpr ImU32 kCellFillOut = IM_COL32(28, 28, 30, 200);
constexpr ImU32 kBorderPlain = IM_COL32(90, 92, 105, 255);
constexpr ImU32 kBorderMilestone = IM_COL32(222, 178, 70, 255);
constexpr ImU32 kEventInk = IM_COL32(240, 200, 90, 255);
constexpr ImU32 kTodayRgb = IM_COL32(120, 200, 255, 0);
constexpr ImU32 kMarkGame = IM_COL32(110, 210, 120, 255);
constexpr ImU32 kMarkWeb = IM_COL32(120, 170, 255, 255);
constexpr ImU32 kDayInk = IM_COL32(220, 220, 225, 255);
constexpr ImU32 kAmountInk = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kOutInk = IM_COL32(120, 120, 125, 255);
constexpr ImU32 kIconDimmed = IM_COL32(255, 255, 255, 90);
constexpr ImU32 kIconPlain = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kAlphaMask = IM_COL32(0, 0, 0, 255);
constexpr float kAlphaScale = 255.0F;

constexpr ImVec4 kQuietInk{0.62F, 0.62F, 0.66F, 1.0F};
constexpr ImVec4 kGoodInk{0.45F, 0.85F, 0.50F, 1.0F};
constexpr ImVec4 kBadInk{0.95F, 0.45F, 0.35F, 1.0F};

[[nodiscard]] float Pulse() {
  const double phase = ImGui::GetTime() / kPulsePeriodS * kTwoPi;
  const float wave = (static_cast<float>(std::sin(phase)) + 1.0F) * kHalf;
  return kPulseLow + (kPulseHigh - kPulseLow) * wave;
}

[[nodiscard]] ImU32 WithAlpha(ImU32 rgb, float alpha) {
  const auto a = static_cast<ImU32>(std::clamp(alpha, 0.0F, 1.0F) * kAlphaScale);
  return (rgb & ~kAlphaMask) | (a << IM_COL32_A_SHIFT);
}

[[nodiscard]] bool Claimed(AttendanceDayLook look) {
  return look == AttendanceDayLook::kClaimedInGame || look == AttendanceDayLook::kClaimedOnWeb ||
         look == AttendanceDayLook::kToCollect;
}

void DrawDayTooltip(const AttendanceDayView& day) {
  if (!BeginSkinTooltip()) {
    return;
  }
  ImGui::Text(core::Tr("Jour %d"), day.day);
  if (day.milestone) {
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kBorderMilestone), "%s", core::Tr("palier"));
  }
  if (day.event_points > 0) {
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kEventInk), core::Tr("%d points d'event"),
                       day.event_points);
  }
  for (const AttendanceRewardView& reward : day.rewards) {
    const std::string amount = core::Printed(core::Tr("x%d"), reward.amount);
    static_cast<void>(DrawTradeItem(reward.item, amount));
  }
  switch (day.look) {
    case AttendanceDayLook::kClaimedInGame:
      ImGui::TextColored(kGoodInk, "%s", core::Tr("Réclamé en jeu"));
      break;
    case AttendanceDayLook::kClaimedOnWeb:
      ImGui::TextColored(kGoodInk, "%s", core::Tr("Réclamé sur le site"));
      break;
    case AttendanceDayLook::kToCollect:
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kMarkWeb), "%s",
                         core::Tr("Réclamé sur le site : à récupérer ici"));
      break;
    case AttendanceDayLook::kToday:
      ImGui::TextColored(kGoodInk, "%s", core::Tr("Réclamable aujourd'hui"));
      break;
    case AttendanceDayLook::kAhead:
      break;
    case AttendanceDayLook::kOutOfReach:
      ImGui::TextColored(
          kBadInk, "%s",
          core::Tr("Hors d'atteinte : il ne reste plus assez de jours dans ce cycle"));
      break;
  }
  ImGui::TextColored(kQuietInk, "%s", core::Tr("Clic droit : description de l'item"));
  EndSkinTooltip();
}

// Une case : son cadre, le premier item du jour et sa quantité, le numéro du
// jour, et la marque d'un jour pris.
void DrawDayCell(const AttendanceDayView& day, AttendanceWindowAction& action) {
  const float side = Px(kCellSide);
  ImGui::PushID(day.day);
  const ImVec2 low = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton("##day", ImVec2(side, side));
  const bool hovered = ImGui::IsItemHovered();
  const bool right_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
  const ImVec2 high(low.x + side, low.y + side);
  ImDrawList* draw = ImGui::GetWindowDrawList();

  const bool out = day.look == AttendanceDayLook::kOutOfReach;
  const ImU32 fill = Claimed(day.look) ? kCellFillClaimed : out ? kCellFillOut : kCellFill;
  draw->AddRectFilled(low, high, fill, Px(kCellRounding));
  const ImU32 border = day.milestone ? kBorderMilestone : kBorderPlain;
  draw->AddRect(low, high, border, Px(kCellRounding), 0,
                Px(day.milestone ? kBorderThick : kBorderThin));
  if (day.look == AttendanceDayLook::kToday) {
    draw->AddRect(low, high, WithAlpha(kTodayRgb, Pulse()), Px(kCellRounding), 0, Px(kBorderThick));
  }

  const std::string label = core::Printed(core::Tr("J%d"), day.day);
  draw->AddText(ImVec2(low.x + Px(kMarkInset), low.y + Px(kMarkInset) * kHalf),
                out ? kOutInk : kDayInk, label.c_str());

  if (!day.rewards.empty()) {
    const AttendanceRewardView& first = day.rewards.front();
    const float icon = Px(kIconSide);
    const ImVec2 icon_low(low.x + (side - icon) * kHalf, low.y + (side - icon) * kHalf);
    if (first.item.icon.usable()) {
      draw->AddImage(first.item.icon.id, icon_low, ImVec2(icon_low.x + icon, icon_low.y + icon),
                     ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F),
                     out || Claimed(day.look) ? kIconDimmed : kIconPlain);
    }
    std::string amount = core::Printed(core::Tr("x%d"), first.amount);
    if (day.rewards.size() > 1) {
      amount += " " + core::Printed(core::Tr("+%d"), static_cast<int>(day.rewards.size() - 1));
    }
    const ImVec2 size = ImGui::CalcTextSize(amount.c_str());
    draw->AddText(
        ImVec2(high.x - size.x - Px(kMarkInset), high.y - size.y - Px(kMarkInset) * kHalf),
        out ? kOutInk : kAmountInk, amount.c_str());
  }

  // LES POINTS D'EVENT se lisent en bas à gauche, en or ; au centre
  // quand le jour ne donne pas d'item.
  if (day.event_points > 0) {
    const std::string points = core::Printed(core::Tr("%d pts d'event"), day.event_points);
    const ImVec2 size = ImGui::CalcTextSize(points.c_str());
    const ImVec2 at =
        day.rewards.empty()
            ? ImVec2(low.x + (side - size.x) * kHalf, low.y + (side - size.y) * kHalf)
            : ImVec2(low.x + Px(kMarkInset), high.y - size.y - Px(kMarkInset) * kHalf);
    draw->AddText(at, out ? kOutInk : kEventInk, points.c_str());
  }

  // UN JOUR PRIS porte une pastille, verte en jeu ; pris sur le site, il le dit.
  if (day.look == AttendanceDayLook::kClaimedInGame) {
    const float radius = Px(kMarkRadius);
    draw->AddCircleFilled(ImVec2(high.x - radius - Px(kMarkInset), low.y + radius + Px(kMarkInset)),
                          radius, kMarkGame);
  } else if (day.look == AttendanceDayLook::kClaimedOnWeb ||
             day.look == AttendanceDayLook::kToCollect) {
    // À RÉCUPÉRER, la case pulse en bleu jusqu'au clic.
    if (day.look == AttendanceDayLook::kToCollect) {
      draw->AddRect(low, high, WithAlpha(kMarkWeb, Pulse()), Px(kCellRounding), 0,
                    Px(kBorderThick));
    }
    const char* web = core::Tr("site");
    const ImVec2 size = ImGui::CalcTextSize(web);
    draw->AddText(ImVec2(high.x - size.x - Px(kMarkInset), low.y + Px(kMarkInset) * kHalf),
                  kMarkWeb, web);
  }

  if (hovered) {
    DrawDayTooltip(day);
  }
  if (clicked && day.look == AttendanceDayLook::kToday) {
    action.claim = true;
  }
  if (right_clicked && !day.rewards.empty()) {
    action.describe_item_id = day.rewards.front().item.item_id;
  }
  ImGui::PopID();
}

// LE BONUS DU JOUR, en or au-dessus de la grille : ce que la réclamation
// d'aujourd'hui donne en plus de sa case.
void DrawBonus(const AttendanceView& view, AttendanceWindowAction& action) {
  if (view.bonus.empty() && view.bonus_event_points == 0) {
    return;
  }
  const ImVec4 gold = ImGui::ColorConvertU32ToFloat4(kEventInk);
  ImGui::TextColored(gold, "%s",
                     view.claimed_today ? core::Tr("Bonus du jour, reçu :")
                                        : core::Tr("Bonus du jour, compris dans la réclamation :"));
  if (view.bonus_event_points > 0) {
    ImGui::TextColored(gold, core::Tr("%d points d'event"), view.bonus_event_points);
  }
  for (const AttendanceRewardView& reward : view.bonus) {
    const std::string amount = core::Printed(core::Tr("x%d"), reward.amount);
    const TradeItemGesture gesture = DrawTradeItem(reward.item, amount);
    if (gesture.describe || gesture.menu) {
      action.describe_item_id = reward.item.item_id;
    }
  }
  ImGui::Separator();
}

void DrawGrid(const AttendanceView& view, AttendanceWindowAction& action) {
  int column = 0;
  for (const AttendanceDayView& day : view.days) {
    if (column != 0) {
      ImGui::SameLine(0.0F, Px(kCellGap));
    }
    DrawDayCell(day, action);
    column = (column + 1) % kDaysPerRow;
    if (column == 0) {
      ImGui::Dummy(ImVec2(0.0F, Px(kCellGap) - ImGui::GetStyle().ItemSpacing.y));
    }
  }
}

void DrawFooter(const AttendanceView& view, const SkinArt& art, AttendanceWindowAction& action) {
  ImGui::Text(core::Tr("Récompenses obtenues : %d / %d"), view.claimed_days, view.cycle_length);
  if (view.reachable_days < view.cycle_length) {
    ImGui::SameLine();
    ImGui::TextColored(kBadInk, core::Tr("(au plus %d dans ce cycle)"), view.reachable_days);
  }
  if (!view.cycle_dates.empty()) {
    ImGui::TextColored(kQuietInk, "%.*s", static_cast<int>(view.cycle_dates.size()),
                       view.cycle_dates.data());
  }
  ImGui::TextColored(kQuietInk, core::Tr("Réclamations par le site : %d / %d restantes"),
                     view.web_charges_left, view.web_charges_max);
  if (!view.notice.empty()) {
    ImGui::TextColored(view.notice_good ? kGoodInk : kBadInk, "%.*s",
                       static_cast<int>(view.notice.size()), view.notice.data());
  }
  ImGui::Separator();
  ImGui::BeginDisabled(!view.can_claim);
  const char* claim_label = view.waiting         ? core::Tr("Réclamation…")
                            : view.claimed_today ? core::Tr("Déjà réclamé aujourd'hui")
                                                 : core::Tr("Réclamer le jour");
  if (SkinButton(claim_label, art)) {
    action.claim = true;
  }
  ImGui::EndDisabled();
  // CE QUE LE SITE A RÉCLAMÉ se récupère ici, au personnage qui clique.
  if (view.web_pending > 0) {
    ImGui::SameLine();
    ImGui::BeginDisabled(!view.can_collect);
    const std::string collect = core::Printed(core::Tr("Récupérer (%d)"), view.web_pending);
    if (SkinButton(collect.c_str(), art)) {
      action.collect = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && BeginSkinTooltip()) {
      ImGui::TextUnformatted(
          core::Tr("Les récompenses réclamées sur le site vont au personnage connecté."));
      EndSkinTooltip();
    }
  }
  if (!view.countdown.empty()) {
    ImGui::SameLine();
    ImGui::TextColored(kQuietInk, "%.*s", static_cast<int>(view.countdown.size()),
                       view.countdown.data());
  }
}

}  // namespace

AttendanceWindowAction DrawAttendanceWindow(AttendanceWindowState& state,
                                            const AttendanceView& view, const SkinArt& art) {
  AttendanceWindowAction action;
  if (!state.open) {
    return action;
  }
  const ImGuiViewport* screen = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(screen->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(kHalf, kHalf));
  const std::string title = std::string(core::Tr("Présence")) + "###" + kAttendanceWindowId;
  const bool begun = BeginSkinnedWindow(title.c_str(), &state.open, art, SkinnedTitle::kBar,
                                        ImGuiWindowFlags_AlwaysAutoResize);
  if (!begun) {
    EndSkinnedWindow();
    return action;
  }
  if (!view.known) {
    ImGui::TextColored(kQuietInk, "%s", core::Tr("En attente du serveur…"));
  } else if (view.closed) {
    if (view.preview) {
      // AVANT L'OUVERTURE : sa date, et le calendrier qui l'attend.
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kEventInk), "%.*s",
                         static_cast<int>(view.opens_on.size()), view.opens_on.data());
      ImGui::TextColored(kQuietInk, "%s", core::Tr("Voici le calendrier du premier mois."));
      ImGui::Separator();
      DrawGrid(view, action);
    } else {
      ImGui::TextColored(kQuietInk, "%s",
                         core::Tr("La présence n'est pas ouverte sur ce serveur."));
    }
    // CE QUE LE SITE A RÉCLAMÉ RESTE DÛ : il se récupère même présence fermée.
    if (view.web_pending > 0) {
      ImGui::BeginDisabled(!view.can_collect);
      const std::string collect = core::Printed(core::Tr("Récupérer (%d)"), view.web_pending);
      if (SkinButton(collect.c_str(), art)) {
        action.collect = true;
      }
      ImGui::EndDisabled();
    }
  } else {
    ImGui::TextWrapped("%s", core::Tr("Un cycle dure 28 jours à partir de la première réclamation. "
                                      "Chaque réclamation donne le jour suivant ; un jour manqué "
                                      "est perdu. Le site permet de réclamer sans se connecter, "
                                      "quelques fois par cycle."));
    ImGui::Separator();
    DrawBonus(view, action);
    DrawGrid(view, action);
    DrawFooter(view, art, action);
  }
  if (!view.can_claim) {
    action.claim = false;
  }
  if (!view.can_collect) {
    action.collect = false;
  }
  EndSkinnedWindow();
  return action;
}

}  // namespace ro::ui
