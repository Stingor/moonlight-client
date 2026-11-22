// LA FENÊTRE DE LA MACHINE À SOUS. Voir l'en-tête.

#include "ro/ui/pet_taming_window.h"

#include <cmath>

#include <imgui.h>

#include "ui_scale.h"

namespace ro::ui {
namespace {

constexpr const char* kWindowId = "##pet_taming_window";
// Le coin de la fenêtre se pose à la moitié ENTIÈRE de chaque côté, retranchée
// du centre de l'écran.
constexpr float kHalf = 0.5F;

}  // namespace

PetTamingWindowAction DrawPetTamingWindow(const PetTamingWindowView& view) {
  PetTamingWindowAction action;
  if (!view.open) {
    return action;
  }
  const ImVec2 size(Px(static_cast<float>(kTamingWindowWidthPixels)),
                    Px(static_cast<float>(kTamingWindowHeightPixels)));
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const ImVec2 top_left(std::floor(screen.x * kHalf) - std::floor(size.x * kHalf),
                        std::floor(screen.y * kHalf) - std::floor(size.y * kHalf));
  ImGui::SetNextWindowPos(top_left, ImGuiCond_Always);
  ImGui::SetNextWindowSize(size, ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                      ImGuiWindowFlags_NoBackground |
                                      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
  if (ImGui::Begin(kWindowId, nullptr, kFlags)) {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    // TOUTE LA FENÊTRE PREND LE CLIC, jusque dans le transparent : le levier se
    // tire à l'APPUI, comme dans le jeu.
    static_cast<void>(ImGui::InvisibleButton("##reel", size));
    action.pulled = ImGui::IsItemActivated();
    if (view.image.usable()) {
      ImGui::GetWindowDrawList()->AddImage(view.image.id, origin,
                                           ImVec2(origin.x + size.x, origin.y + size.y));
    }
  }
  ImGui::End();
  ImGui::PopStyleVar(2);
  return action;
}

}  // namespace ro::ui
