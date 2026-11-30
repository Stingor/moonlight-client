// La fiche d'une étape de parcours : où l'on en est, ses PNJ, ce qu'elle
// demande, et ses boutons. Voir `quest_window_chain_parts.h`.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/skin_palette.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "quest_window_chain_parts.h"
#include "quest_window_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui::quest_window {
namespace {

// Le liseré d'une fiche dépliée, à la couleur de sa ligne, et son écart au
// texte.
constexpr float kCardAccent = 3.0F;
constexpr float kCardAccentGap = 4.0F;

constexpr std::size_t kLineBytes = 256;

[[nodiscard]] bool Started(QuestStepLook look) {
  return look == QuestStepLook::kDone || look == QuestStepLook::kInProgress;
}

}  // namespace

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

namespace {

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

}  // namespace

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

}  // namespace ro::ui::quest_window
