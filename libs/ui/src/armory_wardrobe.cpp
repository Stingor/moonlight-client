// LA GARDE-ROBE DE L'ONGLET LOOKS : les places portées, les gestes d'une
// vignette, ce que son infobulle en dit, et la confirmation du déblocage. Le
// modèle est dans `ro/ui/armory_look_model.h`.

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_view.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/modal_box.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"

#include "armory_parts.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

constexpr const char* kUnlockModal = "##armurerie_debloquer_look";
constexpr const char* kUnlockAllModal = "##armurerie_debloquer_looks";
// Un look porté : la couleur d'un look acquis.
constexpr ImU32 kWornColour = IM_COL32(86, 168, 92, 255);

[[nodiscard]] std::size_t RankOf(ArmoryWardrobePlace place) noexcept {
  return static_cast<std::size_t>(place);
}

[[nodiscard]] const char* WearBarText(ArmoryLookWearBar bar) {
  switch (bar) {
    case ArmoryLookWearBar::kNone:
      return "";
    case ArmoryLookWearBar::kNoSprite:
      return core::Tr("Ce look n'a pas de sprite : il ne se porte pas sans l'item.");
    case ArmoryLookWearBar::kJob:
      return core::Tr("Le job de ce personnage ne permet aucun costume de ce look.");
  }
  return "";
}

// Le libellé d'un geste du menu : « Porter : Haut de tête ».
[[nodiscard]] std::string GestureLabel(const ArmoryWardrobeGesture& gesture) {
  std::array<char, 96> text = {};
  switch (gesture.verb) {
    case ArmoryVerb::kWearLook:
      std::snprintf(text.data(), text.size(), core::Tr("Porter : %s"),
                    ArmoryWardrobePlaceLabel(gesture.place));
      break;
    case ArmoryVerb::kRemoveLook:
      std::snprintf(text.data(), text.size(), core::Tr("Retirer : %s"),
                    ArmoryWardrobePlaceLabel(gesture.place));
      break;
    default:
      return core::Tr("Débloquer ce look...");
  }
  return text.data();
}

// UNE PLACE DE LA BANDE : son nom, ce qui la tient, et « Retirer ».
void DrawWornPlace(const ArmoryLooksView& view, ArmoryWardrobePlace place, const SkinArt& art,
                   ArmoryWindowAction& action) {
  const ArmoryWornView& worn = view.worn[RankOf(place)];
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  FaintText(ArmoryWardrobePlaceLabel(place));
  ImGui::TableNextColumn();
  if (worn.look_item_id != 0) {
    ColoredText(kWornColour, worn.look_name);
    if (worn.hidden_job) {
      ImGui::SameLine();
      FaintText(core::Tr("(caché par le job)"));
    }
    ImGui::TableNextColumn();
    ImGui::PushID(static_cast<int>(RankOf(place)));
    ImGui::BeginDisabled(view.wardrobe_pending);
    if (SkinSmallButton(core::Tr("Retirer le look"), art)) {
      action.verb = ArmoryVerb::kRemoveLook;
      action.look_id = worn.look_item_id;
      action.wardrobe_place = place;
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  } else if (!worn.transmog_name.empty()) {
    std::array<char, 160> text = {};
    std::snprintf(text.data(), text.size(), core::Tr("Styliste : %s"),
                  std::string(worn.transmog_name).c_str());
    Unformatted(text.data());
  } else {
    FaintText(core::Tr("Rien"));
  }
}

}  // namespace

const char* ArmoryWardrobePlaceLabel(ArmoryWardrobePlace place) {
  switch (place) {
    case ArmoryWardrobePlace::kTop:
      return core::Tr("Haut de tête");
    case ArmoryWardrobePlace::kMid:
      return core::Tr("Milieu de tête");
    case ArmoryWardrobePlace::kLow:
      return core::Tr("Bas de tête");
    case ArmoryWardrobePlace::kGarment:
      return core::Tr("Cape");
  }
  return "";
}

std::vector<ArmoryWardrobeGesture> ArmoryWardrobeGesturesOf(const ArmoryLooksView& view,
                                                            const ArmoryLookView& look,
                                                            bool gestures_open) {
  std::vector<ArmoryWardrobeGesture> gestures;
  if (!view.wardrobe) {
    return gestures;
  }
  // LA RAISON COMMUNE qui ferme tout geste, quand il y en a une.
  const char* shut = nullptr;
  if (!gestures_open) {
    shut = core::Tr("L'armurerie n'est pas tenue.");
  } else if (view.wardrobe_pending) {
    shut = core::Tr("Un geste de la garde-robe attend sa réponse.");
  }
  if (!look.acquired) {
    const char* reason = shut;
    if (look.unlock_piece_no == 0) {
      reason = core::Tr(
          "Aucun de ses costumes n'est rangé libre dans l'armurerie : rangez-en un, "
          "puis revenez ici pour débloquer ce look.");
    }
    gestures.push_back({.verb = ArmoryVerb::kUnlockLook, .reason = reason});
    return gestures;
  }
  if (look.wear_bar != ArmoryLookWearBar::kNone) {
    gestures.push_back({.verb = ArmoryVerb::kWearLook, .reason = WearBarText(look.wear_bar)});
    return gestures;
  }
  for (const ArmoryWardrobePlace place : kArmoryWardrobePlaces) {
    if (!look.fits[RankOf(place)]) {
      continue;
    }
    gestures.push_back(
        {.verb = look.worn_at[RankOf(place)] ? ArmoryVerb::kRemoveLook : ArmoryVerb::kWearLook,
         .place = place,
         .reason = shut});
  }
  return gestures;
}

void DrawArmoryWardrobeBand(const ArmoryLooksView& view, const SkinArt& art,
                            ArmoryWindowAction& action) {
  if (!view.wardrobe) {
    return;
  }
  if (!view.worn_known) {
    FaintText(core::Tr("La garde-robe arrive avec la collection..."));
    return;
  }
  // LA PLACE, CE QUI LA TIENT, LE GESTE : le nom se rogne dans sa colonne, le
  // bouton garde toujours la sienne.
  if (!ImGui::BeginTable("##garde_robe", 3, ImGuiTableFlags_SizingFixedFit)) {
    return;
  }
  ImGui::TableSetupColumn("##place", ImGuiTableColumnFlags_WidthFixed);
  ImGui::TableSetupColumn("##porte", ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn("##geste", ImGuiTableColumnFlags_WidthFixed);
  for (const ArmoryWardrobePlace place : kArmoryWardrobePlaces) {
    DrawWornPlace(view, place, art, action);
  }
  ImGui::EndTable();
}

void DrawArmoryWardrobeMenu(ArmoryLooksState& looks, const ArmoryLooksView& view,
                            const ArmoryLookView& look, bool gestures_open,
                            ArmoryWindowAction& action) {
  const std::vector<ArmoryWardrobeGesture> gestures =
      ArmoryWardrobeGesturesOf(view, look, gestures_open);
  if (gestures.empty()) {
    return;
  }
  ImGui::Separator();
  for (const ArmoryWardrobeGesture& gesture : gestures) {
    ImGui::PushID(static_cast<int>(RankOf(gesture.place)));
    const bool open = gesture.reason == nullptr;
    if (ImGui::MenuItem(GestureLabel(gesture).c_str(), nullptr, false, open)) {
      if (gesture.verb == ArmoryVerb::kUnlockLook) {
        // LE DÉBLOCAGE SE CONFIRME : il lie la pièce pour de bon.
        looks.unlock_asked = ArmoryUnlockAsk{.piece_no = look.unlock_piece_no,
                                             .piece_name = std::string(look.unlock_piece_name),
                                             .look_name = std::string(look.name)};
        looks.unlock_box_due = true;
      } else {
        action.verb = gesture.verb;
        action.look_id = look.item_id;
        action.wardrobe_place = gesture.place;
      }
    }
    if (!open && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SkinTooltipFormat("%s", gesture.reason);
    }
    ImGui::PopID();
  }
}

void DrawArmoryWardrobeTooltip(const ArmoryLooksView& view, const ArmoryLookView& look) {
  if (!look.acquired) {
    if (look.unlock_piece_no != 0) {
      std::array<char, 256> text = {};
      std::snprintf(text.data(), text.size(),
                    core::Tr("Clic droit pour le débloquer avec « %s », rangée : ce costume se "
                             "lie alors au compte, définitivement."),
                    std::string(look.unlock_piece_name).c_str());
      Unformatted(text.data());
    } else {
      FaintText(
          core::Tr("Pour le débloquer, rangez d'abord un de ses costumes dans l'armurerie. "
                   "Ranger ne le lie pas : seul le déblocage le fait."));
    }
    return;
  }
  std::string places;
  for (const ArmoryWardrobePlace place : kArmoryWardrobePlaces) {
    if (look.worn_at[RankOf(place)]) {
      places += places.empty() ? "" : ", ";
      places += ArmoryWardrobePlaceLabel(place);
    }
  }
  if (!places.empty()) {
    std::array<char, 160> text = {};
    std::snprintf(text.data(), text.size(), core::Tr("Porté : %s."), places.c_str());
    ColoredText(kWornColour, text.data());
  }
  if (look.wear_bar != ArmoryLookWearBar::kNone) {
    FaintText(WearBarText(look.wear_bar));
  } else if (view.wardrobe) {
    FaintText(core::Tr("Il se porte sans l'item, sur tous vos personnages : clic droit."));
  }
}

void DrawArmoryUnlockBox(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         ArmoryWindowAction& action) {
  ArmoryLooksState& looks = state.looks;
  if (looks.unlock_box_due) {
    looks.unlock_box_due = false;
    AskModal(kUnlockModal);
  }
  if (!looks.unlock_asked.has_value()) {
    return;
  }
  std::array<char, 384> question = {};
  std::snprintf(question.data(), question.size(),
                core::Tr("Débloquer « %s » pour tout le compte : le costume « %s » ne pourra plus "
                         "être échangé ni vendu. C'est définitif."),
                looks.unlock_asked->look_name.c_str(), looks.unlock_asked->piece_name.c_str());
  const ModalAnswer answer = DrawModalBox(kUnlockModal, question.data(),
                                          core::Tr("Débloquer le look"), core::Tr("Annuler"), art);
  if (answer == ModalAnswer::kWaiting) {
    return;
  }
  if (answer == ModalAnswer::kYes && !ArmoryGesturesShut(view)) {
    action.verb = ArmoryVerb::kUnlockLook;
    action.piece_no = looks.unlock_asked->piece_no;
  }
  looks.unlock_asked.reset();
}

void DrawArmoryUnlockAllBox(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                            ArmoryWindowAction& action) {
  ArmoryLooksState& looks = state.looks;
  if (looks.unlock_all_box_due) {
    looks.unlock_all_box_due = false;
    AskModal(kUnlockAllModal);
  }
  if (looks.unlock_all_asked.empty()) {
    return;
  }
  std::array<char, 384> question = {};
  std::snprintf(question.data(), question.size(),
                core::Tr("Débloquer %zu looks pour tout le compte : les %zu costumes rangés qui "
                         "les portent seront liés au compte, et ne pourront plus être échangés "
                         "ni vendus. C'est définitif."),
                looks.unlock_all_asked.size(), looks.unlock_all_asked.size());
  const ModalAnswer answer = DrawModalBox(
      kUnlockAllModal, question.data(), core::Tr("Débloquer les looks"), core::Tr("Annuler"), art);
  if (answer == ModalAnswer::kWaiting) {
    return;
  }
  if (answer == ModalAnswer::kYes && !ArmoryGesturesShut(view)) {
    action.verb = ArmoryVerb::kUnlockLooks;
    action.entries = looks.unlock_all_asked;
  }
  looks.unlock_all_asked.clear();
}

}  // namespace ro::ui
