// LES MARQUES DE SET : la palette, sa pastille, le bandeau d'une carte, et le
// choix de la marque, dans le menu d'une carte comme dans la fiche. Voir
// `armory_set_model.h` et `armory_parts.h`.

#include <cstdint>
#include <numbers>
#include <optional>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_set_model.h"

#include "armory_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// LE BANDEAU D'UNE CARTE, en pixels d'art, et l'arrondi qu'il reprend d'elle.
constexpr float kBandPixels = 5.0F;
// Le filet d'une pastille vide : « aucune marque ».
constexpr ImU32 kEmptySwatchEdge = IM_COL32(0, 0, 0, 90);
constexpr float kSwatchRoundingPixels = 2.0F;
// La pastille, en fraction de la hauteur d'une ligne de texte.
constexpr float kSwatchShare = 0.8F;
// LE CADENAS, en fractions de son côté : le haut du corps, l'anneau et son
// trait, l'arrondi du corps.
constexpr float kLockBodyTopShare = 0.45F;
constexpr float kLockRingShare = 0.28F;
constexpr float kLockStrokeShare = 0.14F;
constexpr float kLockRoundingShare = 0.12F;

// UN RANG QUE LA PALETTE NE CONNAÎT PAS — posé par un autre client — se
// montre comme aucun.
[[nodiscard]] ArmorySetHue KnownHue(std::uint8_t color) noexcept {
  return color < kArmorySetHueCount ? static_cast<ArmorySetHue>(color) : ArmorySetHue::kNone;
}

}  // namespace

const char* ArmorySetHueLabel(std::uint8_t color) {
  switch (KnownHue(color)) {
    case ArmorySetHue::kNone:
      return core::Tr("Aucune");
    case ArmorySetHue::kRed:
      return core::Tr("Rouge");
    case ArmorySetHue::kOrange:
      return core::Tr("Orange");
    case ArmorySetHue::kYellow:
      return core::Tr("Jaune");
    case ArmorySetHue::kGreen:
      return core::Tr("Vert");
    case ArmorySetHue::kTeal:
      return core::Tr("Turquoise");
    case ArmorySetHue::kBlue:
      return core::Tr("Bleu");
    case ArmorySetHue::kPurple:
      return core::Tr("Violet");
    case ArmorySetHue::kPink:
      return core::Tr("Rose");
    case ArmorySetHue::kBrown:
      return core::Tr("Brun");
    case ArmorySetHue::kGray:
      return core::Tr("Gris");
  }
  return core::Tr("Aucune");
}

// DES TEINTES MOYENNES, assez sombres pour se lire sur le parchemin de la peau
// comme sur un fond sombre, et assez écartées pour ne pas se confondre.
std::optional<ImU32> ArmorySetHueColor(std::uint8_t color) noexcept {
  switch (KnownHue(color)) {
    case ArmorySetHue::kNone:
      return std::nullopt;
    case ArmorySetHue::kRed:
      return IM_COL32(196, 58, 48, 255);
    case ArmorySetHue::kOrange:
      return IM_COL32(222, 122, 28, 255);
    case ArmorySetHue::kYellow:
      return IM_COL32(204, 168, 18, 255);
    case ArmorySetHue::kGreen:
      return IM_COL32(64, 150, 58, 255);
    case ArmorySetHue::kTeal:
      return IM_COL32(28, 150, 150, 255);
    case ArmorySetHue::kBlue:
      return IM_COL32(48, 104, 206, 255);
    case ArmorySetHue::kPurple:
      return IM_COL32(126, 76, 186, 255);
    case ArmorySetHue::kPink:
      return IM_COL32(212, 86, 146, 255);
    case ArmorySetHue::kBrown:
      return IM_COL32(134, 88, 48, 255);
    case ArmorySetHue::kGray:
      return IM_COL32(112, 112, 112, 255);
  }
  return std::nullopt;
}

void DrawArmorySetSwatch(ImDrawList* into, ImVec2 at, float side, std::uint8_t color) {
  const ImVec2 far(at.x + side, at.y + side);
  if (const std::optional<ImU32> fill = ArmorySetHueColor(color); fill.has_value()) {
    into->AddRectFilled(at, far, *fill, Px(kSwatchRoundingPixels));
  } else {
    into->AddRect(at, far, kEmptySwatchEdge, Px(kSwatchRoundingPixels));
  }
}

void DrawArmorySetBand(ImDrawList* into, ImVec2 at, float width, float rounding,
                       std::uint8_t color) {
  if (const std::optional<ImU32> fill = ArmorySetHueColor(color); fill.has_value()) {
    into->AddRectFilled(at, ImVec2(at.x + width, at.y + Px(kBandPixels)), *fill, rounding,
                        ImDrawFlags_RoundCornersTop);
  }
}

void DrawArmorySetLock(ImDrawList* into, ImVec2 at, float side, ImU32 color) {
  const float body_top = at.y + side * kLockBodyTopShare;
  into->AddRectFilled(ImVec2(at.x, body_top), ImVec2(at.x + side, at.y + side), color,
                      side * kLockRoundingShare);
  into->PathArcTo(ImVec2(at.x + side * 0.5F, body_top), side * kLockRingShare,
                  std::numbers::pi_v<float>, 2.0F * std::numbers::pi_v<float>);
  into->PathStroke(color, ImDrawFlags_None, side * kLockStrokeShare);
}

const char* ArmorySetLockedReason() {
  return core::Tr(
      "Ce set est verrouillé : déverrouillez-le pour changer ses places, son nom, ou le "
      "supprimer.");
}

void DrawArmorySetLockChoice(const ArmorySetView& set, bool gestures_open,
                             ArmoryWindowAction& action) {
  if (ImGui::MenuItem(set.locked ? core::Tr("Déverrouiller") : core::Tr("Verrouiller"), nullptr,
                      false, gestures_open)) {
    action.verb = ArmoryVerb::kStyleSet;
    action.set_no = set.set_no;
    action.color = set.color;
    action.locked = !set.locked;
  }
}

void DrawArmorySetHueChoices(const ArmorySetView& set, bool gestures_open,
                             ArmoryWindowAction& action) {
  FaintText(core::Tr("Marque"));
  const float line = ImGui::GetTextLineHeight();
  const float side = line * kSwatchShare;
  for (std::uint8_t hue = 0; hue < kArmorySetHueCount; ++hue) {
    ImGui::PushID(hue);
    const bool current = set.color == hue;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(side, line));
    DrawArmorySetSwatch(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + (line - side) * 0.5F), side,
                        hue);
    ImGui::SameLine();
    // LA MARQUE QU'IL PORTE DÉJÀ se coche, et ne renvoie rien. UNE MARQUE
    // INCONNUE ne coche aucune ligne : « Aucune » l'efface.
    if (ImGui::Selectable(ArmorySetHueLabel(hue), current,
                          gestures_open ? 0 : ImGuiSelectableFlags_Disabled) &&
        !current) {
      action.verb = ArmoryVerb::kStyleSet;
      action.set_no = set.set_no;
      action.color = hue;
      action.locked = set.locked;
    }
    ImGui::PopID();
  }
}

}  // namespace ro::ui
