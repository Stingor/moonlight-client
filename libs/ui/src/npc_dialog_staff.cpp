#include "npc_dialog_staff.h"

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <string>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/bug_report_window.h"
#include "ro/ui/npc_dialog_text.h"
#include "ro/ui/skinned_window.h"

namespace ro::ui {
namespace {

// Le nom du champ, sous le numéro de la page : un champ resté actif sur la page
// précédente ne survit pas au changement de page.
constexpr const char* kCopyFieldId = "##texte_copiable";

// Le texte tel qu'il s'affiche, balises retirées, une ligne de page par ligne.
// Relu seulement quand la page change ou s'allonge.
void ReadPlainText(NpcDialogWindowState& state, const NpcDialogView& view,
                   const DialogVocabulary& words) {
  if (state.plain_read && state.plain_page == view.page && state.plain_lines == view.lines.size()) {
    return;
  }
  state.plain.clear();
  for (std::size_t line_index = 0; line_index < view.lines.size(); ++line_index) {
    if (line_index > 0) {
      state.plain += '\n';
    }
    for (const DialogRun& run : ParseDialogLine(view.lines[line_index], words)) {
      state.plain += run.text;
    }
  }
  state.plain_lines = view.lines.size();
  state.plain_read = true;
}

// ALT+CLIC SUR UNE LIGNE : son texte affiché part dans la réponse, pour que
// `app` ouvre la source à ce `mes`. La main le montre dès qu'Alt est tenu.
void PickSpokenLine(const NpcDialogWindowState& state, const NpcDialogView& view,
                    const DialogVocabulary& words, NpcDialogAnswer& answer) {
  const ImGuiIO& io = ImGui::GetIO();
  if (!io.KeyAlt || io.KeyCtrl || !ImGui::IsWindowHovered()) {
    return;
  }
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  for (const DialogFragment& fragment : state.laid.fragments) {
    const ImVec2 at(origin.x + fragment.left, origin.y + fragment.top);
    if (!ImGui::IsMouseHoveringRect(at, ImVec2(at.x + fragment.width, at.y + fragment.height))) {
      continue;
    }
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left) || fragment.page_line < 0 ||
        static_cast<std::size_t>(fragment.page_line) >= view.lines.size()) {
      return;
    }
    answer.spoken_line.clear();
    for (const DialogRun& run :
         ParseDialogLine(view.lines[static_cast<std::size_t>(fragment.page_line)], words)) {
      answer.spoken_line += run.text;
    }
    return;
  }
}

}  // namespace

bool DrawStaffDialogBody(NpcDialogWindowState& state, const NpcDialogView& view,
                         const DialogVocabulary& words, float content_height,
                         NpcDialogAnswer* answer) {
  if (!view.staff) {
    return false;
  }
  if (state.plain_page != view.page) {
    state.plain_page = view.page;
    state.plain_read = false;
    state.plain_selecting = false;
  }
  const bool held =
      ImGui::GetIO().KeyCtrl && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
  if (!held && !state.plain_selecting) {
    PickSpokenLine(state, view, words, *answer);
    return false;
  }
  ReadPlainText(state, view, words);

  const float framed_height = content_height + (2.0F * ImGui::GetStyle().FramePadding.y);
  const float height = std::max(framed_height, ImGui::GetContentRegionAvail().y);
  ImGui::PushID(static_cast<int>(view.page));
  // ⚠ LECTURE SEULE : le champ pointe le tampon de l'état, nul final compris,
  // et n'y écrit jamais.
  ImGui::InputTextMultiline(kCopyFieldId, state.plain.data(), state.plain.size() + 1,
                            ImVec2(-FLT_MIN, height),
                            ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_WordWrap);
  state.plain_selecting = ImGui::IsItemActive();
  ImGui::PopID();
  return true;
}

// ⚠ UN BOUTON SE RELIT PAR SON RANG DE POSE : le rapport de bug, s'il est
// posé, prend le premier, et la source le suivant.
void PoseDialogTitleActions(const NpcDialogWindowState& state, const NpcDialogView& view) {
  PoseBugReportButton(state.bug_report);
  if (view.staff) {
    SetNextWindowTitleAction(core::Tr("Ouvrir la source"),
                             core::Tr("Ouvrir le script de ce PNJ dans VSCode, à sa ligne"), true);
  }
}

void ReadDialogTitleActions(const NpcDialogWindowState& state, const NpcDialogView& view,
                            NpcDialogAnswer& answer) {
  answer.report_bug = state.bug_report && TitleActionClicked(0);
  answer.open_source = view.staff && TitleActionClicked(state.bug_report ? 1 : 0);
}

}  // namespace ro::ui
