// Le dessin de la liste des commandes. Voir l'en-tête.

#include "chat_command_list.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include <imgui_internal.h>

#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "ui_text.h"

namespace ro::ui {
namespace {

constexpr const char* kListWindow = "##commandes";
// L'écart entre la liste et le haut du champ.
constexpr float kListGap = 2.0F;
constexpr int kRowsShown = static_cast<int>(kChatCommandRowsShown);
// L'écart entre la valeur d'un choix et son nom, en espacements d'élément.
constexpr float kChoiceValueGapSpaces = 2.0F;

// UNE RANGÉE : la graphie tapée, ce que la commande attend, le nom d'origine
// quand c'est un alias qui a répondu, puis la première ligne de l'aide en gris.
// ⚠ L'AIDE SE COUPE À LA LARGEUR, points de suspension compris : la rangée
// entière se lit au survol.
void PaintRow(const ChatCommandHint& hint, const ChatCommandMatch& match, ImVec2 at, float right,
              const SkinLook& look) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  std::string spelled(1, hint.sigil);
  spelled += match.spelled;
  draw->AddText(at, look.text, spelled.c_str());
  float x = at.x + TextWidth(spelled) + spacing;
  std::string faint;
  if (match.by_alias) {
    faint = "→ ";
    faint += hint.sigil;
    faint += hint.name;
  }
  if (!hint.params.empty()) {
    if (!faint.empty()) {
      faint += ' ';
    }
    faint += hint.params;
  }
  if (!faint.empty()) {
    draw->AddText(ImVec2(x, at.y), look.faint_text, faint.c_str());
    x += TextWidth(faint) + spacing;
  }
  const std::string_view help = FirstHelpLine(hint.help);
  if (help.empty() || x >= right) {
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_Text, look.faint_text);
  ImGui::RenderTextEllipsis(draw, ImVec2(x, at.y), ImVec2(right, at.y + ImGui::GetFontSize()),
                            right, help.data(), help.data() + help.size(), nullptr);
  ImGui::PopStyleColor();
}

// UNE RANGÉE DE CHOIX D'ARGUMENT : la valeur, le nom, puis le second nom en
// gris entre parenthèses — « 4008  Lord Knight ».
void PaintChoiceRow(const ChatArgumentChoice& choice, ImVec2 at, float right,
                    const SkinLook& look) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  draw->AddText(at, look.text, choice.value.data(), choice.value.data() + choice.value.size());
  float x = at.x + TextWidth(choice.value) + kChoiceValueGapSpaces * spacing;
  std::string shown(choice.label);
  if (!choice.detail.empty()) {
    shown += " (";
    shown += choice.detail;
    shown += ')';
  }
  if (x >= right) {
    return;
  }
  const std::size_t label_end = choice.label.size();
  ImGui::RenderTextEllipsis(draw, ImVec2(x, at.y), ImVec2(right, at.y + ImGui::GetFontSize()),
                            right, shown.data(), shown.data() + label_end, nullptr);
  x += TextWidth(choice.label);
  if (label_end == shown.size() || x >= right) {
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_Text, look.faint_text);
  ImGui::RenderTextEllipsis(draw, ImVec2(x, at.y), ImVec2(right, at.y + ImGui::GetFontSize()),
                            right, shown.data() + label_end, shown.data() + shown.size(), nullptr);
  ImGui::PopStyleColor();
}

// LE DÉFILEMENT DE CETTE IMAGE, quand la rangée choisie doit revenir en vue :
// le plus petit déplacement qui la montre entière.
// ⚠ POSÉ AVANT `Begin`, qui l'applique aussitôt : après lui, il prendrait une
// image de retard sur la surbrillance.
void RevealChosen(ChatCommandListState& state, float row_height, float visible_height) {
  if (!state.reveal_chosen) {
    return;
  }
  state.reveal_chosen = false;
  const ImGuiWindow* const list = ImGui::FindWindowByName(kListWindow);
  const float scroll = list != nullptr ? list->Scroll.y : 0.0F;
  const float top = static_cast<float>(state.chosen) * row_height;
  const float lowest = top + ImGui::GetTextLineHeight() - visible_height;
  ImGui::SetNextWindowScroll(ImVec2(0.0F, std::max(0.0F, std::clamp(scroll, lowest, top))));
}

}  // namespace

std::optional<std::size_t> DrawChatCommandList(ChatCommandListState& state,
                                               const ChatCommandListView& view,
                                               std::span<const ChatCommandHint> hints,
                                               ImVec2 field_corner, float width,
                                               const SkinArt& art) {
  std::optional<std::size_t> picked;
  const int count = static_cast<int>(ChatCommandRowCount(view));
  if (!view.open || count == 0) {
    return picked;
  }
  const SkinLook& look = art.look();
  const ImGuiStyle& style = ImGui::GetStyle();
  const int shown = std::min(count, kRowsShown);
  const float row_height = ImGui::GetTextLineHeightWithSpacing();
  const float visible_height = static_cast<float>(shown) * row_height - style.ItemSpacing.y;
  const float height = visible_height + 2.0F * style.WindowPadding.y;
  ImGui::SetNextWindowPos(ImVec2(field_corner.x, field_corner.y - kListGap), ImGuiCond_Always,
                          ImVec2(0.0F, 1.0F));
  ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
  // ⚠ LA HAUTEUR DU CONTENU EST DITE, et non relevée de l'image précédente :
  // quand les lettres changent le nombre de rangées, le défilement se borne
  // tout de suite sur le bon.
  ImGui::SetNextWindowContentSize(
      ImVec2(0.0F, static_cast<float>(count) * row_height - style.ItemSpacing.y));
  RevealChosen(state, row_height, visible_height);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, look.popup);
  ImGui::PushStyleColor(ImGuiCol_Border, look.border);
  ImGui::PushStyleColor(ImGuiCol_Header, look.selection);
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, look.SelectionHover());
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, look.SelectionActive());
  ImGui::PushStyleColor(ImGuiCol_Text, look.text);
  constexpr int kPushedColors = 6;
  // ⚠ NI FOCUS À L'APPARITION, NI NAVIGATION : la liste s'ouvre pendant qu'on
  // écrit, et le clavier doit rester au champ.
  constexpr ImGuiWindowFlags kFlags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
      ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
  // L'ascenseur ne prend sa place que s'il y a une suite à montrer.
  const bool scrolls = count > kRowsShown;
  if (ImGui::Begin(kListWindow, nullptr,
                   kFlags | (scrolls ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoScrollbar))) {
    // 🔴 DEVANT LA FENÊTRE DE CONVERSATION, à chaque image : celle-ci passe au
    // premier plan dès qu'on clique dans son champ, et couvrirait la liste,
    // posée justement sur elle.
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    // Seules les rangées en vue se dessinent : un groupe du staff en a des
    // centaines.
    const int first =
        std::clamp(static_cast<int>(std::floor(ImGui::GetScrollY() / row_height)), 0, count - 1);
    // Une de plus que la fenêtre : le défilement peut en couper une à chaque bord.
    const int last = std::min(count, first + kRowsShown + 1);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + static_cast<float>(first) * row_height);
    for (int row = first; row < last; ++row) {
      const auto rank = static_cast<std::size_t>(row);
      ImGui::PushID(row);
      const ImVec2 at = ImGui::GetCursorScreenPos();
      if (ImGui::Selectable("##rangee", row == state.chosen, ImGuiSelectableFlags_SelectOnClick,
                            ImVec2(0.0F, ImGui::GetTextLineHeight()))) {
        picked = rank;
      }
      if (view.argument_of.has_value()) {
        const ChatCommandHint& hint = hints[*view.argument_of];
        PaintChoiceRow(hint.argument_choices[view.choice_rows[rank]], at, right, look);
      } else {
        const ChatCommandMatch& match = view.matches[rank];
        const ChatCommandHint& hint = hints[match.hint];
        if (ImGui::IsItemHovered() && !hint.help.empty()) {
          SkinTooltipFormat("%.*s", static_cast<int>(hint.help.size()), hint.help.data());
        }
        PaintRow(hint, match, at, right, look);
      }
      ImGui::PopID();
    }
    if (scrolls) {
      PaintWindowScrollbar(art);
    }
    if (!picked.has_value() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
      state.held = true;
    }
  }
  ImGui::End();
  ImGui::PopStyleColor(kPushedColors);
  return picked;
}

}  // namespace ro::ui
