#pragma once

// CE QUE LA SOURIS ATTEINT, quand le survol se décide par un test de rectangle.
//
// En-tête PRIVÉ de `libs/ui/src`. `IsMouseHoveringRect` et un `Contains` sur la
// position de la souris ne connaissent que des coordonnées : ils ignorent la
// fenêtre posée PAR-DESSUS, et l'infobulle ou le clic traversent jusqu'à celle
// de dessous.

#include <imgui.h>
#include <imgui_internal.h>

namespace ro::ui {

// Vrai quand aucune AUTRE fenêtre n'est sous le curseur que celle en cours, ou
// l'une de ses filles.
//
// ⚠ PAS `IsWindowHovered` : une fenêtre sourde (`NoInputs`), comme un cadre de
// HUD verrouillé, n'est jamais survolée au sens d'ImGui, alors qu'on la voit et
// qu'elle répond au survol par ses propres tests. Ce qui compte est qu'aucune
// fenêtre ne la recouvre à cet endroit.
[[nodiscard]] inline bool MouseReachesCurrentWindow() {
  const ImGuiWindow* const hovered = ImGui::GetCurrentContext()->HoveredWindow;
  return hovered == nullptr || hovered->RootWindow == ImGui::GetCurrentWindowRead()->RootWindow;
}

}  // namespace ro::ui
