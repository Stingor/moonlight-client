// LA PIÈCE TIRÉE HORS DE SA PLACE : la zone « Ôter du set » qui la reçoit, et
// la ligne qui dit les raccourcis d'une place occupée.

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_window.h"

#include "armory_parts.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// La hauteur de la zone, en hauteurs de champ : de quoi la viser sans qu'elle
// pousse la fiche plus qu'il ne faut.
constexpr float kClearZoneFrames = 1.6F;

// LA PIÈCE QUE PORTE LE GLISSER, si elle sort d'une place de CE set ; nulle
// sinon.
[[nodiscard]] const ArmoryPieceDrag* PlacePieceCarried(const ArmorySetView& set) {
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  if (carried == nullptr || !carried->IsDataType(kArmoryPieceDragPayload) ||
      carried->DataSize != static_cast<int>(sizeof(ArmoryPieceDrag))) {
    return nullptr;
  }
  const auto* const dragged = static_cast<const ArmoryPieceDrag*>(carried->Data);
  return dragged->from_place && dragged->set_no == set.set_no ? dragged : nullptr;
}

}  // namespace

void DrawArmoryClearPlaceZone(const ArmoryView& view, const ArmorySetView& set,
                              ArmoryWindowAction& action) {
  const ArmoryPieceDrag* const dragged = PlacePieceCarried(set);
  if (dragged == nullptr || ArmoryGesturesShut(view) || set.pending) {
    return;
  }
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const ImVec2 size(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight() * kClearZoneFrames);
  ImGui::InvisibleButton("##oter_du_set", size);
  const ImVec2 bottom_right(top_left.x + size.x, top_left.y + size.y);
  // VERROUILLÉ, le set garde ses pièces : la zone le dit, et ne prend rien.
  if (set.locked) {
    ImDrawList* const into = ImGui::GetWindowDrawList();
    into->AddRect(top_left, bottom_right, kArmoryDropZoneEdge, Px(kArmoryDropZoneRoundingPixels));
    const char* const reason = ArmorySetLockedReason();
    const ImVec2 text = ImGui::CalcTextSize(reason);
    into->AddText(ImVec2(std::max(top_left.x, (top_left.x + bottom_right.x - text.x) * 0.5F),
                         (top_left.y + bottom_right.y - text.y) * 0.5F),
                  ImGui::GetColorU32(ImGuiCol_TextDisabled), reason);
    return;
  }

  // LE LISERÉ S'ALLUME tant que la pièce survole la zone : c'est elle qui la
  // recevrait.
  bool lit = false;
  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* accepted = ImGui::AcceptDragDropPayload(
            kArmoryPieceDragPayload,
            ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
        accepted != nullptr) {
      lit = true;
      if (accepted->IsDelivery()) {
        action.verb = ArmoryVerb::kClearPlace;
        action.set_no = dragged->set_no;
        action.layer = dragged->layer;
        action.place = dragged->place;
      }
    }
    ImGui::EndDragDropTarget();
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  into->AddRectFilled(top_left, bottom_right, kArmoryDropZoneFill,
                      Px(kArmoryDropZoneRoundingPixels));
  into->AddRect(top_left, bottom_right, lit ? kArmoryDropLitColor : kArmoryDropZoneEdge,
                Px(kArmoryDropZoneRoundingPixels), 0, lit ? Px(kArmoryDropLitPixels) : 1.0F);
  const char* const label = core::Tr("Ôter du set");
  const ImVec2 text = ImGui::CalcTextSize(label);
  into->AddText(ImVec2((top_left.x + bottom_right.x - text.x) * 0.5F,
                       (top_left.y + bottom_right.y - text.y) * 0.5F),
                ImGui::GetColorU32(ImGuiCol_Text), label);
}

const char* ArmoryPlaceShortcutsText() {
  return core::Tr("Ctrl + clic droit : description · Alt + clic droit ou glisser : ôter du set");
}

}  // namespace ro::ui
