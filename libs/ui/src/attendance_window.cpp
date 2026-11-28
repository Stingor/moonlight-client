// La fenêtre de présence. Voir l'en-tête.

#include "ro/ui/attendance_window.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skinned_window.h"

#include "attendance_paint.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

using namespace attendance;

// ── CE QUE LA VUE DIT ───────────────────────────────────────────────────────

[[nodiscard]] bool Claimed(AttendanceDayLook look) {
  return look == AttendanceDayLook::kClaimedInGame || look == AttendanceDayLook::kClaimedOnWeb ||
         look == AttendanceDayLook::kToCollect;
}

[[nodiscard]] const AttendanceDayView* DayOf(const AttendanceView& view, int day) {
  for (const AttendanceDayView& candidate : view.days) {
    if (candidate.day == day) {
      return &candidate;
    }
  }
  return nullptr;
}

[[nodiscard]] std::string AmountText(int amount) { return core::Printed(core::Tr("x%d"), amount); }

[[nodiscard]] std::string PointsText(int points) {
  return core::Printed(core::Tr("+%d pts"), points);
}

// Le texte coupé au bord, par la fin.
[[nodiscard]] std::string Fitted(const Painter& p, std::string text, float size, float width) {
  if (p.TextWidth(text, size) <= width) {
    return text;
  }
  while (text.size() > kTrimStep &&
         p.TextWidth(std::string(text) + std::string(kEllipsis), size) > width) {
    text.erase(text.size() - kTrimStep);
  }
  return text + std::string(kEllipsis);
}

// ── LA BULLE D'UN JOUR ──────────────────────────────────────────────────────

void SayColored(ImU32 color, const char* text) {
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", text);
}

void DrawDayTooltip(const AttendanceDayView& day, const Palette& c) {
  if (!BeginSkinTooltip()) {
    return;
  }
  ImGui::Text(core::Tr("Jour %d"), day.day);
  if (day.milestone) {
    ImGui::SameLine();
    SayColored(c.gold, core::Tr("palier"));
  }
  if (day.event_points > 0) {
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(c.gold), core::Tr("%d points d'event"),
                       day.event_points);
  }
  for (const AttendanceRewardView& reward : day.rewards) {
    static_cast<void>(DrawTradeItem(reward.item, AmountText(reward.amount)));
  }
  switch (day.look) {
    case AttendanceDayLook::kClaimedInGame:
      SayColored(c.green, core::Tr("Réclamé en jeu"));
      break;
    case AttendanceDayLook::kClaimedOnWeb:
      SayColored(c.blue, core::Tr("Réclamé sur le site"));
      break;
    case AttendanceDayLook::kToCollect:
      SayColored(c.blue, core::Tr("Réclamé sur le site : à récupérer ici"));
      break;
    case AttendanceDayLook::kToday:
      SayColored(c.cyan, core::Tr("Réclamable aujourd'hui"));
      break;
    case AttendanceDayLook::kAhead:
      break;
    case AttendanceDayLook::kOutOfReach:
      SayColored(c.red,
                 core::Tr("Hors d'atteinte : il ne reste plus assez de jours dans ce cycle"));
      break;
  }
  SayColored(c.quiet, core::Tr("Clic droit : description de l'item"));
  EndSkinTooltip();
}

// ── L'EN-TÊTE ET LA FRISE ───────────────────────────────────────────────────

void DrawHeader(const Painter& p, const AttendanceView& view, float y) {
  const Palette& c = p.colors();
  const std::string title =
      view.preview
          ? std::string(view.opens_on)
          : core::Printed(core::Tr("Jour %d sur %d"),
                          std::min(view.claimed_days, view.cycle_length), view.cycle_length);
  p.TextShadow(kPad, y, title, kTextTitle, view.preview ? c.gold : c.text);
  const float second_line = y + kTextTitle + kInset + 1.0F;
  if (!view.preview && !view.cycle_dates.empty()) {
    p.Text(kPad, second_line, view.cycle_dates, kTextSmall, c.quiet);
  }
  const float right = kWidth - kPad;
  if (!view.preview && !view.countdown.empty()) {
    p.TextRight(right, y + kLineGap, view.countdown, kTextSmall, c.quiet);
  }
  // LES CHARGES DU SITE en pastilles, pleines ou vides.
  if (view.web_charges_max <= 0) {
    return;
  }
  float x = right;
  for (int i = view.web_charges_max - 1; i >= 0; --i) {
    x -= kPipStep;
    const bool full = i < view.web_charges_left;
    p.into()->AddCircleFilled(p.At(x + kPipRadius, second_line + kTextSmall * kHalf),
                              kPipRadius * p.scale(), full ? c.blue : WithAlpha(c.quiet, kFaint));
  }
  p.TextRight(x - kInset, second_line, core::Tr("Réclamations par le site"), kTextSmall, c.quiet);
}

[[nodiscard]] ImU32 TrackColor(AttendanceDayLook look, const Palette& c) {
  switch (look) {
    case AttendanceDayLook::kClaimedInGame:
      return c.green;
    case AttendanceDayLook::kClaimedOnWeb:
      return c.blue;
    case AttendanceDayLook::kToCollect:
      return WithAlpha(c.blue, Pulse());
    case AttendanceDayLook::kToday:
      return WithAlpha(c.cyan, Pulse());
    case AttendanceDayLook::kAhead:
      return c.track_ahead;
    case AttendanceDayLook::kOutOfReach:
      return c.track_out;
  }
  return c.track_ahead;
}

// LA FRISE : un segment par jour, les paliers plus hauts, cerclés d'or et
// numérotés dessous.
void DrawTrack(const Painter& p, const AttendanceView& view, float y) {
  const Palette& c = p.colors();
  if (view.days.empty()) {
    return;
  }
  const auto count = static_cast<float>(view.days.size());
  const float bar = (kInner - (count - 1.0F) * kTrackGap) / count;
  float x = kPad;
  for (const AttendanceDayView& day : view.days) {
    const float h = day.milestone ? kTrackBarMilestone : kTrackBar;
    const float top = y + (kTrackBarMilestone - h) * kHalf;
    p.Fill(x, top, bar, h, TrackColor(day.look, c), kRoundSmall * kHalf);
    if (day.milestone) {
      p.Frame(x, top, bar, h, c.gold, kRoundSmall * kHalf, kBorder);
      const std::string number = std::to_string(day.day);
      p.Text(x + (bar - p.TextWidth(number, kTextTiny)) * kHalf, y + kTrackBarMilestone + 1.0F,
             number, kTextTiny, c.gold);
    }
    x += bar + kTrackGap;
  }
}

// ── LA CARTE « AUJOURD'HUI » ────────────────────────────────────────────────

struct ButtonLook {
  bool enabled = false;
  // Le liseré pulse : le bouton appelle le clic.
  bool calling = false;
  // Nuls : ceux de la palette, le bleu de la réclamation.
  ImU32 top = 0;
  ImU32 bottom = 0;
};

// Un bouton peint : un dégradé, un liseré qui pulse quand il appelle le clic.
[[nodiscard]] bool HeroButton(const Painter& p, const char* id, float x, float y,
                              std::string_view label, ButtonLook look) {
  const Palette& c = p.colors();
  const Painter::Hit hit = p.Zone(id, x, y, kHeroButtonWidth, kHeroButtonHeight);
  const ImU32 top = look.top != 0 ? look.top : c.button_top;
  const ImU32 bottom = look.bottom != 0 ? look.bottom : c.button;
  if (look.enabled) {
    p.Gradient(x, y, kHeroButtonWidth, kHeroButtonHeight, hit.hovered ? top : bottom, bottom);
  } else {
    p.Fill(x, y, kHeroButtonWidth, kHeroButtonHeight, c.button_off, kRound);
  }
  p.Frame(x, y, kHeroButtonWidth, kHeroButtonHeight,
          look.calling ? WithAlpha(c.button_text, Pulse()) : WithAlpha(c.quiet, kFaint), kRound,
          kBorderThick);
  const float size = label.size() > kLongLabel ? kTextSmall : kTextBody;
  const std::string fitted = Fitted(p, std::string(label), size, kHeroButtonWidth - 2.0F * kInset);
  p.TextShadow(x + (kHeroButtonWidth - p.TextWidth(fitted, size)) * kHalf,
               y + (kHeroButtonHeight - size) * kHalf, fitted, size,
               look.enabled ? c.button_text : c.quiet);
  return look.enabled && hit.clicked;
}

// Les items d'un jour en grand, leurs noms à côté.
void DrawHeroRewards(const Painter& p, const AttendanceDayView& day, float x, float y,
                     float width) {
  const Palette& c = p.colors();
  float icon_x = x;
  for (const AttendanceRewardView& reward : day.rewards) {
    p.Icon(reward.item.icon, icon_x, y, kHeroIcon, c.icon_plain);
    icon_x += kHeroIcon + kInset;
  }
  const float text_x = icon_x + kInset;
  const float text_width = x + width - text_x;
  float text_y = y;
  if (day.event_points > 0) {
    p.Text(text_x, text_y, core::Printed(core::Tr("%d points d'event"), day.event_points),
           kTextBody, c.gold);
    text_y += kTextBody + kLineGap;
  }
  for (const AttendanceRewardView& reward : day.rewards) {
    std::string line(reward.item.name);
    if (reward.amount > 1) {
      line += "  " + AmountText(reward.amount);
    }
    p.Text(text_x, text_y, Fitted(p, line, kTextBody, text_width), kTextBody, c.text);
    text_y += kTextBody + kLineGap;
  }
}

[[nodiscard]] std::string HeroTitle(const AttendanceView& view, const AttendanceHero& hero) {
  switch (hero.mode) {
    case AttendanceHeroMode::kPreview:
      return core::Printed(core::Tr("Dès l'ouverture : jour %d"), hero.day);
    case AttendanceHeroMode::kClaim:
    case AttendanceHeroMode::kWaiting:
      return core::Printed(core::Tr("Aujourd'hui : jour %d"), hero.day);
    case AttendanceHeroMode::kTomorrow:
      return core::Printed(core::Tr("Demain : jour %d"), hero.day);
    case AttendanceHeroMode::kComplete:
      return view.claimed_days >= view.cycle_length
                 ? std::string(core::Tr("Cycle complet : bravo !"))
                 : std::string(core::Tr("Plus aucun jour à prendre dans ce cycle"));
  }
  return {};
}

[[nodiscard]] std::string HeroLabel(AttendanceHeroMode mode) {
  switch (mode) {
    case AttendanceHeroMode::kClaim:
      return core::Tr("Réclamer");
    case AttendanceHeroMode::kWaiting:
      return core::Tr("Réclamation…");
    case AttendanceHeroMode::kTomorrow:
    case AttendanceHeroMode::kComplete:
      return core::Tr("Reçu aujourd'hui");
    case AttendanceHeroMode::kPreview:
      return core::Tr("Bientôt");
  }
  return {};
}

struct HeroAnswer {
  bool claim = false;
  bool collect = false;
};

[[nodiscard]] HeroAnswer DrawHero(const Painter& p, const AttendanceView& view,
                                  const AttendanceHero& hero, float y) {
  const Palette& c = p.colors();
  HeroAnswer answer;
  const float x = kPad;
  const AttendanceDayView* day = DayOf(view, hero.day);
  const bool milestone = day != nullptr && day->milestone;
  p.Gradient(x, y, kInner, kHeroHeight, c.card_top, c.card_bottom);
  p.Frame(x, y, kInner, kHeroHeight, c.cell_border, kRound, kBorder);
  // UN LISERÉ à gauche : d'or quand le jour montré est un palier.
  p.Fill(x, y, kAccent, kHeroHeight, milestone ? c.gold : c.cyan, kRoundSmall);

  const float body_x = x + kAccent + kGap + 2.0F;
  const float button_x = x + kInner - kHeroButtonWidth - kGap - kInset;
  p.TextShadow(body_x, y + kGap, HeroTitle(view, hero), kTextHero, milestone ? c.gold : c.text);
  const float body_y = y + kGap + kTextHero + kGap;
  if (day != nullptr) {
    DrawHeroRewards(p, *day, body_x, body_y, button_x - body_x - kGap);
  } else {
    p.Text(body_x, body_y, core::Tr("Le cycle suivant s'ouvre à votre prochaine réclamation."),
           kTextSmall, c.quiet);
  }

  // LE BOUTON. Avec ce que le site a réclamé, un second dessous.
  const bool collect = view.web_pending > 0;
  const float button_y = collect ? y + (kHeroHeight - 2.0F * kHeroButtonHeight - kInset) * kHalf
                                 : y + (kHeroHeight - kHeroButtonHeight) * kHalf;
  const bool claimable = hero.mode == AttendanceHeroMode::kClaim && view.can_claim;
  answer.claim = HeroButton(p, "##claim", button_x, button_y, HeroLabel(hero.mode),
                            ButtonLook{.enabled = claimable, .calling = claimable});
  if (collect) {
    const std::string label = core::Printed(core::Tr("Récupérer (%d)"), view.web_pending);
    answer.collect =
        HeroButton(p, "##collect", button_x, button_y + kHeroButtonHeight + kInset, label,
                   ButtonLook{.enabled = view.can_collect,
                              .calling = view.can_collect,
                              .top = c.button_collect_top,
                              .bottom = c.button_collect});
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && BeginSkinTooltip()) {
      ImGui::TextUnformatted(
          core::Tr("Les récompenses réclamées sur le site vont au personnage connecté."));
      EndSkinTooltip();
    }
  }
  return answer;
}

// Une ligne sous la carte : une étoile, un libellé, des points, des icônes.
void DrawStrip(const Painter& p, float y, ImU32 star, std::string_view label, ImU32 ink, int points,
               std::span<const AttendanceRewardView> rewards) {
  const Palette& c = p.colors();
  float x = kPad + kInset;
  p.Star(x + kStarRadius, y + kStripHeight * kHalf, kStarRadius + 1.0F, star);
  x += 2.0F * kStarRadius + kGap;
  const float text_y = y + (kStripHeight - kTextBody) * kHalf;
  p.Text(x, text_y, label, kTextBody, ink);
  x += p.TextWidth(label, kTextBody) + kGap;
  if (points > 0) {
    x += p.Pill(x, text_y, PointsText(points), kTextSmall, c.gold_deep, c.points_text) + kInset;
  }
  for (const AttendanceRewardView& reward : rewards) {
    p.Icon(reward.item.icon, x, y + (kStripHeight - kStripIcon) * kHalf, kStripIcon, c.icon_plain);
    x += kStripIcon + kInset;
    if (reward.amount > 1) {
      x += p.Pill(x, text_y, AmountText(reward.amount), kTextTiny, c.pill, c.pill_text) + kInset;
    }
  }
}

// LE BONUS DE LA DATE et LE PROCHAIN PALIER, une ligne chacun. Rend la hauteur
// prise.
[[nodiscard]] float DrawStrips(const Painter& p, const AttendanceView& view,
                               const AttendanceHero& hero, float y) {
  const Palette& c = p.colors();
  float used = 0.0F;
  if (!view.bonus.empty() || view.bonus_event_points > 0) {
    const char* label = view.claimed_today
                            ? core::Tr("Bonus du jour, reçu :")
                            : core::Tr("Bonus du jour, compris dans la réclamation :");
    DrawStrip(p, y, c.gold, label, c.gold, view.bonus_event_points, view.bonus);
    used += kStripHeight;
  }
  if (const AttendanceDayView* next = DayOf(view, hero.next_milestone); next != nullptr) {
    const std::string label =
        hero.claims_to_milestone <= 1
            ? core::Printed(core::Tr("Prochain palier : jour %d, à la prochaine réclamation"),
                            next->day)
            : core::Printed(core::Tr("Prochain palier : jour %d, dans %d réclamations"), next->day,
                            hero.claims_to_milestone);
    DrawStrip(p, y + used, c.gold_deep, label, c.quiet, next->event_points, next->rewards);
    used += kStripHeight;
  }
  return used;
}

// ── LA GRILLE ───────────────────────────────────────────────────────────────

void DrawCellRewards(const Painter& p, const AttendanceDayView& day, float x, float y, float w) {
  const Palette& c = p.colors();
  const bool out = day.look == AttendanceDayLook::kOutOfReach;
  const ImU32 tint = out ? c.icon_gone : Claimed(day.look) ? c.icon_dim : c.icon_plain;
  // UNE ICÔNE pour un jour, deux côte à côte pour un palier ; les suivants se
  // comptent dans une pastille.
  const std::size_t shown = std::min<std::size_t>(day.rewards.size(), day.milestone ? 2 : 1);
  const float count = static_cast<float>(shown);
  const float icons_width = count * kCellIcon + std::max(0.0F, count - 1.0F) * kCellIconGap;
  float icon_x = x + (w - icons_width) * kHalf;
  const float icon_y = y + kCellIconTop;
  for (std::size_t i = 0; i < shown; ++i) {
    const AttendanceRewardView& reward = day.rewards[i];
    p.Icon(reward.item.icon, icon_x, icon_y, kCellIcon, tint);
    if (reward.amount > 1) {
      const std::string amount = AmountText(reward.amount);
      p.Pill(icon_x + kCellIcon - p.PillWidth(amount, kTextTiny) + kGap,
             icon_y + kCellIcon - kInset, amount, kTextTiny, c.pill, out ? c.quiet : c.pill_text);
    }
    icon_x += kCellIcon + kCellIconGap;
  }
  if (day.rewards.size() > shown) {
    const std::string more =
        core::Printed(core::Tr("+%d"), static_cast<int>(day.rewards.size() - shown));
    p.Pill(x + kInset, y + kCellHeight - kTextTiny - 2.0F * kPillPadY - kInset, more, kTextTiny,
           c.pill, c.pill_accent);
  }
}

void DrawCellState(const Painter& p, const AttendanceDayView& day, float x, float y, float w) {
  const Palette& c = p.colors();
  const float h = kCellHeight;
  switch (day.look) {
    case AttendanceDayLook::kClaimedInGame:
    case AttendanceDayLook::kClaimedOnWeb:
      p.Fill(x, y, w, h, c.claimed_veil, kRound);
      p.Check(x + w * kHalf, y + h * kHalf + kInset,
              day.look == AttendanceDayLook::kClaimedOnWeb ? c.blue : c.green);
      break;
    case AttendanceDayLook::kToCollect: {
      p.Fill(x, y, w, h, c.claimed_veil, kRound);
      p.Frame(x, y, w, h, WithAlpha(c.blue, Pulse()), kRound, kBorderThick);
      const char* label = core::Tr("à récupérer");
      p.Pill(x + (w - p.PillWidth(label, kTextTiny)) * kHalf,
             y + h - kTextTiny - 2.0F * kPillPadY - kInset, label, kTextTiny, c.button_collect,
             c.button_text);
      break;
    }
    case AttendanceDayLook::kToday:
      p.Frame(x - 2.0F, y - 2.0F, w + 4.0F, h + 4.0F, WithAlpha(c.cyan, Pulse() * kHalf), kRound,
              2.0F * kBorderThick);
      p.Frame(x, y, w, h, WithAlpha(c.cyan, Pulse()), kRound, kBorderThick);
      break;
    case AttendanceDayLook::kAhead:
      break;
    case AttendanceDayLook::kOutOfReach:
      p.Fill(x, y, w, h, c.out_veil, kRound);
      p.into()->AddLine(p.At(x + kGap, y + h - kGap), p.At(x + w - kGap, y + kGap),
                        WithAlpha(c.red, kHalf), kBorderThick * p.scale());
      break;
  }
}

void DrawCell(const Painter& p, const AttendanceDayView& day, float x, float y, float w,
              bool can_claim, AttendanceWindowAction& action) {
  const Palette& c = p.colors();
  const float h = kCellHeight;
  const bool out = day.look == AttendanceDayLook::kOutOfReach;
  if (day.milestone) {
    p.Gradient(x, y, w, h, c.cell_milestone_top, c.cell_milestone_bottom);
    p.Frame(x, y, w, h, c.gold, kRound, kBorderThick);
  } else {
    p.Fill(x, y, w, h, c.cell, kRound);
    p.Frame(x, y, w, h, c.cell_border, kRound, kBorder);
  }
  // LE NUMÉRO, l'étoile d'un palier, et ses points en pastille à droite.
  float label_x = x + kInset + 1.0F;
  if (day.milestone) {
    p.Star(label_x + kStarRadius, y + kInset + kStarRadius + 1.0F, kStarRadius, c.gold);
    label_x += 2.0F * kStarRadius + kLineGap;
  }
  p.TextShadow(label_x, y + kInset, core::Printed(core::Tr("J%d"), day.day), kTextSmall,
               out ? c.quiet : c.text);
  if (day.event_points > 0) {
    const std::string points = PointsText(day.event_points);
    p.Pill(x + w - p.PillWidth(points, kTextTiny) - kInset, y + kInset, points, kTextTiny,
           c.gold_deep, c.points_text);
  }
  DrawCellRewards(p, day, x, y, w);
  DrawCellState(p, day, x, y, w);

  const std::string id = "##day" + std::to_string(day.day);
  const Painter::Hit hit = p.Zone(id.c_str(), x, y, w, h);
  if (hit.hovered) {
    DrawDayTooltip(day, p.colors());
  }
  if (hit.clicked && day.look == AttendanceDayLook::kToday && can_claim) {
    action.claim = true;
  }
  if (hit.right_clicked && !day.rewards.empty()) {
    action.describe_item_id = day.rewards.front().item.item_id;
  }
}

// Une semaine par rang ; le palier, dernier jour de la semaine, prend deux
// places. Rend la hauteur prise.
[[nodiscard]] float DrawGrid(const Painter& p, const AttendanceView& view, float y,
                             AttendanceWindowAction& action) {
  float x = kPad;
  float row_y = y;
  int column = 0;
  for (const AttendanceDayView& day : view.days) {
    const float w = day.milestone ? kMilestoneWidth : kCellWidth;
    DrawCell(p, day, x, row_y, w, view.can_claim, action);
    x += w + kCellGap;
    if (++column == kDaysPerWeek) {
      column = 0;
      x = kPad;
      row_y += kCellHeight + kCellGap;
    }
  }
  if (column != 0) {
    row_y += kCellHeight + kCellGap;
  }
  return row_y - y;
}

// ── LE PIED ─────────────────────────────────────────────────────────────────

void DrawFooter(const Painter& p, const AttendanceView& view, float y) {
  const Palette& c = p.colors();
  // LA RÈGLE, dans la bulle d'un « ? » : elle ne prend pas la place du calendrier.
  const float cx = kPad + kHelpRadius;
  const float cy = y + kFooterHeight * kHalf;
  p.into()->AddCircle(p.At(cx, cy), kHelpRadius * p.scale(), c.quiet, 0, kBorder * p.scale());
  p.Text(cx - p.TextWidth("?", kTextSmall) * kHalf, cy - kTextSmall * kHalf, "?", kTextSmall,
         c.quiet);
  const Painter::Hit hit =
      p.Zone("##rules", cx - kHelpRadius, cy - kHelpRadius, 2.0F * kHelpRadius, 2.0F * kHelpRadius);
  // ⚠ REPLIÉE À LA LARGEUR DES BULLES DU JEU : un `TextWrapped` dans une bulle
  // sans largeur la repliait à un caractère par ligne.
  if (hit.hovered) {
    SkinTooltipFormat("%s", core::Tr("Un cycle dure 28 jours à partir de la première réclamation. "
                                     "Chaque réclamation donne le jour suivant ; un jour manqué "
                                     "est perdu. Le site permet de réclamer sans se connecter, "
                                     "quelques fois par cycle."));
  }
  const float text_x = kPad + 2.0F * kHelpRadius + kGap;
  const float text_y = cy - kTextSmall * kHalf;
  // EN APERÇU, le mot « fermée » du serveur ne dit rien de plus que l'en-tête.
  if (!view.notice.empty() && !view.preview) {
    p.Text(text_x, text_y, view.notice, kTextSmall, view.notice_good ? c.green : c.red);
  } else if (!view.preview && view.reachable_days < view.cycle_length) {
    p.Text(text_x, text_y,
           core::Printed(core::Tr("Jours manqués : au plus %d récompenses dans ce cycle"),
                         view.reachable_days),
           kTextSmall, c.red);
  }
}

// FERMÉE SANS APERÇU, ou en attente : un mot, et ce que le site a réclamé, qui
// reste dû et se récupère même présence fermée.
[[nodiscard]] AttendanceWindowAction DrawQuiet(const AttendanceView& view, const Palette& c) {
  AttendanceWindowAction action;
  SayColored(c.quiet, view.known ? core::Tr("La présence n'est pas ouverte sur ce serveur.")
                                 : core::Tr("En attente du serveur…"));
  if (view.web_pending > 0) {
    ImGui::BeginDisabled(!view.can_collect);
    const std::string collect = core::Printed(core::Tr("Récupérer (%d)"), view.web_pending);
    action.collect = ImGui::Button(collect.c_str()) && view.can_collect;
    ImGui::EndDisabled();
  }
  return action;
}

}  // namespace

AttendanceHero AttendanceHeroOf(const AttendanceView& view) {
  AttendanceHero hero;
  if (view.preview) {
    hero.mode = AttendanceHeroMode::kPreview;
    hero.day = view.days.empty() ? 0 : view.days.front().day;
  } else {
    const int next = view.claimed_days + 1;
    if (next > view.reachable_days || next > view.cycle_length) {
      hero.mode = AttendanceHeroMode::kComplete;
    } else if (view.claimed_today) {
      hero.mode = AttendanceHeroMode::kTomorrow;
      hero.day = next;
    } else {
      hero.mode = view.waiting ? AttendanceHeroMode::kWaiting : AttendanceHeroMode::kClaim;
      hero.day = next;
    }
  }
  // LE PROCHAIN PALIER après le jour montré, s'il est encore atteignable.
  const int from = hero.day == 0 ? view.claimed_days : hero.day;
  const int limit = view.preview ? view.cycle_length : view.reachable_days;
  const int taken = view.preview ? 0 : view.claimed_days;
  for (const AttendanceDayView& day : view.days) {
    if (day.milestone && day.day > from && day.day <= limit) {
      hero.next_milestone = day.day;
      hero.claims_to_milestone = day.day - taken;
      break;
    }
  }
  return hero;
}

AttendanceWindowAction DrawAttendanceWindow(AttendanceWindowState& state,
                                            const AttendanceView& view, const SkinArt& art) {
  AttendanceWindowAction action;
  if (!state.open) {
    return action;
  }
  const ImGuiViewport* screen = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(screen->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(kHalf, kHalf));
  // 🔴 LA LARGEUR SE POSE : un dessin à positions fixes ne fait pas grandir la
  // fenêtre habillée, qui restait étroite et coupait le calendrier. La hauteur
  // suit le contenu.
  const bool drawn = view.known && (!view.closed || view.preview);
  if (drawn) {
    ImGui::SetNextWindowSize(
        ImVec2(kWidth * Scale() + 2.0F * ImGui::GetStyle().WindowPadding.x, 0.0F),
        ImGuiCond_Always);
  }
  const std::string title = std::string(core::Tr("Présence")) + "###" + kAttendanceWindowId;
  if (!BeginSkinnedWindow(title.c_str(), &state.open, art, SkinnedTitle::kBar,
                          ImGuiWindowFlags_AlwaysAutoResize)) {
    EndSkinnedWindow();
    return action;
  }
  if (!view.known || (view.closed && !view.preview)) {
    action = DrawQuiet(view, PaletteFor(art.look().body));
    EndSkinnedWindow();
    return action;
  }

  const AttendanceHero hero = AttendanceHeroOf(view);
  const Painter p(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(),
                  PaletteFor(art.look().body));
  float y = kPad;
  DrawHeader(p, view, y);
  y += kHeaderHeight;
  DrawTrack(p, view, y);
  y += kTrackHeight;
  const HeroAnswer answer = DrawHero(p, view, hero, y);
  y += kHeroHeight + kGap;
  y += DrawStrips(p, view, hero, y);
  y += kGap * kHalf;
  y += DrawGrid(p, view, y, action);
  DrawFooter(p, view, y);
  y += kFooterHeight + kPad;
  // LA PLACE DU DESSIN, que la fenêtre épouse.
  ImGui::SetCursorScreenPos(p.At(0.0F, 0.0F));
  ImGui::Dummy(ImVec2(kWidth * p.scale(), y * p.scale()));

  action.claim = (action.claim || answer.claim) && view.can_claim;
  action.collect = answer.collect && view.can_collect;
  EndSkinnedWindow();
  return action;
}

}  // namespace ro::ui
