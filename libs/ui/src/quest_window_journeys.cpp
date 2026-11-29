// LES ÉTAPES RECOMMANDÉES EN COURS, en tête de l'onglet « En cours ».

#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/quest_window.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_widgets.h"

#include "quest_window_parts.h"
#include "ui_strings.h"

namespace ro::ui::quest_window {

void DrawJourneyRows(const QuestWindowView& view, QuestWindowAction& action) {
  if (view.journeys.empty()) {
    return;
  }
  ImGui::Indent(ImGui::GetStyle().ItemSpacing.x);
  BoldText(core::Tr("Parcours recommandés en cours"), PaperInk(kDetailTitleText), 0.0F);
  for (const QuestJourneyView& journey : view.journeys) {
    ImGui::PushID(static_cast<int>(journey.entry_id));
    ImGui::PushID(Owned(journey.step_key).c_str());
    const std::string label = Owned(journey.title) + "  ·  " + Owned(journey.poster);
    const QuestChainStepAsk ask{.entry_id = journey.entry_id, .step_key = Owned(journey.step_key)};
    if (ImGui::Selectable(label.c_str())) {
      action.open_chain_step = ask;
    }
    SkinTooltip(core::Tr("L'étape dans l'onglet « Recommandées » ; clic droit : la suivre."));
    if (BeginSkinPopupContextItem("##parcours_menu")) {
      if (ImGui::Selectable(core::Tr("Ouvrir"))) {
        action.open_chain_step = ask;
      }
      if (ImGui::Selectable(journey.tracked ? core::Tr("Ne plus suivre") : core::Tr("Suivre"))) {
        action.chain_track = QuestChainMark{
            .entry_id = journey.entry_id, .step_key = ask.step_key, .marked = !journey.tracked};
      }
      EndSkinPopup();
    }
    if (!journey.progress.empty()) {
      ColoredParagraph(FaintInk(), journey.progress);
    }
    ImGui::PopID();
    ImGui::PopID();
  }
  ImGui::Unindent(ImGui::GetStyle().ItemSpacing.x);
  ImGui::Separator();
}

}  // namespace ro::ui::quest_window
