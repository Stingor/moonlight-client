// UNE QUÊTE, RETOUCHÉE PAR LE STAFF. Voir `ro/ui/quest_editor_window.h`.

#include "ro/ui/quest_editor_window.h"

#include <algorithm>
#include <cfloat>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/core/printed.h"
#include "ro/ui/item_sheet_editor.h"
#include "ro/ui/rich_text.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_bounds.h"
#include "ro/ui/window_name.h"

#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

constexpr const char* kTitle = core::TrText("Quête (staff)");

constexpr float kFirstWidthPixels = 600.0F;
constexpr float kFirstHeightPixels = 640.0F;
constexpr float kLeastWidthPixels = 440.0F;
constexpr float kLeastHeightPixels = 420.0F;
constexpr float kLabelColumnPixels = 96.0F;
// Les lignes que le corps laisse à l'état sous lui (au plus trois), et la
// moindre hauteur de la saisie comme de l'aperçu, en lignes de texte.
constexpr float kStatusLines = 3.0F;
constexpr float kLeastPaneLines = 4.0F;
// La saisie prend cette part du corps ; l'aperçu, le reste.
constexpr float kDescriptionShare = 0.55F;
// Les champs d'une ligne au-dessus de la description, et les en-têtes.
constexpr float kSingleLineFields = 2.0F;
constexpr float kHeadingLines = 2.0F;
// Le corps tient deux volets : la saisie et l'aperçu.
constexpr float kBodyPanes = 2.0F;

constexpr ImU32 kGoodColor = IM_COL32(38, 110, 46, 255);
constexpr ImU32 kBadColor = IM_COL32(153, 31, 31, 255);

// Copie un texte dans un tampon de saisie, coupé à sa taille.
template <std::size_t kBytes>
void Fill(std::array<char, kBytes>& into, std::string_view text) {
  const std::size_t kept = std::min(text.size(), kBytes - 1);
  std::memcpy(into.data(), text.data(), kept);
  into[kept] = '\0';
}

void FillFromView(QuestEditorState& state, const QuestEditorView& view) {
  Fill(state.title, view.title);
  Fill(state.summary, view.summary);
  Fill(state.description, view.description);
  state.filled = true;
}

void FieldLabel(const char* label) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(Px(kLabelColumnPixels));
}

void DrawFields(QuestEditorState& state, float description_height) {
  FieldLabel(core::Tr("Titre"));
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputText("##titre", state.title.data(), state.title.size());
  FieldLabel(core::Tr("Résumé"));
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputText("##resume", state.summary.data(), state.summary.size());
  ImGui::TextUnformatted(core::Tr("Description"));
  if (ImGui::IsItemHovered()) {
    SkinTooltip(
        core::Tr("Le balisage du jeu tel quel : ^RRGGBB, <NAVI>, <ITEM>, <MOBL>. Ctrl+V colle une "
                 "balise copiée depuis « Outils du staff », là où est le curseur."));
  }
  ImGui::InputTextMultiline("##description", state.description.data(), state.description.size(),
                            ImVec2(-FLT_MIN, description_height), ImGuiInputTextFlags_WordWrap);
}

// L'APERÇU : la description saisie, rendue comme le journal la montre.
void DrawPreview(const QuestEditorState& state, float height) {
  FaintText(core::Tr("Aperçu"));
  if (!ImGui::BeginChild("##apercu", ImVec2(0.0F, height), ImGuiChildFlags_Borders)) {
    ImGui::EndChild();
    return;
  }
  const std::vector<std::string> lines = ItemSheetEditorLines(state.description.data());
  const RichText laid = LayOutRichTextHere(lines, ImGui::GetColorU32(ImGuiCol_Text),
                                           ImGui::GetContentRegionAvail().x);
  static_cast<void>(DrawRichText("##apercu_texte", laid, ImGui::GetTextLineHeightWithSpacing()));
  ImGui::EndChild();
}

void DrawStatus(const QuestEditorView& view) {
  if (!view.known) {
    FaintText(core::Tr("Cette quête n'est pas au catalogue : la retouche créera son entrée."));
  }
  if (view.pending_count > 0) {
    FaintText(core::Printed(core::Tr("Quêtes retouchées en attente : %zu. À porter par "
                                     "apply_quest_delta.py, puis relancer le client."),
                            view.pending_count)
                  .c_str());
  }
  if (!view.notice.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, view.notice_ok ? kGoodColor : kBadColor);
    ImGui::TextWrapped("%.*s", static_cast<int>(view.notice.size()), view.notice.data());
    ImGui::PopStyleColor();
  }
}

void DrawFooter(QuestEditorState& state, const QuestEditorView& view, const SkinArt& art,
                QuestEditorAnswer& answer) {
  if (SkinButton(core::Tr("Enregistrer"), art)) {
    answer.save = true;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltip(
        core::Tr("Écrit les champs changés dans savedata\\quest_delta.yml : le journal les "
                 "montre aussitôt, quests.yml après le passage du script."));
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(!view.pending);
  if (SkinButton(core::Tr("Oublier la retouche"), art)) {
    answer.forget = true;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (SkinButton(core::Tr("Rétablir"), art)) {
    state.filled = false;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltip(
        core::Tr("Oublie la saisie : revient à la retouche en attente, sinon au "
                 "catalogue."));
  }
  ImGui::SameLine();
  const char* const close = core::Tr("Fermer");
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0F, ImGui::GetContentRegionAvail().x -
                                                                   SkinButtonWidth(close, art)));
  if (SkinButton(close, art)) {
    state.open = false;
  }
}

}  // namespace

void OpenQuestEditor(QuestEditorState& state, std::uint32_t quest_id) {
  state.open = true;
  state.raise = true;
  state.quest_id = quest_id;
  state.filled = false;
}

QuestEditorAnswer DrawQuestEditor(QuestEditorState& state, const QuestEditorView& view,
                                  const SkinArt& art) {
  QuestEditorAnswer answer;
  if (!state.open || view.quest_id != state.quest_id) {
    return answer;
  }
  if (!state.filled) {
    FillFromView(state, view);
  }
  if (state.raise) {
    state.raise = false;
    ImGui::SetNextWindowFocus();
  }
  // Recomposé au changement de langue seulement.
  static WindowName name(kTitle, kQuestEditorId);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver,
                          ImVec2(0.5F, 0.5F));
  ImGui::SetNextWindowSize(ImVec2(Px(kFirstWidthPixels), Px(kFirstHeightPixels)),
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(ImVec2(Px(kLeastWidthPixels), Px(kLeastHeightPixels)),
                                      ImVec2(FLT_MAX, FLT_MAX));
  ConstrainNextWindowToScreen(name.Get());
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoCollapse;
  if (BeginSkinnedWindow(name.Get(), &state.open, art, SkinnedTitle::kBar, kFlags) && state.open) {
    ImGui::TextUnformatted(core::Printed(core::Tr("Quête %u"), view.quest_id).c_str());
    // Le corps prend ce qui reste, moins l'état et le pied : la saisie en a la
    // plus grande part, l'aperçu le reste.
    const float line = ImGui::GetTextLineHeight();
    const float reserved = ImGui::GetTextLineHeightWithSpacing() * (kStatusLines + kHeadingLines) +
                           ImGui::GetFrameHeightWithSpacing() * kSingleLineFields +
                           SkinFooterHeight(art);
    const float body =
        std::max(line * kLeastPaneLines * kBodyPanes, ImGui::GetContentRegionAvail().y - reserved);
    const float description_height = std::max(line * kLeastPaneLines, body * kDescriptionShare);
    DrawFields(state, description_height);
    DrawPreview(state, std::max(line * kLeastPaneLines, body - description_height));
    DrawStatus(view);
    DrawFooter(state, view, art, answer);
  }
  EndSkinnedWindow();
  return answer;
}

}  // namespace ro::ui
