// La jauge d'avancée d'un parcours. Voir l'en-tête.

#include "quest_chain_gauge.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_tooltip.h"

#include "quest_window_parts.h"

namespace ro::ui::quest_window {
namespace {
// L'anneau se remplit dans le sens des aiguilles d'une montre depuis midi.
constexpr float kGaugeRadius = kChainGaugeSide * 0.5F;
constexpr float kGaugeStroke = 3.0F;
constexpr int kGaugeSegments = 40;
// Le compte s'écrit dans l'anneau s'il y tient, à cette marge du trait.
constexpr float kGaugeTextMargin = 1.0F;
// La coche d'un parcours achevé, en part du rayon : ses trois points.
constexpr float kCheckLeftX = -0.42F;
constexpr float kCheckLeftY = 0.02F;
constexpr float kCheckLowX = -0.12F;
constexpr float kCheckLowY = 0.32F;
constexpr float kCheckRightX = 0.44F;
constexpr float kCheckRightY = -0.30F;
constexpr float kCheckStroke = 2.5F;
// Le compte d'un parcours pas encore commencé, plus discret.
constexpr ImU32 kGaugeIdleInk = IM_COL32(0x8A, 0x96, 0xAE, 0xFF);
constexpr std::size_t kCountBytes = 32;

}  // namespace

void PaintChainGauge(const Painter& paint, float left, float top, const QuestChainTally& tally) {
  const float centre_x = left + kGaugeRadius;
  const float centre_y = top + kGaugeRadius;
  const bool all_done = tally.total > 0 && tally.done == tally.total;
  const quest_paint::BarColors colors = PaperBar(all_done ? kProgressBarDone : kProgressBar);
  const float scale = paint.scale();
  const ImVec2 centre = paint.At(centre_x, centre_y);
  const float radius = (kGaugeRadius - kGaugeStroke * 0.5F) * scale;
  ImDrawList* const into = paint.into();
  into->AddCircle(centre, radius, colors.background, kGaugeSegments, kGaugeStroke * scale);
  const float fraction =
      tally.total == 0 ? 0.0F : static_cast<float>(tally.done) / static_cast<float>(tally.total);
  if (fraction > 0.0F) {
    const float start = -std::numbers::pi_v<float> * 0.5F;
    const float sweep = 2.0F * std::numbers::pi_v<float> * std::min(fraction, 1.0F);
    const int segments = std::max(1, static_cast<int>(std::ceil(kGaugeSegments * fraction)));
    into->PathArcTo(centre, radius, start, start + sweep, segments);
    into->PathStroke(colors.fill, ImDrawFlags_None, kGaugeStroke * scale);
  }
  if (all_done) {
    const auto at = [&](float across, float down) {
      return ImVec2(centre.x + across * kGaugeRadius * scale,
                    centre.y + down * kGaugeRadius * scale);
    };
    into->PathLineTo(at(kCheckLeftX, kCheckLeftY));
    into->PathLineTo(at(kCheckLowX, kCheckLowY));
    into->PathLineTo(at(kCheckRightX, kCheckRightY));
    into->PathStroke(colors.fill, ImDrawFlags_None, kCheckStroke * scale);
    return;
  }
  // LE COMPTE ENTIER s'il tient dans l'anneau, sinon les seules étapes faites.
  const float room = 2.0F * (kGaugeRadius - kGaugeStroke - kGaugeTextMargin);
  std::array<char, kCountBytes> count{};
  std::snprintf(count.data(), count.size(), "%zu/%zu", tally.done, tally.total);
  if (paint.TextWidth(count.data(), kPillTextSize, true) > room) {
    std::snprintf(count.data(), count.size(), "%zu", tally.done);
  }
  const ImU32 ink = tally.started || tally.done > 0 ? colors.fill : PaperInk(kGaugeIdleInk);
  const float text_width = paint.TextWidth(count.data(), kPillTextSize, true);
  const float text_height = paint.TextHeight(kPillTextSize);
  paint.Text(std::round(centre_x - text_width * 0.5F), std::round(centre_y - text_height * 0.5F),
             count.data(), kPillTextSize, ink, true);
}

void ChainGaugeTooltip(const QuestChainTally& tally) {
  if (tally.total > 0 && tally.done == tally.total) {
    SkinTooltip(core::Tr("Parcours achevé : bravo !"));
    return;
  }
  SkinTooltipFormat(core::Tr("%zu / %zu étapes achevées"), tally.done, tally.total);
}

}  // namespace ro::ui::quest_window
