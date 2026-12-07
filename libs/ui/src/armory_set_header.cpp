// La ligne du haut de la fiche d'un set : le retour, le nom et son
// renommage, la copie, le job, les comptes. Voir `armory_parts.h`.

#include <array>
#include <cstdio>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_set_model.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// La saisie du nom, en pixels d'art.
constexpr float kRenameFieldPixels = 170.0F;
// L'étiquette du job.
constexpr ImU32 kChipFill = IM_COL32(110, 96, 70, 60);
constexpr float kChipPaddingPixels = 5.0F;
constexpr float kChipRoundingPixels = 4.0F;
// La pastille de la marque devant le nom, en fraction de la hauteur d'un
// bouton, et le menu de son choix.
constexpr float kSwatchShare = 0.6F;
constexpr const char* kHueMenuId = "##marque";

// UN ÉLÉMENT DE `width` TIENT-IL ENCORE À DROITE DU DERNIER, sur sa ligne ?
// Sinon il passe à la ligne : un `SameLine` suivi d'un retour laisserait la
// ligne finir au-delà du bord, de l'espacement qu'il a ajouté.
[[nodiscard]] bool StaysOnLine(float width) {
  return ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <=
         ImGui::GetCurrentWindow()->WorkRect.Max.x;
}

}  // namespace

void DrawArmorySetHeader(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                         const ArmorySetTally& tally, const SkinArt& art,
                         ArmoryWindowAction& action) {
  std::array<char, 64> back = {};
  std::snprintf(back.data(), back.size(), "< %s###retour", core::Tr("Sets"));
  if (SkinSmallButton(back.data(), art)) {
    state.open_set.reset();
    state.renaming = false;
    state.copying = false;
    state.picker.place.reset();
    return;
  }
  ImGui::SameLine();
  const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
  // AU PLAFOND DES SETS, une copie n'a plus de place.
  const bool sets_full =
      view.set_capacity > 0 && static_cast<int>(view.sets.size()) >= view.set_capacity;
  // LA SAISIE DU NOM sert au renommage comme à la copie.
  if (state.renaming || state.copying) {
    const bool may_send =
        gestures_open && !(state.copying && sets_full) && !(state.renaming && set.locked);
    ImGui::SetNextItemWidth(Px(kRenameFieldPixels));
    const bool entered = ImGui::InputText("##nom", state.rename, sizeof(state.rename),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const std::string clamped = ClampArmorySetName(state.rename);
    ImGui::BeginDisabled(clamped.empty() || !may_send);
    const bool confirmed = SkinSmallButton(core::Tr("Valider"), art);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (SkinSmallButton(core::Tr("Annuler"), art)) {
      state.renaming = false;
      state.copying = false;
    } else if ((entered || confirmed) && !clamped.empty() && may_send) {
      action.verb = state.copying ? ArmoryVerb::kCopySet : ArmoryVerb::kRenameSet;
      action.set_no = set.set_no;
      action.set_name = clamped;
      state.renaming = false;
      state.copying = false;
    }
  } else {
    // LA MARQUE, en pastille devant le nom.
    if (ArmorySetHueColor(set.color).has_value()) {
      const float frame = ImGui::GetFrameHeight();
      const float side = frame * kSwatchShare;
      const ImVec2 at = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(side, frame));
      DrawArmorySetSwatch(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + (frame - side) * 0.5F),
                          side, set.color);
      ImGui::SameLine();
    }
    // LE CADENAS, devant le nom, tant que le set est verrouillé.
    if (set.locked) {
      const float frame = ImGui::GetFrameHeight();
      const float side = ImGui::GetTextLineHeight();
      const ImVec2 at = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(side, frame));
      DrawArmorySetLock(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + (frame - side) * 0.5F),
                        side, ImGui::GetColorU32(ImGuiCol_Text));
      ImGui::SameLine();
    }
    ImGui::AlignTextToFramePadding();
    Unformatted(set.name);
    ImGui::SameLine();
    ImGui::BeginDisabled(!gestures_open || set.locked);
    if (SkinSmallButton(core::Tr("Renommer"), art)) {
      state.renaming = true;
      const std::string clamped = ClampArmorySetName(set.name);
      std::snprintf(state.rename, sizeof(state.rename), "%s", clamped.c_str());
    }
    ImGui::EndDisabled();
    if (set.locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SkinTooltipFormat("%s", ArmorySetLockedReason());
    }
    // « DUPLIQUER » propose « <nom> (copie) », que le joueur change avant
    // d'envoyer.
    ImGui::SameLine();
    ImGui::BeginDisabled(!gestures_open || sets_full);
    if (SkinSmallButton(core::Tr("Dupliquer"), art)) {
      state.copying = true;
      const std::string proposed = ArmorySetCopyName(set.name);
      std::snprintf(state.rename, sizeof(state.rename), "%s", proposed.c_str());
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SkinTooltipFormat(
          "%s", sets_full
                    ? core::Tr("Le nombre maximal de sets est atteint : supprimez-en un d'abord.")
                    : core::Tr("Crée un set aux mêmes places, à la fin de la grille."));
    }
    // LA MARQUE SE CHOISIT ICI comme dans le menu de la carte.
    if (view.organize) {
      ImGui::SameLine();
      ImGui::BeginDisabled(!gestures_open);
      if (SkinSmallButton(core::Tr("Marque"), art)) {
        ImGui::OpenPopup(kHueMenuId);
      }
      ImGui::EndDisabled();
      if (BeginSkinPopup(kHueMenuId)) {
        DrawArmorySetHueChoices(set, gestures_open, action);
        EndSkinPopup();
      }
      // LE VERROU, d'un bouton qui dit ce qu'il fera.
      ImGui::SameLine();
      ImGui::BeginDisabled(!gestures_open);
      if (SkinSmallButton(set.locked ? core::Tr("Déverrouiller") : core::Tr("Verrouiller"), art)) {
        action.verb = ArmoryVerb::kStyleSet;
        action.set_no = set.set_no;
        action.color = set.color;
        action.locked = !set.locked;
      }
      ImGui::EndDisabled();
    }
  }
  if (!set.job.empty()) {
    ImGui::SameLine();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float padding = Px(kChipPaddingPixels);
    const float width = TextWidth(set.job) + 2.0F * padding;
    const float height = ImGui::GetFrameHeight();
    ImGui::Dummy(ImVec2(width, height));
    ImDrawList* const into = ImGui::GetWindowDrawList();
    into->AddRectFilled(at, ImVec2(at.x + width, at.y + height), kChipFill,
                        Px(kChipRoundingPixels));
    DrawArmoryClippedText(
        into, ImVec2(at.x + padding, at.y + (height - ImGui::GetTextLineHeight()) * 0.5F), width,
        ImGui::GetColorU32(ImGuiCol_Text), set.job);
  }
  // LES BOUTONS NE PASSENT PAS À LA LIGNE : la fenêtre tient leur rangée.
  NoteArmoryLeastWidth(state, ImGui::GetItemRectMax().x);
  // Les comptes se calent à droite s'ils tiennent, sinon à la ligne.
  const std::string counts = ArmorySetCounts(tally);
  const float width = TextWidth(counts);
  if (StaysOnLine(width)) {
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
  }
  ImGui::AlignTextToFramePadding();
  FaintText(counts);
}

}  // namespace ro::ui
