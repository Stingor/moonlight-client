#include "npc_dialog_copy.h"

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <string>

#include <imgui.h>

#include "ro/ui/npc_dialog_text.h"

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

}  // namespace

bool DrawCopyableDialog(NpcDialogWindowState& state, const NpcDialogView& view,
                        const DialogVocabulary& words, float content_height) {
  if (!view.copyable) {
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

}  // namespace ro::ui
