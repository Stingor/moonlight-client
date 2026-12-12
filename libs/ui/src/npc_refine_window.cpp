// L'affinage par PNJ. Voir l'en-tête.

#include "ro/ui/npc_refine_window.h"

#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/i18n.h"
#include "ro/ui/shortcut_bar.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"
#include "ro/ui/window_name.h"

#include "achievement_paint.h"
#include "item_drag.h"
#include "trade_gestures.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

using achievement::HitResult;
using achievement::kOnRelease;
using achievement::Painter;

// ── LA DISPOSITION DU JEU, en pixels d'art depuis le coin de la fenêtre ─────
//
// La barre de titre du jeu est comprise : le corps commence dix-sept pixels plus
// bas, et tout se mesure depuis le coin de la fenêtre entière.
constexpr float kFrameWidth = 264.0F;
constexpr float kFrameHeight = 346.0F;
constexpr float kTitlePixels = 17.0F;
// Le fond peint, et son filet gris.
constexpr float kBackgroundLeft = 1.0F;
constexpr float kOutlineHeight = 302.0F;
constexpr ImU32 kOutline = IM_COL32(0xC2, 0xC2, 0xC2, 0xFF);

// Les cinq cases du haut : pas de quarante-neuf, la sélection posée à onze,
// l'icône douze plus loin que la case, le compte sous elle.
constexpr float kSlotPitch = 49.0F;
constexpr float kSlotLeft = 10.0F;
constexpr float kSlotChosenLeft = 11.0F;
constexpr float kSlotTop = 55.0F;
constexpr float kSlotIconInset = 12.0F;
constexpr float kSlotIconTop = 69.0F;
constexpr float kSlotCountTop = 107.0F;
constexpr float kSlotCountWidth = 48.0F;
// La zone cliquable d'une case.
constexpr float kSlotHitWidth = 47.0F;
constexpr float kSlotHitHeight = 53.0F;
// La bénédiction : sélection, icône et compte de la cinquième case.
constexpr std::size_t kBlessingSlot = kRefineMaterialSlots;
constexpr float kBlessingChosenLeft = 207.0F;
constexpr float kBlessingIconLeft = 218.0F;
constexpr float kBlessingCountLeft = 206.0F;

// L'enclume : le minerai choisi, la bénédiction cochée, puis la pièce.
constexpr float kAnvilMaterialLeft = 81.0F;
constexpr float kAnvilBlessingLeft = 161.0F;
constexpr float kAnvilTop = 150.0F;
constexpr float kIconPixels = 24.0F;
constexpr float kPieceIconLeft = 120.0F;
constexpr float kPieceIconTop = 212.0F;
constexpr float kGradeBadgeTop = 224.0F;
// La zone de la pièce, où elle se lâche et se retire.
constexpr float kPieceZoneLeft = 109.0F;
constexpr float kPieceZoneTop = 201.0F;
constexpr float kPieceZoneSide = 47.0F;
// Le nom, plus bas après un résultat.
constexpr float kCaptionTop = 246.0F;
constexpr float kResultCaptionTop = 249.0F;
constexpr float kHeadlineTop = 31.0F;

// Les boutons-images.
constexpr float kRefineLeft = 84.0F;
constexpr float kRefineTop = 262.0F;
constexpr float kRefineLabelDrop = 11.0F;
constexpr float kRefineCostRight = 83.0F;
constexpr float kRefineCostDrop = 28.0F;
constexpr float kBackLeft = 20.0F;
constexpr float kAgainLeft = 142.0F;
constexpr float kResultButtonTop = 267.0F;
constexpr float kResultLabelDrop = 14.0F;
constexpr float kAgainLabelDrop = 9.0F;
constexpr float kAgainRateDrop = 22.0F;
constexpr float kAgainCostDrop = 38.0F;
// Enfoncé, le libellé descend d'un pixel.
constexpr float kPressedDrop = 1.0F;

// Le pied : la ligne d'avis et Annuler.
constexpr float kFootTop = 322.0F;
constexpr float kNoticeLeft = 6.0F;
constexpr float kNoticeWidth = 194.0F;
constexpr float kNoticeHeight = 22.0F;
constexpr float kNoticeIconTop = 3.0F;
constexpr float kNoticeTextInset = 18.0F;
constexpr float kNoticeLinesMost = 2.0F;
constexpr float kCancelLeft = 204.0F;
constexpr float kCancelWidth = 56.0F;

// LE VOLET DES PIÈCES, à droite du cadre : déplié, et replié en bande.
constexpr float kPiecesWidth = 220.0F;
constexpr float kFoldedWidth = 18.0F;
constexpr float kPiecesGap = 4.0F;

// LES TEXTES. La taille nominale du jeu donne ce corps-ci à la même largeur
// (mesuré sur Basic Info) : douze devient 11,4.
constexpr float kGameTextRatio = 0.95F;
constexpr float kTextLarge = 13.0F * kGameTextRatio;
constexpr float kTextBody = 12.0F * kGameTextRatio;
constexpr float kTextSmall = 11.0F * kGameTextRatio;
constexpr float kNoticeLineHeight = 11.0F;

// LES COULEURS DU JEU, sur son fond clair.
constexpr ImU32 kHeadlineInk = IM_COL32(0x1F, 0x2B, 0x42, 0xFF);
constexpr ImU32 kRateInk = IM_COL32(0x2A, 0x61, 0xDE, 0xFF);
constexpr ImU32 kCaptionInk = IM_COL32(0x17, 0x21, 0x46, 0xFF);
constexpr ImU32 kButtonInk = IM_COL32(0x12, 0x1B, 0x3E, 0xFF);
constexpr ImU32 kButtonOffInk = IM_COL32(0x4A, 0x64, 0x94, 0xFF);
constexpr ImU32 kAgainOffInk = IM_COL32(0x33, 0x43, 0x6F, 0xFF);
constexpr ImU32 kSuccessButtonInk = IM_COL32(0x1F, 0x1C, 0x0E, 0xFF);
constexpr ImU32 kNoticeInk = IM_COL32(0x1C, 0x28, 0xC4, 0xFF);
constexpr ImU32 kWarningInk = IM_COL32(0xCA, 0x15, 0x2E, 0xFF);
constexpr ImU32 kCountInk = IM_COL32(0x00, 0x00, 0x00, 0xFF);
constexpr ImU32 kCostInk = IM_COL32(0xFF, 0xFF, 0xFF, 0xFF);

// Les visages d'un bouton-image : au repos, enfoncé, éteint.
constexpr std::size_t kFaceRest = 0;
constexpr std::size_t kFacePressed = 1;
constexpr std::size_t kFaceOff = 2;

constexpr const char* kItemMenuId = "##npc_refine_item_menu";

[[nodiscard]] bool IsResult(RefinePhase phase) noexcept {
  return phase == RefinePhase::kSucceeded || phase == RefinePhase::kFailed ||
         phase == RefinePhase::kDowngraded || phase == RefinePhase::kBroken;
}

[[nodiscard]] float SlotX(std::size_t slot) noexcept {
  return kSlotLeft + static_cast<float>(slot) * kSlotPitch;
}

// UNE ICÔNE À SA PLACE D'ART, et ce que la souris y fait : survol, menu, lien.
template <typename Noter>
void IconWithGestures(const Painter& paint, const char* id, const TradeItemView& item, float left,
                      float top, Noter note) {
  if (item.item_id == 0) {
    return;
  }
  paint.Image(item.icon, left, top);
  static_cast<void>(paint.Hit(id, left, top, kIconPixels, kIconPixels, kOnRelease));
  TradeItemGesture gesture;
  AddLastItemGesture(gesture);
  note(gesture);
}

// LES MOTS D'UN AVIS, coupés à la largeur, au plus deux lignes.
[[nodiscard]] std::vector<std::string> WrapNotice(const Painter& paint, std::string_view text,
                                                  float width) {
  std::vector<std::string> lines;
  std::string line;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find(' ', start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    const std::string_view word = text.substr(start, end - start);
    std::string tried = line.empty() ? std::string(word) : line + " " + std::string(word);
    if (!line.empty() && paint.TextWidth(tried, kTextSmall) > width) {
      lines.push_back(std::move(line));
      line = std::string(word);
    } else {
      line = std::move(tried);
    }
    start = end + 1;
  }
  if (!line.empty()) {
    lines.push_back(std::move(line));
  }
  return lines;
}

void DrawSlots(const Painter& paint, NpcRefineWindowState& state, const NpcRefineView& view,
               NpcRefineWindowAction& action) {
  if (view.phase != RefinePhase::kReady) {
    return;
  }
  if (view.chosen_material >= 0 &&
      static_cast<std::size_t>(view.chosen_material) < kRefineMaterialSlots) {
    const auto chosen = static_cast<std::size_t>(view.chosen_material);
    paint.Image(view.art.material_chosen[chosen],
                kSlotChosenLeft + static_cast<float>(chosen) * kSlotPitch, kSlotTop);
  }
  if (view.blessing_on) {
    paint.Image(view.art.blessing_chosen, kBlessingChosenLeft, kSlotTop);
  }
  for (std::size_t index = 0; index < view.materials.size() && index < kRefineMaterialSlots;
       ++index) {
    const RefineMaterialView& material = view.materials[index];
    const float left = SlotX(index);
    paint.Image(material.item.icon, left + kSlotIconInset, kSlotIconTop);
    const std::string count = std::to_string(material.owned);
    const std::string tail = "/1";
    const float width = paint.TextWidth(count + tail, kTextBody);
    const float x = left + std::trunc((kSlotCountWidth - width) * 0.5F);
    paint.Text(x, kSlotCountTop, count, kTextBody, material.owned == 0 ? kWarningInk : kCountInk);
    paint.Text(x + paint.TextWidth(count, kTextBody), kSlotCountTop, tail, kTextBody, kCountInk);
    if (static_cast<int>(index) == view.chosen_material) {
      paint.Image(material.item.icon, kAnvilMaterialLeft, kAnvilTop);
    }
  }
  if (view.blessing.needed > 0) {
    paint.Image(view.blessing.item.icon, kBlessingIconLeft, kSlotIconTop);
    const std::string owned = std::to_string(view.blessing.owned);
    const std::string tail = "/" + std::to_string(view.blessing.needed);
    const float width = paint.TextWidth(owned + tail, kTextBody);
    const float x = kBlessingCountLeft + std::trunc((kSlotCountWidth - width) * 0.5F);
    paint.Text(x, kSlotCountTop, owned, kTextBody,
               view.blessing.owned < view.blessing.needed ? kWarningInk : kCountInk);
    paint.Text(x + paint.TextWidth(owned, kTextBody), kSlotCountTop, tail, kTextBody, kCountInk);
    if (view.blessing_on) {
      paint.Image(view.blessing.item.icon, kAnvilBlessingLeft, kAnvilTop);
    }
  }
  // LES CASES SE CLIQUENT, se survolent et s'ouvrent au clic droit.
  for (std::size_t index = 0; index <= kBlessingSlot; ++index) {
    const RefineMaterialView* material = nullptr;
    if (index < view.materials.size() && index < kRefineMaterialSlots) {
      material = &view.materials[index];
    } else if (index == kBlessingSlot && view.blessing.needed > 0) {
      material = &view.blessing;
    }
    if (material == nullptr) {
      continue;
    }
    ImGui::PushID(static_cast<int>(index));
    const HitResult hit =
        paint.Hit("##slot", kSlotChosenLeft + static_cast<float>(index) * kSlotPitch, kSlotTop,
                  kSlotHitWidth, kSlotHitHeight, kOnRelease);
    TradeItemGesture gesture;
    AddLastItemGesture(gesture);
    NoteItemById(gesture, material->item, material->item.item_id, state.item_menu, action);
    if (hit.pressed && !view.held && !ImGui::GetIO().KeyShift) {
      if (index == kBlessingSlot) {
        action.toggle_blessing = true;
      } else {
        action.pick_material = static_cast<int>(index);
      }
    }
    ImGui::PopID();
  }
}

void DrawPiece(const Painter& paint, NpcRefineWindowState& state, const NpcRefineView& view,
               std::uint16_t piece_slot, NpcRefineWindowAction& action) {
  if (view.piece.item_id == 0) {
    return;
  }
  paint.Image(view.piece.icon, kPieceIconLeft, kPieceIconTop);
  paint.Image(view.art.grade_badge, kPieceIconLeft, kGradeBadgeTop);
  static_cast<void>(paint.Hit("##piece", kPieceZoneLeft, kPieceZoneTop, kPieceZoneSide,
                              kPieceZoneSide, kOnRelease));
  TradeItemGesture gesture;
  AddLastItemGesture(gesture);
  NoteItemBySlot(gesture, view.piece, piece_slot, state.item_menu, action);
  if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !view.held) {
    action.remove_piece = true;
  }
}

void DrawTexts(const Painter& paint, const NpcRefineView& view) {
  if (!view.caption.empty()) {
    paint.TextCentered(0.0F, kFrameWidth, IsResult(view.phase) ? kResultCaptionTop : kCaptionTop,
                       view.caption, kTextBody, kCaptionInk, true);
  }
  if (view.headline.empty()) {
    return;
  }
  const std::string whole = view.headline_rate.empty() ? std::string(view.headline)
                                                       : std::string(view.headline) + " " +
                                                             std::string(view.headline_rate);
  const float width = paint.TextWidth(whole, kTextBody, true);
  const float left = std::trunc((kFrameWidth - width) * 0.5F);
  paint.Text(left, kHeadlineTop, view.headline, kTextBody, kHeadlineInk, true);
  if (!view.headline_rate.empty()) {
    paint.TextRight(left + width, kHeadlineTop, view.headline_rate, kTextBody, kRateInk, true);
  }
}

// UN BOUTON-IMAGE : son visage, et vrai au relâché sur lui quand il est allumé.
bool ImageButton(const Painter& paint, const char* id, std::span<const SkinImage> faces, float left,
                 float top, bool lit, bool* pressed_look) {
  const SkinImage& rest = faces[kFaceRest];
  const float width = rest.usable() ? rest.width : 0.0F;
  const float height = rest.usable() ? rest.height : 0.0F;
  const HitResult hit = paint.Hit(id, left, top, width, height, kOnRelease);
  const bool pressed = lit && hit.held && hit.hovered;
  std::size_t face = pressed ? kFacePressed : kFaceRest;
  if (!lit && faces.size() > kFaceOff && faces[kFaceOff].usable()) {
    face = kFaceOff;
  }
  paint.Image(faces[face], left, top);
  *pressed_look = pressed;
  return lit && hit.pressed;
}

void DrawButtons(const Painter& paint, const NpcRefineView& view, NpcRefineWindowAction& action) {
  bool pressed = false;
  if (!view.after_result) {
    const bool lit = view.refine_lit && !view.held;
    if (ImageButton(paint, "##refine", view.art.refine_button, kRefineLeft, kRefineTop, lit,
                    &pressed)) {
      action.refine = true;
      action.choice_seq = view.choice_seq;
    }
    const float drop = pressed ? kPressedDrop : 0.0F;
    const float width = view.art.refine_button[kFaceRest].width;
    paint.TextCentered(kRefineLeft, width, kRefineTop + kRefineLabelDrop + drop, view.refine_label,
                       kTextBody, lit ? kButtonInk : kButtonOffInk, true);
    if (lit) {
      paint.TextRight(kRefineLeft + kRefineCostRight, kRefineTop + kRefineCostDrop + drop,
                      view.refine_cost, kTextBody, kCostInk, true);
    }
    return;
  }
  if (ImageButton(paint, "##back", view.art.back_button, kBackLeft, kResultButtonTop, !view.held,
                  &pressed)) {
    action.back = true;
  }
  float drop = pressed ? kPressedDrop : 0.0F;
  paint.TextCentered(kBackLeft, view.art.back_button[kFaceRest].width,
                     kResultButtonTop + kResultLabelDrop + drop, view.back_label, kTextBody,
                     view.success_look ? kSuccessButtonInk : kButtonInk, true);
  const bool again_lit = view.again_lit && !view.held;
  if (ImageButton(paint, "##again", view.art.again_button, kAgainLeft, kResultButtonTop, again_lit,
                  &pressed)) {
    action.again = true;
    action.choice_seq = view.choice_seq;
  }
  drop = pressed ? kPressedDrop : 0.0F;
  const float width = view.art.again_button[kFaceRest].width;
  const ImU32 ink = view.success_look ? kSuccessButtonInk : (again_lit ? kButtonInk : kAgainOffInk);
  if (!again_lit) {
    paint.TextCentered(kAgainLeft, width, kResultButtonTop + kResultLabelDrop + drop,
                       view.again_label, kTextBody, ink, true);
    return;
  }
  paint.TextCentered(kAgainLeft, width, kResultButtonTop + kAgainLabelDrop + drop, view.again_label,
                     kTextBody, ink, true);
  paint.TextCentered(kAgainLeft, width, kResultButtonTop + kAgainRateDrop + drop, view.again_rate,
                     kTextSmall, kCountInk);
  paint.TextCentered(kAgainLeft, width, kResultButtonTop + kAgainCostDrop + drop, view.again_cost,
                     kTextSmall, kCostInk, true);
}

void DrawFoot(const Painter& paint, NpcRefineWindowState& state, const NpcRefineView& view,
              const SkinArt& art) {
  if (!view.notice.empty()) {
    paint.Image(view.art.notice_icon, kNoticeLeft, kFootTop + kNoticeIconTop);
    const std::vector<std::string> lines =
        WrapNotice(paint, view.notice, kNoticeWidth - kNoticeTextInset);
    const float shown = std::min(static_cast<float>(lines.size()), kNoticeLinesMost);
    const float top = kFootTop + std::trunc((kNoticeHeight - shown * kNoticeLineHeight) * 0.5F);
    for (std::size_t row = 0; static_cast<float>(row) < shown; ++row) {
      paint.Text(kNoticeLeft + kNoticeTextInset, top + static_cast<float>(row) * kNoticeLineHeight,
                 lines[row], kTextSmall, view.notice_warns ? kWarningInk : kNoticeInk);
    }
    if (lines.size() > static_cast<std::size_t>(kNoticeLinesMost) &&
        ImGui::IsMouseHoveringRect(
            paint.At(kNoticeLeft, kFootTop),
            paint.At(kNoticeLeft + kNoticeWidth, kFootTop + kNoticeHeight))) {
      SkinTooltip(std::string(view.notice).c_str());
    }
  }
  ImGui::SetCursorScreenPos(paint.At(kCancelLeft, kFootTop));
  const bool lit = view.cancel_lit && !view.held;
  if (!lit) {
    ImGui::BeginDisabled();
  }
  if (SkinButton(std::string(view.cancel_label).c_str(), art,
                 ImVec2(kCancelWidth * paint.scale(), 0.0F))) {
    state.open = false;
  }
  if (!lit) {
    ImGui::EndDisabled();
  }
}

// UNE PIÈCE LÂCHÉE DEPUIS LE SAC, n'importe où sur le cadre.
void TakeDroppedPiece(const Painter& paint, const NpcRefineView& view,
                      NpcRefineWindowAction& action) {
  const ImRect frame(paint.At(0.0F, kTitlePixels), paint.At(kFrameWidth, kFrameHeight));
  if (!ImGui::BeginDragDropTargetCustom(frame, ImGui::GetID("##piece_drop"))) {
    return;
  }
  const RefinePieceView* piece = nullptr;
  if (const ImGuiPayload* payload = ImGui::GetDragDropPayload();
      payload != nullptr && payload->IsDataType(kItemDragPayload) &&
      payload->DataSize == static_cast<int>(sizeof(ItemDrag))) {
    ItemDrag carried;
    std::memcpy(&carried, payload->Data, sizeof(carried));
    if (carried.from == ItemHolder::kInventory) {
      for (const RefinePieceView& row : view.pieces) {
        if (row.client_slot == carried.client_slot) {
          piece = &row;
        }
      }
    }
  }
  if (piece == nullptr) {
    SkinTooltip(core::Tr("Cette pièce ne s'affine pas ici."));
  } else if (!piece->refusal.empty()) {
    SkinTooltip(std::string(piece->refusal).c_str());
  }
  if (const std::optional<ItemDrag> dropped = AcceptItemDrag();
      dropped.has_value() && piece != nullptr && piece->refusal.empty() && !view.held) {
    action.choose_slot = piece->client_slot;
  }
  ImGui::EndDragDropTarget();
}

void DrawFrame(const Painter& paint, NpcRefineWindowState& state, const NpcRefineView& view,
               std::uint16_t piece_slot, const SkinArt& art, NpcRefineWindowAction& action) {
  paint.Frame(0.0F, kTitlePixels, kFrameWidth, kOutlineHeight, kOutline);
  paint.Image(view.art.background, kBackgroundLeft, kTitlePixels);
  DrawSlots(paint, state, view, action);
  DrawPiece(paint, state, view, piece_slot, action);
  DrawTexts(paint, view);
  DrawButtons(paint, view, action);
  DrawFoot(paint, state, view, art);
  // LE CORPS ARRÊTE LES CLICS : rien ne passe au monde sous la fenêtre.
  static_cast<void>(
      paint.Hit("##corps", 0.0F, kTitlePixels, kFrameWidth, kFrameHeight - kTitlePixels));
  TakeDroppedPiece(paint, view, action);
}

void DrawPieceRow(NpcRefineWindowState& state, const RefinePieceView& row, bool held,
                  const SkinArt& art, NpcRefineWindowAction& action) {
  const char* label = row.chosen ? core::Tr("Posée") : core::Tr("Poser");
  const float button = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0F;
  NoteItemBySlot(DrawTradeItemBefore(row.item, button), row.item, row.client_slot, state.item_menu,
                 action);
  const bool off = held || row.chosen || !row.refusal.empty();
  if (off) {
    ImGui::BeginDisabled();
  }
  if (SkinSmallButton(label, art)) {
    action.choose_slot = row.client_slot;
  }
  if (off) {
    ImGui::EndDisabled();
  }
  if (!row.refusal.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltip(std::string(row.refusal).c_str());
  }
}

void DrawPieces(const Painter& paint, NpcRefineWindowState& state, const NpcRefineView& view,
                const SkinArt& art, NpcRefineWindowAction& action) {
  const float left = kFrameWidth + kPiecesGap;
  const float height = kFrameHeight - kTitlePixels;
  ImGui::SetCursorScreenPos(paint.At(left, kTitlePixels));
  if (state.pieces_folded) {
    if (SkinSmallButton(">>##unfold", art)) {
      state.pieces_folded = false;
    }
    if (ImGui::IsItemHovered()) {
      SkinTooltip(std::string(view.pieces_title).c_str());
    }
    return;
  }
  const ImVec2 size((kPiecesWidth - kPiecesGap) * paint.scale(), height * paint.scale());
  ImGui::BeginChild("##npc_refine_pieces", size, ImGuiChildFlags_Borders);
  if (SkinSmallButton("<<##fold", art)) {
    state.pieces_folded = true;
  }
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(std::string(view.pieces_title).c_str());
  ImGui::Separator();
  for (std::size_t index = 0; index < view.pieces.size(); ++index) {
    ImGui::PushID(static_cast<int>(index));
    DrawPieceRow(state, view.pieces[index], view.held, art, action);
    ImGui::PopID();
  }
  if (view.pieces.empty()) {
    ImGui::TextDisabled("%s", std::string(view.pieces_empty).c_str());
  }
  PaintWindowScrollbar(art);
  ImGui::EndChild();
}

}  // namespace

void OpenNpcRefineOn(NpcRefineWindowState& state, std::uint32_t opening_seq) {
  state.open = true;
  state.opening_seen = opening_seq;
}

NpcRefineWindowAction DrawNpcRefineWindow(NpcRefineWindowState& state, const NpcRefineView& view,
                                          const SkinArt& art, ItemLinkFacts link_facts) {
  NpcRefineWindowAction action;
  if (!state.open) {
    return action;
  }
  const float scale = Scale();
  const float width =
      kFrameWidth + (state.pieces_folded ? kFoldedWidth + kPiecesGap : kPiecesWidth);
  const float body = kFrameHeight - kTitlePixels;
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver,
                          ImVec2(0.5F, 0.5F));
  // ⚠ LA LARGEUR SE POSE, LA HAUTEUR S'AJUSTE AU CORPS, comme la fenêtre
  // d'équipement : la barre réelle suit son art et la police.
  ImGui::SetNextWindowSize(ImVec2(width * scale, 0.0F), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                                      ImGuiWindowFlags_NoScrollWithMouse |
                                      ImGuiWindowFlags_NoCollapse;
  static WindowName name("Affinage", kNpcRefineWindowId);
  const bool shown = BeginSkinnedWindow(name.Get(), &state.open, art, SkinnedTitle::kBar, kFlags);
  if (shown && state.open) {
    ImGuiWindow* const window = ImGui::GetCurrentWindow();
    // L'ORIGINE EST CELLE DE LA FENÊTRE DU JEU, barre comprise.
    const Painter paint(
        window->DrawList,
        ImVec2(window->Pos.x, window->Pos.y + window->TitleBarHeight - kTitlePixels * scale), scale,
        PaintingLook().paper);
    paint.PushClip(0.0F, kTitlePixels, kFrameWidth, body);
    DrawFrame(paint, state, view, view.piece_slot, art, action);
    paint.PopClip();
    DrawPieces(paint, state, view, art, action);
    if (const ChatLinkAsk chosen = DrawTradeItemMenu(kItemMenuId, state.item_menu, link_facts);
        chosen.gesture != ChatLinkGesture::kNothing) {
      action.describe_id = chosen.item_id;
      action.describe_slot = static_cast<std::uint16_t>(chosen.token);
      action.item_gesture = chosen.gesture;
    }
    // LE CONTENU VAUT LE CORPS, sous la barre réelle.
    ImGui::SetCursorScreenPos(ImVec2(window->Pos.x, window->Pos.y + window->TitleBarHeight));
    ImGui::Dummy(ImVec2(width * scale, std::ceil(body * scale)));
  }
  EndSkinnedWindow();
  ImGui::PopStyleVar();
  if (!state.open) {
    action = NpcRefineWindowAction{.close = true};
  }
  return action;
}

}  // namespace ro::ui
