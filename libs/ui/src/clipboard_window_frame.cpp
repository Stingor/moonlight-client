// LA FENÊTRE DE L'HISTORIQUE DU PRESSE-PAPIERS : son cadre, son épingle, et le
// geste qui la range dans une conversation. Le corps est dans
// `clipboard_window.cpp`, que l'onglet d'une conversation peint aussi.

#include <cfloat>
#include <optional>
#include <utility>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/i18n.h"
#include "ro/ui/clipboard_window.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_name.h"

#include "ui_scale.h"

namespace ro::ui {
namespace {

constexpr float kFirstWidthPixels = 360.0F;
constexpr float kFirstHeightPixels = 420.0F;
constexpr float kLeastWidthPixels = 260.0F;
constexpr float kLeastHeightPixels = 200.0F;
// Le repère d'insertion sur la bande visée.
constexpr float kDockMarkerPixels = 2.0F;
// Le rang du bouton « Ranger » dans la barre de titre : le seul posé.
constexpr int kDockActionRank = 0;

// LA FENÊTRE EN ROUTE VERS UNE BANDE D'ONGLETS. Tant que sa barre de titre est
// tirée, un repère montre où elle se rangerait ; lâchée sur une bande, elle le
// demande.
//
// ⚠ ÉPINGLÉE, ELLE NE SE RANGE PAS : le joueur l'a clouée là où elle est.
void FollowTitleDrag(ClipboardWindowState& state, const ChatDragBoard& board,
                     ClipboardWindowAsk& ask) {
  const ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImRect bar = window->TitleBarRect();
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  if (!state.pinned && bar.Contains(mouse) && ImGui::IsWindowHovered() &&
      ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    state.title_dragging = true;
  }
  if (!state.title_dragging) {
    return;
  }
  const std::optional<ChatStripSpot> spot = ChatStripUnder(board, mouse);
  if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    if (spot.has_value()) {
      // ⚠ AU PREMIER PLAN : la fenêtre qu'on traîne couvre la bande.
      ImGui::GetForegroundDrawList()->AddLine(
          ImVec2(spot->marker_x, spot->top), ImVec2(spot->marker_x, spot->bottom),
          ImGui::GetColorU32(ImGuiCol_Text), Px(kDockMarkerPixels));
      SkinTooltipFormat("%s", core::Tr("Lâcher pour ranger l'historique dans cette conversation"));
    }
    return;
  }
  state.title_dragging = false;
  if (spot.has_value()) {
    ask.dock = ClipboardDock{.group = spot->group, .rank = spot->rank};
  }
}

}  // namespace

ClipboardWindowAsk DrawClipboardWindow(const ClipboardWindowView& view, ClipboardWindowState& state,
                                       const SkinArt& art, const ChatDragBoard* board) {
  if (!state.open || view.docked) {
    state.title_dragging = false;
    return {};
  }
  if (std::exchange(state.raise, false)) {
    ImGui::SetNextWindowFocus();
  }
  if (state.place_at.has_value()) {
    ImGui::SetNextWindowPos(*state.place_at, ImGuiCond_Always);
    state.place_at.reset();
  }
  ImGui::SetNextWindowSize(ImVec2(Px(kFirstWidthPixels), Px(kFirstHeightPixels)),
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(ImVec2(Px(kLeastWidthPixels), Px(kLeastHeightPixels)),
                                      ImVec2(FLT_MAX, FLT_MAX));
  // Recomposé au changement de langue seulement : voir `WindowName`.
  static WindowName name(kClipboardWindowTitle, kClipboardWindowId);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoCollapse;
  SetNextWindowPinnable(&state.pinned);
  SetNextWindowTitleAction(core::Tr("Ranger"),
                           core::Tr("Ranger l'historique dans la conversation. Sa barre de titre, "
                                    "glissée sur une bande d'onglets, l'y range aussi."),
                           true);
  ClipboardWindowAsk ask;
  if (BeginSkinnedWindow(name.Get(), &state.open, art, SkinnedTitle::kBar, kFlags) && state.open) {
    ask = DrawClipboardBody(view, state, art, ImGui::GetContentRegionAvail());
    if (TitleActionClicked(kDockActionRank)) {
      ask.dock = ClipboardDock{};
    }
    if (board != nullptr) {
      FollowTitleDrag(state, *board, ask);
    }
  }
  EndSkinnedWindow();
  return ask;
}

}  // namespace ro::ui
