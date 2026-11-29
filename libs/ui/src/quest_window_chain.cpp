// Le parcours d'une affiche recommandée, en plan de métro. Voir
// `quest_window_parts.h`.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/chat_link_offer.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_widgets.h"

#include "quest_window_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui::quest_window {
namespace {

// ── LES MESURES, EN PIXELS D'ART ────────────────────────────────────────────

// La gouttière d'une ligne : le rail, puis les stations d'un arrêt partagé,
// décalées sur leur embranchement ; le texte commence après.
// Où monte une étape qu'un lien désigne : à cette fraction de la hauteur du
// détail, depuis le haut.
constexpr float kLinkedStepScrollRatio = 0.15F;
constexpr float kRailX = 11.0F;
constexpr float kBranchX = 24.0F;
constexpr float kGutter = 38.0F;
constexpr float kRailWidth = 4.0F;
constexpr float kBranchWidth = 2.0F;
// Une station : son rayon, l'épaisseur de son anneau, et le battement de celle
// qui est en cours.
constexpr float kDotRadius = 6.0F;
constexpr float kRingWidth = 2.0F;
constexpr float kLockedRingWidth = 1.0F;
constexpr float kInnerDotShare = 0.45F;
constexpr float kPulseGap = 1.0F;
constexpr float kPulseSpan = 3.0F;
constexpr float kPulseShade = 0.6F;
constexpr double kPulseRadiansPerSecond = 3.0;
// La coche d'une station achevée, en parts de son rayon.
constexpr std::array<ImVec2, 3> kTick = {ImVec2(-0.45F, 0.0F), ImVec2(-0.1F, 0.35F),
                                         ImVec2(0.45F, -0.35F)};
constexpr float kTickWidth = 1.6F;
// Une ligne de station : son air au-dessus et au-dessous du texte, l'écart
// entre ses pièces, et l'arrondi de son surlignage.
constexpr float kRowPadding = 3.0F;
constexpr float kRowPieceGap = 6.0F;
constexpr float kRowRounding = 3.0F;
// La pastille d'une correspondance : un petit disque à la couleur de l'autre
// ligne.
constexpr float kConnectionRadius = 3.5F;
constexpr float kConnectionGap = 3.0F;
// L'en-tête d'une ligne : la pastille de sa couleur.
constexpr float kSwatchWidth = 16.0F;
constexpr float kSwatchHeight = 4.0F;
constexpr float kSwatchGap = 6.0F;
// La légende.
constexpr float kLegendDotRadius = 4.5F;
constexpr float kLegendDotGap = 4.0F;
constexpr float kLegendEntryGap = 10.0F;
// La carte « à faire maintenant », et celle d'une étape dépliée.
constexpr float kCardPadding = 6.0F;
constexpr float kCardRounding = 4.0F;
constexpr float kCardBorder = 1.5F;
constexpr float kCardAccent = 3.0F;
constexpr float kCardAccentGap = 4.0F;
// La barre d'avancée du parcours.
constexpr float kProgressBarHeight = 6.0F;
// La part de la couleur d'une ligne sur le papier, là où le joueur n'est pas
// encore passé.
constexpr float kPaleShare = 0.3F;

// ── LA PALETTE ──────────────────────────────────────────────────────────────

// Une étape que la souris éclaire : celle survolée, ce qu'elle demande, ce
// qu'elle ouvre.
constexpr ImU32 kLitFill = IM_COL32(0xFF, 0xF0, 0xC0, 0xFF);
// L'étape dépliée.
constexpr ImU32 kOpenFill = IM_COL32(0xEC, 0xF1, 0xFA, 0xFF);
// La carte « à faire maintenant », et la légende.
constexpr ImU32 kSuggestInk = IM_COL32(0x2F, 0x5F, 0xB8, 0xFF);
// L'anneau d'une étape qu'on ne peut pas encore commencer.
constexpr ImU32 kLockedRing = IM_COL32(0xA8, 0xAE, 0xBA, 0xFF);
// La pastille d'épisode.
constexpr ImU32 kEpisodeFill = IM_COL32(0xE4, 0xE7, 0xEE, 0xFF);

constexpr std::size_t kLineBytes = 256;

[[nodiscard]] ImU32 RgbColor(std::uint32_t rgb) {
  constexpr int kRedShift = 16;
  constexpr int kGreenShift = 8;
  constexpr std::uint32_t kChannel = 0xFF;
  return IM_COL32((rgb >> kRedShift) & kChannel, (rgb >> kGreenShift) & kChannel, rgb & kChannel,
                  kChannel);
}

// `share` de `to` sur `from`, canal par canal.
[[nodiscard]] ImU32 Mix(ImU32 from, ImU32 to, float share) {
  const ImVec4 a = ImGui::ColorConvertU32ToFloat4(from);
  const ImVec4 b = ImGui::ColorConvertU32ToFloat4(to);
  return ImGui::ColorConvertFloat4ToU32(ImVec4(a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share,
                                               a.z + (b.z - a.z) * share, 1.0F));
}

[[nodiscard]] bool Started(QuestStepLook look) {
  return look == QuestStepLook::kDone || look == QuestStepLook::kInProgress;
}

// ── UNE STATION ─────────────────────────────────────────────────────────────

// LA STATION, à la couleur de sa ligne : pleine et cochée, achevée ; un anneau
// qui bat autour d'un cœur plein, en cours ; un anneau, disponible ; un anneau
// gris, pas encore.
void PaintStation(ImDrawList* into, ImVec2 center, float radius, QuestStepLook look, ImU32 color) {
  const ImU32 paper = Paper();
  switch (look) {
    case QuestStepLook::kDone: {
      into->AddCircleFilled(center, radius, color);
      std::array<ImVec2, kTick.size()> tick{};
      for (std::size_t at = 0; at < kTick.size(); ++at) {
        tick[at] = ImVec2(center.x + kTick[at].x * radius, center.y + kTick[at].y * radius);
      }
      into->AddPolyline(tick.data(), static_cast<int>(tick.size()), paper, ImDrawFlags_None,
                        Px(kTickWidth));
      return;
    }
    case QuestStepLook::kInProgress: {
      const float beat =
          0.5F + 0.5F * static_cast<float>(std::sin(ImGui::GetTime() * kPulseRadiansPerSecond));
      into->AddCircle(center, radius + Px(kPulseGap) + beat * Px(kPulseSpan),
                      Mix(paper, color, kPulseShade * (1.0F - beat)), 0, Px(kLockedRingWidth));
      into->AddCircleFilled(center, radius, paper);
      into->AddCircle(center, radius - Px(kRingWidth) * 0.5F, color, 0, Px(kRingWidth));
      into->AddCircleFilled(center, radius * kInnerDotShare, color);
      return;
    }
    case QuestStepLook::kOpen:
      into->AddCircleFilled(center, radius, paper);
      into->AddCircle(center, radius - Px(kRingWidth) * 0.5F, color, 0, Px(kRingWidth));
      return;
    case QuestStepLook::kLocked:
      into->AddCircleFilled(center, radius, paper);
      into->AddCircle(center, radius - Px(kLockedRingWidth) * 0.5F, PaperColor(kLockedRing), 0,
                      Px(kLockedRingWidth));
      return;
  }
}

struct LookWords {
  const char* label = "";
  ImU32 ink = 0;
};

[[nodiscard]] LookWords WordsOf(QuestStepLook look) {
  switch (look) {
    case QuestStepLook::kDone:
      return {core::Tr("Achevée"), ToneInk(SkinTone::kGood)};
    case QuestStepLook::kInProgress:
      return {core::Tr("En cours"), PaperInk(kSuggestInk)};
    case QuestStepLook::kOpen:
      return {core::Tr("Disponible"), BodyInk()};
    case QuestStepLook::kLocked:
      return {core::Tr("Pas encore"), FaintInk()};
  }
  return {};
}

// ── CE QUE LA SOURIS ÉCLAIRE ────────────────────────────────────────────────

[[nodiscard]] std::vector<bool> LitSteps(const QuestChainView& chain, std::string_view hovered) {
  std::vector<bool> lit(chain.steps.size(), false);
  if (hovered.empty()) {
    return lit;
  }
  const auto found = std::ranges::find(chain.steps, hovered, &QuestChainStepView::key);
  if (found == chain.steps.end()) {
    return lit;
  }
  const auto rank = static_cast<std::size_t>(found - chain.steps.begin());
  lit[rank] = true;
  const auto lights = [&](std::span<const std::size_t> ranks) {
    for (const std::size_t before : ranks) {
      if (before < lit.size()) {
        lit[before] = true;
      }
    }
  };
  lights(found->after);
  lights(found->after_started);
  for (std::size_t other = 0; other < chain.steps.size(); ++other) {
    if (std::ranges::contains(chain.steps[other].after, rank) ||
        std::ranges::contains(chain.steps[other].after_started, rank)) {
      lit[other] = true;
    }
  }
  return lit;
}

// LES CORRESPONDANCES D'UNE ÉTAPE : ce qu'elle demande sur d'autres lignes. Le
// premier arrêt d'une ligne n'en a pas : son en-tête dit d'où elle part.
[[nodiscard]] std::vector<std::size_t> ConnectionsOf(const QuestChainView& chain, std::size_t rank,
                                                     bool first_stop) {
  std::vector<std::size_t> connections;
  if (first_stop || rank >= chain.line_of_step.size()) {
    return connections;
  }
  const std::size_t own_line = chain.line_of_step[rank];
  for (const std::span<const std::size_t> ranks :
       {chain.steps[rank].after, chain.steps[rank].after_started}) {
    for (const std::size_t before : ranks) {
      if (before < chain.line_of_step.size() && chain.line_of_step[before] != own_line) {
        connections.push_back(before);
      }
    }
  }
  return connections;
}

// ── LE HAUT DU PARCOURS ─────────────────────────────────────────────────────

void DrawProgress(const QuestChainView& chain) {
  std::array<char, kLineBytes> line{};
  std::snprintf(line.data(), line.size(), core::Tr("%zu / %zu étapes achevées"), chain.done,
                chain.total);
  ColoredParagraph(FaintInk(), line.data());
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const Painter paint(ImGui::GetWindowDrawList(), corner, Scale());
  const bool all_done = chain.total > 0 && chain.done == chain.total;
  quest_paint::PaintBar(
      paint, 0.0F, 0.0F, width / Scale(), kProgressBarHeight,
      chain.total == 0 ? 0.0F : static_cast<float>(chain.done) / static_cast<float>(chain.total),
      PaperBar(all_done ? kProgressBarDone : kProgressBar));
  ImGui::Dummy(ImVec2(width, Px(kProgressBarHeight + kBlockGap)));
}

// L'ÉTAPE À FAIRE MAINTENANT : la première suggestion, dans une carte bordée,
// avec son PNJ et de quoi la déplier.
// LES PNJ DE L'ÉTAPE : le premier, puis les autres qui la font aussi avancer ;
// ou le fait qu'aucun n'est nommé à ce point.
void DrawStepNpcs(const QuestChainStepView& step, bool staff_tools, const SkinArt& skin,
                  QuestWindowAction& action) {
  if (step.npc_unknown) {
    ColoredParagraph(FaintInk(), core::Tr("Aucun PNJ connu à ce point de l'étape : les scripts "
                                          "du serveur n'en nomment pas."));
    return;
  }
  DrawNpc(step.npc, staff_tools, skin, action);
  if (step.other_npcs.empty()) {
    return;
  }
  ColoredParagraph(FaintInk(), core::Tr("Ou aussi :"));
  for (std::size_t rank = 0; rank < step.other_npcs.size(); ++rank) {
    ImGui::PushID(static_cast<int>(rank));
    DrawNpc(step.other_npcs[rank], staff_tools, skin, action);
    ImGui::PopID();
  }
}

// OÙ L'ON EN EST dans une étape en cours : son rang, puis la quête elle-même.
void DrawStepProgress(const QuestChainStepView& step) {
  if (step.current_rank == 0) {
    return;
  }
  std::array<char, kLineBytes> line{};
  std::snprintf(line.data(), line.size(), core::Tr("Quête %zu sur %zu"), step.current_rank,
                step.quest_count);
  ColoredParagraph(FaintInk(), line.data());
  if (!step.current_title.empty()) {
    BoldText(step.current_title, PaperInk(kDetailTitleText), 0.0F);
  }
  if (!step.current_summary.empty()) {
    ColoredParagraph(FaintInk(), step.current_summary);
  }
}

// POUR LE STAFF : la variable qui suit l'étape, sa valeur et sa plage.
void DrawStepVariable(const QuestChainStepView& step, bool staff_tools) {
  if (!staff_tools || step.variable.empty()) {
    return;
  }
  const std::string value =
      step.variable_value.has_value() ? std::to_string(*step.variable_value) : std::string("?");
  std::array<char, kLineBytes> line{};
  std::snprintf(line.data(), line.size(), core::Tr("%s = %s — commencée à %d, achevée à %d"),
                Owned(step.variable).c_str(), value.c_str(), step.started_at, step.done_at);
  ColoredParagraph(FaintInk(), line.data());
}

void DrawSuggestion(QuestWindowState& state, const QuestChainView& chain, bool staff_tools,
                    const SkinArt& skin, QuestWindowAction& action) {
  // LES ANNEXES qui restent n'empêchent pas un parcours d'être achevé.
  if (chain.total > 0 && chain.done == chain.total) {
    ColoredParagraph(ToneInk(SkinTone::kGood), core::Tr("Parcours achevé : bravo !"));
  }
  if (chain.suggestions.empty()) {
    return;
  }
  const QuestChainStepView& step = chain.steps[chain.suggestions.front()];
  const float card_left = ImGui::GetCursorScreenPos().x;
  const float card_width = ImGui::GetContentRegionAvail().x;
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  ImGui::Indent(Px(kCardPadding));
  ImGui::BeginGroup();
  ImGui::Dummy(ImVec2(0.0F, Px(kCardPadding)));
  ColoredParagraph(PaperInk(kSuggestInk), step.look == QuestStepLook::kInProgress
                                              ? core::Tr("Continuer")
                                          : step.side ? core::Tr("Histoire annexe à faire")
                                                      : core::Tr("À faire maintenant"));
  BoldText(step.title, PaperInk(kDetailTitleText), 0.0F);
  if (!step.episode.empty()) {
    ImGui::SameLine();
    ColoredParagraph(FaintInk(), step.episode);
  }
  DrawStepProgress(step);
  DrawStepNpcs(step, staff_tools, skin, action);
  if (step.journal_quest_id != 0) {
    if (SkinSmallButton(core::Tr("Ouvrir dans le journal"), skin)) {
      action.open_quest = step.journal_quest_id;
    }
    ImGui::SameLine();
  }
  if (SkinSmallButton(core::Tr("Voir l'étape"), skin)) {
    state.chain_step_open = Owned(step.key);
    state.scroll_to_chain_step = true;
  }
  const std::size_t others = chain.suggestions.size() - 1;
  if (others == 1) {
    ColoredParagraph(FaintInk(), core::Tr("Et une autre étape possible."));
  } else if (others > 1) {
    std::array<char, kLineBytes> line{};
    std::snprintf(line.data(), line.size(), core::Tr("Et %zu autres étapes possibles."), others);
    ColoredParagraph(FaintInk(), line.data());
  }
  ImGui::Dummy(ImVec2(0.0F, Px(kCardPadding)));
  ImGui::EndGroup();
  ImGui::Unindent(Px(kCardPadding));
  const float top = ImGui::GetItemRectMin().y;
  const float bottom = ImGui::GetItemRectMax().y;
  ImGui::GetWindowDrawList()->AddRect(
      ImVec2(card_left, top), ImVec2(card_left + card_width, bottom), PaperColor(kSuggestInk),
      Px(kCardRounding), 0, Px(kCardBorder));
}

// LA LÉGENDE : les quatre stations et ce qu'elles veulent dire.
void DrawLegend() {
  constexpr std::array<QuestStepLook, 4> kLooks = {QuestStepLook::kDone, QuestStepLook::kInProgress,
                                                   QuestStepLook::kOpen, QuestStepLook::kLocked};
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  const float height = ImGui::GetTextLineHeight();
  const float radius = Px(kLegendDotRadius);
  for (std::size_t at = 0; at < kLooks.size(); ++at) {
    if (at > 0) {
      ImGui::SameLine(0.0F, Px(kLegendEntryGap));
    }
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    PaintStation(ImGui::GetWindowDrawList(), ImVec2(corner.x + radius, corner.y + height * 0.5F),
                 radius, kLooks[at], PaperColor(kSuggestInk));
    ImGui::Dummy(ImVec2(2.0F * radius + Px(kLegendDotGap), height));
    ImGui::SameLine(0.0F, 0.0F);
    ColoredText(FaintInk(), WordsOf(kLooks[at]).label);
  }
  ColoredParagraph(FaintInk(), core::Tr("Cliquez sur une étape pour la déplier ; survolez-la pour "
                                        "voir ce qu'elle demande et ce qu'elle ouvre ; Maj+clic "
                                        "pour la lier dans le chat."));
}

// ── UNE ÉTAPE DÉPLIÉE ───────────────────────────────────────────────────────

// DES ÉTAPES NOMMÉES, chacune sa petite station : un clic déplie celle-ci, et
// ouvre d'abord son affiche quand ce parcours l'emprunte à une autre.
// `started` : une étape commencée compte comme faite.
void DrawStepList(QuestWindowState& state, const QuestChainView& chain,
                  std::span<const std::size_t> ranks, bool started, QuestWindowAction& action) {
  const float height = ImGui::GetTextLineHeight();
  const float radius = Px(kLegendDotRadius);
  for (const std::size_t rank : ranks) {
    if (rank >= chain.steps.size()) {
      continue;
    }
    const QuestChainStepView& step = chain.steps[rank];
    const bool met = started ? Started(step.look) : step.look == QuestStepLook::kDone;
    const ImU32 color =
        rank < chain.line_of_step.size() && chain.line_of_step[rank] < chain.lines.size()
            ? PaperColor(RgbColor(chain.lines[chain.line_of_step[rank]].color_rgb))
            : PaperColor(kSuggestInk);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    PaintStation(ImGui::GetWindowDrawList(), ImVec2(corner.x + radius, corner.y + height * 0.5F),
                 radius, step.look, color);
    ImGui::Dummy(ImVec2(2.0F * radius + Px(kLegendDotGap), height));
    ImGui::SameLine(0.0F, 0.0F);
    ColoredText(met ? ImGui::ColorConvertU32ToFloat4(ToneInk(SkinTone::kGood))
                    : ImGui::GetStyleColorVec4(ImGuiCol_TextLink),
                step.title);
    const bool hovered = ImGui::IsItemHovered();
    DecorateLink(hovered);
    if (step.home_entry_id != 0 && !step.episode.empty()) {
      ImGui::SameLine();
      ColoredText(FaintInk(), step.episode);
    }
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
      state.chain_step_open = Owned(step.key);
      if (step.home_entry_id != 0) {
        state.selected_recommended = step.home_entry_id;
        state.scroll_to_chain_step = true;
        action.read_recommended = step.home_entry_id;
      }
    }
  }
}

// « VOIR DANS L'ATLAS » : la fiche où l'on en est ; quand l'étape en traverse
// plusieurs, un clic droit les propose toutes.
void DrawAtlasLinks(std::span<const QuestAtlasLinkView> links, const SkinArt& skin,
                    QuestWindowAction& action) {
  const auto open = [&action](const QuestAtlasLinkView& link) {
    action.open_atlas = link.first_quest_id;
    action.open_atlas_step = link.step_quest_id;
  };
  if (SkinSmallButton(core::Tr("Voir dans l'atlas"), skin)) {
    open(links.front());
  }
  SkinTooltip(links.size() > 1
                  ? core::Tr("La fiche de l'atlas où vous en êtes ; clic droit : toutes celles "
                             "que l'étape traverse.")
                  : core::Tr("La fiche de l'atlas qui compte les quêtes de cette étape."));
  if (links.size() > 1 && BeginSkinPopupContextItem("##fiches_atlas")) {
    ImGui::TextDisabled("%s", core::Tr("Ses fiches dans l'atlas"));
    ImGui::Separator();
    for (const QuestAtlasLinkView& link : links) {
      ImGui::PushID(static_cast<int>(link.first_quest_id));
      const std::string label =
          link.title.empty() ? std::to_string(link.first_quest_id) : std::string(link.title);
      if (ImGui::Selectable(label.c_str())) {
        open(link);
      }
      ImGui::PopID();
    }
    EndSkinPopup();
  }
}

void DrawStepCard(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
                  const QuestChainStepView& step, ImU32 color, bool staff_tools,
                  const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests) {
  ImGui::Indent(Px(kGutter));
  ImGui::BeginGroup();
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  if (!step.hint.empty()) {
    DrawMarkedLines("##etape_texte", step.hint, action, requests);
  }
  std::array<char, kLineBytes> line{};
  if (!step.after.empty()) {
    if (step.after_needed < step.after.size()) {
      std::snprintf(line.data(), line.size(), core::Tr("Demande au moins %zu de ces étapes :"),
                    step.after_needed);
      ColoredParagraph(FaintInk(), line.data());
    } else {
      ColoredParagraph(FaintInk(), core::Tr("Demande :"));
    }
    DrawStepList(state, chain, step.after, false, action);
  }
  if (!step.after_started.empty()) {
    ColoredParagraph(FaintInk(), core::Tr("Demande d'avoir commencé :"));
    DrawStepList(state, chain, step.after_started, true, action);
  }
  if (step.base_level > 0) {
    std::snprintf(line.data(), line.size(), core::Tr("Niveau de base %d ou plus"), step.base_level);
    ColoredParagraph(step.level_short ? ToneInk(SkinTone::kBad) : FaintInk(), line.data());
  }
  if (!step.proof.empty()) {
    ColoredParagraph(FaintInk(), step.proof);
  }
  if (step.side) {
    ColoredParagraph(FaintInk(), core::Tr("Histoire annexe : le jeu ne la demande pas pour "
                                          "continuer, et elle ne compte pas dans l'avancée."));
  }
  DrawStepProgress(step);
  DrawStepNpcs(step, staff_tools, skin, action);
  DrawStepVariable(step, staff_tools);
  bool buttons = false;
  if (step.journal_quest_id != 0) {
    if (SkinSmallButton(core::Tr("Ouvrir dans le journal"), skin)) {
      action.open_quest = step.journal_quest_id;
    }
    buttons = true;
  }
  if (!step.atlas.empty()) {
    if (buttons) {
      ImGui::SameLine();
    }
    DrawAtlasLinks(step.atlas, skin, action);
    buttons = true;
  }
  // UNE ÉTAPE À FAIRE SE SUIT dans le panneau, comme une quête du journal.
  if (step.look != QuestStepLook::kDone && step.home_entry_id == 0) {
    if (buttons) {
      ImGui::SameLine();
    }
    if (SkinSmallButton(step.tracked ? core::Tr("Ne plus suivre") : core::Tr("Suivre"), skin)) {
      action.chain_track = QuestChainMark{
          .entry_id = entry_id, .step_key = Owned(step.key), .marked = !step.tracked};
    }
    SkinTooltip(core::Tr("Le panneau de suivi montre l'étape, où vous en êtes et le PNJ à voir."));
    buttons = true;
  }
  if (step.markable) {
    if (buttons) {
      ImGui::SameLine();
    }
    if (SkinSmallButton(
            step.marked ? core::Tr("Retirer ma marque") : core::Tr("Je l'ai déjà faite"), skin)) {
      action.chain_mark =
          QuestChainMark{.entry_id = entry_id, .step_key = Owned(step.key), .marked = !step.marked};
    }
    SkinTooltip(
        core::Tr("Le serveur ne garde pas toujours trace d'une étape faite autrement : "
                 "marquez-la, et le parcours en tiendra compte."));
  }
  ImGui::Dummy(ImVec2(0.0F, Px(kBlockGap)));
  ImGui::EndGroup();
  ImGui::Unindent(Px(kGutter));
  // LE LISERÉ de la carte, à la couleur de sa ligne, dans la gouttière : il ne
  // couvre aucun texte.
  const ImVec2 from = ImGui::GetItemRectMin();
  const ImVec2 to = ImGui::GetItemRectMax();
  ImGui::GetWindowDrawList()->AddRectFilled(
      ImVec2(from.x - Px(kCardAccentGap + kCardAccent), from.y),
      ImVec2(from.x - Px(kCardAccentGap), to.y), color);
}

// ── UNE LIGNE ───────────────────────────────────────────────────────────────

// LE RAIL tel que la station précédente l'a laissé.
struct Rail {
  bool started = false;
  float previous_y = 0.0F;
  // La station précédente était sur le rail, et non sur un embranchement.
  bool previous_on_rail = false;
  bool previous_done = false;
};

struct LineInk {
  ImU32 color = 0;
  ImU32 pale = 0;
};

void DrawStation(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
                 std::size_t rank, const LineInk& ink, bool shared, bool first_stop,
                 const std::vector<bool>& lit, Rail& rail, bool staff_tools, const SkinArt& skin,
                 QuestWindowAction& action, PaneRequests& requests) {
  const QuestChainStepView& step = chain.steps[rank];
  ImGui::PushID(static_cast<int>(rank));
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float row_height =
      std::max(ImGui::GetTextLineHeight() + 2.0F * Px(kRowPadding), 2.0F * Px(kDotRadius + 1.0F));
  const bool open = state.chain_step_open == step.key;
  const bool pressed = ImGui::InvisibleButton("##etape", ImVec2(width, row_height));
  // ⚠ LE MAJ+CLIC PREND LE LIEN SANS REPLIER : l'étape reste comme le joueur
  // la regardait.
  if (OfferChatLink(true)) {
    action.share = QuestShareAsk{.entry_id = entry_id, .step_key = Owned(step.key)};
  } else if (pressed && !ImGui::GetIO().KeyShift) {
    state.chain_step_open = open ? std::string() : Owned(step.key);
  }
  if (RowMenuAsked()) {
    state.row_menu =
        QuestRowMenu{.armed = true,
                     .target = QuestShareAsk{.entry_id = entry_id, .step_key = Owned(step.key)},
                     .label = Owned(step.title),
                     .place = NpcPlace(step.npc)};
  }
  // L'ÉTAPE DÉSIGNÉE MONTE PRÈS DU HAUT : sa fiche, dépliée dessous, reste en vue.
  if (open && state.scroll_to_chain_step) {
    ImGui::SetScrollFromPosY(ImGui::GetItemRectMin().y - ImGui::GetWindowPos().y,
                             kLinkedStepScrollRatio);
    state.scroll_to_chain_step = false;
  }
  const bool hovered = ImGui::IsItemHovered();
  if (hovered) {
    state.chain_step_hovered = Owned(step.key);
  }
  ImDrawList* const into = ImGui::GetWindowDrawList();
  if (lit[rank] || open) {
    into->AddRectFilled(corner, ImVec2(corner.x + width, corner.y + row_height),
                        PaperColor(lit[rank] ? kLitFill : kOpenFill), Px(kRowRounding));
  }
  const float middle = corner.y + std::floor(row_height * 0.5F);
  const float rail_x = corner.x + Px(kRailX);
  const float dot_x = corner.x + Px(shared ? kBranchX : kRailX);
  const float radius = Px(kDotRadius);
  // LE RAIL DEPUIS LA STATION PRÉCÉDENTE, plein là où le joueur est passé.
  if (rail.started) {
    const float from = rail.previous_y + (rail.previous_on_rail ? radius : 0.0F);
    const float to = middle - (shared ? 0.0F : radius);
    if (to > from) {
      into->AddRectFilled(ImVec2(rail_x - Px(kRailWidth) * 0.5F, from),
                          ImVec2(rail_x + Px(kRailWidth) * 0.5F, to),
                          rail.previous_done ? ink.color : ink.pale);
    }
  }
  if (shared) {
    into->AddRectFilled(ImVec2(rail_x, middle - Px(kBranchWidth) * 0.5F),
                        ImVec2(dot_x - radius, middle + Px(kBranchWidth) * 0.5F),
                        step.look == QuestStepLook::kDone ? ink.color : ink.pale);
  }
  PaintStation(into, ImVec2(dot_x, middle), radius, step.look, ink.color);
  rail = Rail{.started = true,
              .previous_y = middle,
              .previous_on_rail = !shared,
              .previous_done = step.look == QuestStepLook::kDone};

  // LE TEXTE : le titre, l'épisode, les correspondances, puis l'état à droite.
  const Painter paint(into, corner, Scale());
  const float size = ImGui::GetFontSize() / Scale();
  const float art_width = width / Scale();
  const float text_top = (row_height / Scale() - paint.TextHeight(size)) * 0.5F;
  const LookWords words = WordsOf(step.look);
  const float label_width = paint.TextWidth(words.label, size);
  paint.Text(art_width - label_width, text_top, words.label, size, words.ink);
  const std::vector<std::size_t> connections = ConnectionsOf(chain, rank, first_stop);
  const std::string_view side_label = step.side ? core::Tr("annexe") : std::string_view();
  const float episode_width =
      (step.episode.empty() ? 0.0F : PillWidth(paint, step.episode, kPillTextSize) + kRowPieceGap) +
      (side_label.empty() ? 0.0F : PillWidth(paint, side_label, kPillTextSize) + kRowPieceGap);
  const float connections_width =
      static_cast<float>(connections.size()) * (2.0F * kConnectionRadius + kConnectionGap);
  const float title_room = art_width - label_width - kRowPieceGap - kGutter - episode_width -
                           connections_width - kRowPieceGap;
  const std::string title = quest_paint::FitToWidth(paint, step.title, size, false, title_room);
  const ImU32 title_ink = step.look == QuestStepLook::kLocked ? FaintInk()
                          : step.look == QuestStepLook::kDone ? BodyInk()
                                                              : PaperInk(kRowTitleText);
  paint.Text(kGutter, text_top, title, size, title_ink);
  float x = kGutter + paint.TextWidth(title, size) + kRowPieceGap;
  const float pill_top =
      text_top + std::trunc((paint.TextHeight(size) - PillHeight(paint, kPillTextSize)) * 0.5F);
  const ImU32 pill_fill = PaperColor(kEpisodeFill);
  for (const std::string_view pill : {step.episode, side_label}) {
    if (!pill.empty()) {
      x += PaintPill(paint, x, pill_top, pill, kPillTextSize, pill_fill,
                     ReadableOn(FaintInk(), pill_fill)) +
           kRowPieceGap;
    }
  }
  std::string connection_names;
  for (const std::size_t before : connections) {
    const std::size_t line = chain.line_of_step[before];
    const ImU32 other = line < chain.lines.size()
                            ? PaperColor(RgbColor(chain.lines[line].color_rgb))
                            : PaperColor(kLockedRing);
    into->AddCircleFilled(paint.At(x + kConnectionRadius, text_top + paint.TextHeight(size) * 0.5F),
                          Px(kConnectionRadius), other);
    x += 2.0F * kConnectionRadius + kConnectionGap;
    if (!connection_names.empty()) {
      connection_names += ", ";
    }
    connection_names += Owned(chain.steps[before].title);
    if (line < chain.lines.size()) {
      connection_names += " (" + Owned(chain.lines[line].title) + ")";
    }
  }
  if (hovered && !connection_names.empty()) {
    SkinTooltipFormat(core::Tr("Correspondance : demande aussi %s."), connection_names.c_str());
  }
  if (open) {
    DrawStepCard(state, entry_id, chain, step, ink.color, staff_tools, skin, action, requests);
  }
  ImGui::PopID();
}

void DrawLine(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
              std::size_t line_rank, const std::vector<bool>& lit, bool staff_tools,
              const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests) {
  const QuestChainLineView& line = chain.lines[line_rank];
  const ImU32 color = PaperColor(RgbColor(line.color_rgb));
  const LineInk inked{.color = color, .pale = Mix(Paper(), color, kPaleShare)};
  ImGui::PushID(static_cast<int>(line_rank));
  ImGui::Dummy(ImVec2(0.0F, Px(kSectionGap)));

  // L'EN-TÊTE : la couleur, le nom, l'avancée à droite.
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float height = ImGui::GetTextLineHeight();
  const float width = ImGui::GetContentRegionAvail().x;
  const float swatch_top = corner.y + std::floor((height - Px(kSwatchHeight)) * 0.5F);
  ImGui::GetWindowDrawList()->AddRectFilled(
      ImVec2(corner.x, swatch_top),
      ImVec2(corner.x + Px(kSwatchWidth), swatch_top + Px(kSwatchHeight)), inked.color);
  ImGui::Dummy(ImVec2(Px(kSwatchWidth + kSwatchGap), height));
  ImGui::SameLine(0.0F, 0.0F);
  BoldText(line.title, PaperInk(kDetailTitleText), 0.0F);
  std::array<char, kLineBytes> count{};
  // UNE LIGNE QUE D'ANNEXES n'a pas d'avancée : elle le dit.
  if (line.total == 0) {
    std::snprintf(count.data(), count.size(), "%s", core::Tr("annexe"));
  } else {
    std::snprintf(count.data(), count.size(), "%zu / %zu", line.done, line.total);
  }
  const float count_width = ImGui::CalcTextSize(count.data()).x;
  // À DROITE DU VOLET, sans jamais mordre sur un nom de ligne long.
  ImGui::SameLine();
  const ImVec2 after_title = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(
      ImVec2(std::max(after_title.x, corner.x + width - count_width), after_title.y));
  ColoredParagraph(
      line.done == line.total && line.total > 0 ? ToneInk(SkinTone::kGood) : FaintInk(),
      count.data());
  if (!line.departs_from.empty()) {
    std::string names;
    for (const std::size_t before : line.departs_from) {
      if (before >= chain.steps.size()) {
        continue;
      }
      if (!names.empty()) {
        names += ", ";
      }
      const QuestChainStepView& departure = chain.steps[before];
      names += Owned(departure.title);
      if (departure.home_entry_id != 0 && !departure.episode.empty()) {
        names += " (" + Owned(departure.episode) + ")";
      }
    }
    std::array<char, kLineBytes> departs{};
    std::snprintf(departs.data(), departs.size(), core::Tr("Part de : %s"), names.c_str());
    ColoredParagraph(FaintInk(), departs.data());
  }

  // LES ARRÊTS, de haut en bas.
  Rail rail;
  for (std::size_t stop = 0; stop < line.stops.size(); ++stop) {
    const std::span<const std::size_t> steps = line.stops[stop];
    const bool shared = steps.size() > 1;
    if (shared) {
      ImGui::Indent(Px(kGutter));
      ColoredParagraph(FaintInk(), core::Tr("Dans l'ordre de votre choix :"));
      ImGui::Unindent(Px(kGutter));
    }
    for (const std::size_t rank : steps) {
      if (rank < chain.steps.size()) {
        DrawStation(state, entry_id, chain, rank, inked, shared, stop == 0, lit, rail, staff_tools,
                    skin, action, requests);
      }
    }
  }
  ImGui::PopID();
}

}  // namespace

void DrawChain(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
               bool staff_tools, const SkinArt& skin, QuestWindowAction& action,
               PaneRequests& requests) {
  ImGui::PushID("##parcours");
  SectionHeading(chain.title.empty() ? core::Tr("Parcours") : Owned(chain.title).c_str());
  DrawProgress(chain);
  // POUR LE STAFF : les variables d'épisode du parcours, telles que le serveur
  // les a dites.
  if (staff_tools && !chain.variables.empty()) {
    ColoredParagraph(FaintInk(), core::Tr("Variables d'épisode :"));
    for (const std::string& variable : chain.variables) {
      ColoredParagraph(FaintInk(), variable);
    }
  }
  DrawSuggestion(state, chain, staff_tools, skin, action);
  DrawLegend();
  // CE QUE LA SOURIS SURVOLAIT À L'IMAGE PRÉCÉDENTE s'éclaire ; le survol de
  // celle-ci se relève en dessinant.
  const std::string hovered = std::exchange(state.chain_step_hovered, std::string());
  const std::vector<bool> lit = LitSteps(chain, hovered);
  for (std::size_t line = 0; line < chain.lines.size(); ++line) {
    DrawLine(state, entry_id, chain, line, lit, staff_tools, skin, action, requests);
  }
  // Servie, ou l'étape n'existe pas dans ce parcours : la demande retombe.
  state.scroll_to_chain_step = false;
  ImGui::PopID();
}

}  // namespace ro::ui::quest_window
