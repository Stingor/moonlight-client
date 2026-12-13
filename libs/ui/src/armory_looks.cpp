// L'onglet Looks de l'armurerie : la collection des costumes, ses filtres, ses
// paliers et sa grille de vignettes. Le modèle est dans `armory_look_model.cpp`.

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "ro/core/i18n.h"
#include "ro/ui/armory_look_model.h"
#include "ro/ui/armory_view.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/skin_popup.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"

#include "armory_parts.h"
#include "ui_scale.h"
#include "ui_text.h"

namespace ro::ui {
namespace {

// Le libellé d'un filtre d'acquisition.
[[nodiscard]] const char* OwnershipLabel(ArmoryLookOwnership ownership) {
  switch (ownership) {
    case ArmoryLookOwnership::kAll:
      return core::Tr("Tous");
    case ArmoryLookOwnership::kAcquired:
      return core::Tr("Acquis");
    case ArmoryLookOwnership::kMissing:
      return core::Tr("Manquants");
  }
  return "";
}
// Les tris, dans l'ordre de `ArmoryLookSort`.
constexpr std::array<const char*, kArmoryLookSortCount> kSortLabels = {
    core::TrText("Nom"), core::TrText("Emplacement"), core::TrText("Acquis d'abord")};
// La largeur du choix du tri, en pixels d'art.
constexpr float kSortComboPixels = 130.0F;

// LA VIGNETTE, en pixels d'art : la boîte du mannequin réduite aux trois
// quarts, ses proportions gardées.
constexpr float kVignetteScale = 0.75F;
constexpr float kTilePaddingPixels = 4.0F;
constexpr float kTileGapPixels = 6.0F;
constexpr float kTileRoundingPixels = 5.0F;
constexpr ImU32 kTileFill = IM_COL32(0, 0, 0, 14);
constexpr ImU32 kTileEdge = IM_COL32(0, 0, 0, 70);
// Un look acquis : un filet de la couleur d'une pièce rangée.
constexpr ImU32 kTileEdgeAcquired = IM_COL32(86, 168, 92, 255);
// La vignette d'une couleur pleine : multipliée par rien.
constexpr ImU32 kVignetteUntinted = IM_COL32(255, 255, 255, 255);

// LA FORME D'ATTENTE d'une vignette pas encore peinte, en fractions de la
// boîte : la tête, le buste.
constexpr ImU32 kWaitingShape = IM_COL32(0, 0, 0, 34);
constexpr float kHeadCenterY = 0.30F;
constexpr float kHeadRadius = 0.13F;
constexpr float kBodyTop = 0.46F;
constexpr float kBodyBottom = 0.86F;
constexpr float kBodyHalfWidth = 0.17F;
// L'icône d'un look sans sprite s'agrandit au plus de tant.
constexpr float kIconMostZoom = 2.0F;

// LA BARRE DES PALIERS : sa piste, son remplissage, la marque d'un palier
// atteint et celle d'un palier à venir.
constexpr float kTierBarPixels = 8.0F;
constexpr float kTierBarRoundingPixels = 3.0F;
constexpr float kTierMarkHalfWidthPixels = 1.5F;
constexpr float kTierMarkOverhangPixels = 2.0F;
constexpr ImU32 kTierBarTrack = IM_COL32(0, 0, 0, 40);
constexpr ImU32 kTierBarFill = IM_COL32(86, 168, 92, 255);
constexpr ImU32 kTierMarkReached = IM_COL32(214, 170, 60, 255);
constexpr ImU32 kTierMarkAhead = IM_COL32(70, 70, 70, 255);
// LA BORNE DE L'INFOBULLE DES PALIERS, en pixels d'interface : une ligne
// entière y tient ; au-delà, la récompense passe à la ligne.
constexpr float kTierTooltipWidestPixels = 640.0F;
constexpr float kPercent = 100.0F;

[[nodiscard]] ImVec2 VignetteSize() {
  return ImVec2(Px(kArmoryMannequinWidthPixels * kVignetteScale),
                Px(kArmoryMannequinHeightPixels * kVignetteScale));
}

[[nodiscard]] ImVec2 TileSize() {
  const ImVec2 vignette = VignetteSize();
  const float padding = Px(kTilePaddingPixels);
  return ImVec2(
      vignette.x + 2.0F * padding,
      vignette.y + 2.0F * padding + ImGui::GetStyle().ItemSpacing.y + ImGui::GetTextLineHeight());
}

// LA RAISON QUI GRISE « Ranger tous les costumes », ou rien s'il est permis.
const char* StoreCostumesRefusal(const ArmoryView& armory) {
  if (ArmoryGesturesShut(armory)) {
    return core::Tr("L'armurerie n'est pas encore tenue.");
  }
  if (!armory.organize) {
    return core::Tr("Ce serveur ne range pas plusieurs pièces d'un seul geste.");
  }
  if (armory.unworn_costume_slots.empty()) {
    return core::Tr(
        "Aucun costume de l'Inventory à ranger : un costume porté ou favori y "
        "reste.");
  }
  return nullptr;
}

// « RANGER TOUS LES COSTUMES » de l'Inventory, ni portés ni favoris, par le
// geste groupé ; sur la ligne s'il y tient, à la suivante sinon.
void DrawStoreCostumesButton(const ArmoryView& armory, const SkinArt& art,
                             ArmoryWindowAction& action) {
  std::array<char, 96> label = {};
  std::snprintf(label.data(), label.size(), "%s (%zu)###ranger_costumes",
                core::Tr("Ranger tous les costumes"), armory.unworn_costume_slots.size());
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x < SkinSmallButtonWidth(label.data(), art)) {
    ImGui::NewLine();
  }
  const char* const refusal = StoreCostumesRefusal(armory);
  ImGui::BeginDisabled(refusal != nullptr);
  if (SkinSmallButton(label.data(), art)) {
    action.verb = ArmoryVerb::kDepositMany;
    action.entries.assign(armory.unworn_costume_slots.begin(), armory.unworn_costume_slots.end());
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s", refusal != nullptr
                                ? refusal
                                : core::Tr("Range dans l'armurerie tous les costumes de "
                                           "l'Inventory que ce personnage ne porte pas. Les "
                                           "costumes favoris restent dans l'Inventory.\n\nUn "
                                           "seul : Alt + clic droit sur lui dans l'Inventory, "
                                           "l'armurerie ouverte."));
  }
}

// LA RAISON QUI GRISE « Débloquer les looks rangés », ou rien s'il est permis.
const char* UnlockLooksRefusal(const ArmoryView& armory, const ArmoryLooksView& view,
                               std::size_t unlockable) {
  if (ArmoryGesturesShut(armory)) {
    return core::Tr("L'armurerie n'est pas encore tenue.");
  }
  if (!view.wardrobe) {
    return core::Tr("Ce serveur ne sert pas la garde-robe.");
  }
  if (view.unlocks_waiting > 0) {
    return core::Tr("Les looks se débloquent un par un : la suite arrive.");
  }
  if (view.wardrobe_pending) {
    return core::Tr("Un geste de la garde-robe attend sa réponse.");
  }
  if (unlockable == 0) {
    return core::Tr(
        "Aucun look manquant n'a de costume rangé libre dans l'armurerie : rangez-en, puis "
        "revenez ici.");
  }
  return nullptr;
}

// « DÉBLOQUER LES LOOKS RANGÉS » : chaque look manquant dont un costume est
// rangé libre, en un geste qu'une boîte fait confirmer. Pendant qu'il court, le
// bouton dit ce qui reste.
void DrawUnlockLooksButton(ArmoryLooksState& looks, const ArmoryView& armory,
                           const ArmoryLooksView& view, const SkinArt& art) {
  const std::vector<std::uint32_t> pieces = ArmoryUnlockablePieces(view);
  std::array<char, 128> label = {};
  if (view.unlocks_waiting > 0) {
    std::snprintf(label.data(), label.size(), "%s (%zu)###debloquer_looks",
                  core::Tr("Déblocage en cours"), view.unlocks_waiting);
  } else {
    std::snprintf(label.data(), label.size(), "%s (%zu)###debloquer_looks",
                  core::Tr("Débloquer les looks rangés"), pieces.size());
  }
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x < SkinSmallButtonWidth(label.data(), art)) {
    ImGui::NewLine();
  }
  const char* const refusal = UnlockLooksRefusal(armory, view, pieces.size());
  ImGui::BeginDisabled(refusal != nullptr);
  if (SkinSmallButton(label.data(), art)) {
    looks.unlock_all_asked = pieces;
    looks.unlock_all_box_due = true;
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s", refusal != nullptr
                                ? refusal
                                : core::Tr("Débloque d'un coup chaque look manquant dont un "
                                           "costume est rangé libre dans l'armurerie. Chacun de "
                                           "ces costumes se lie au compte : c'est définitif."));
  }
}

// LES FILTRES D'ACQUISITION, avec leur compte, « Ranger tous les costumes »,
// « Débloquer les looks rangés », puis le tri calé à droite.
void DrawOwnershipLine(ArmoryLooksState& looks, const ArmoryView& armory, const SkinArt& art,
                       ArmoryWindowAction& action) {
  std::array<char, 96> label = {};
  for (std::size_t rank = 0; rank < kArmoryLookOwnershipCount; ++rank) {
    const auto ownership = static_cast<ArmoryLookOwnership>(rank);
    std::snprintf(label.data(), label.size(), "%s (%d)###acquisition%zu", OwnershipLabel(ownership),
                  looks.ownership_counts[rank], rank);
    if (rank > 0) {
      ImGui::SameLine();
    }
    if (SkinSmallToggleButton(label.data(), looks.ownership == ownership, art)) {
      looks.ownership = ownership;
    }
  }
  DrawStoreCostumesButton(armory, art, action);
  DrawUnlockLooksButton(looks, armory, *armory.looks, art);
  const char* const sort_title = core::Tr("Tri");
  const float sort_width =
      ImGui::CalcTextSize(sort_title).x + ImGui::GetStyle().ItemSpacing.x + Px(kSortComboPixels);
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x >= sort_width) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sort_width);
  } else {
    ImGui::NewLine();
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(sort_title);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(Px(kSortComboPixels));
  int chosen = static_cast<int>(looks.sort);
  if (SkinCombo("##tri_looks", &chosen, kSortLabels, art)) {
    looks.sort = static_cast<ArmoryLookSort>(chosen);
  }
}

// UN FILTRE PAR EMPLACEMENT, avec ses acquis sur son total. Les boutons passent
// à la ligne plutôt que de sortir de la fenêtre.
void DrawSlotFilters(ArmoryLooksState& looks, const SkinArt& art) {
  const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  std::array<char, 96> label = {};
  float next_x = 0.0F;
  for (std::size_t rank = 0; rank <= kArmoryLookSlotCount; ++rank) {
    // Le rang zéro est « Tout », les emplacements suivent.
    const bool all = rank == 0;
    const auto slot = static_cast<ArmoryLookSlot>(all ? 0 : rank - 1);
    if (all) {
      std::snprintf(label.data(), label.size(), "%s###emplacement%zu", core::Tr("Tout"), rank);
    } else {
      std::snprintf(label.data(), label.size(), "%s %d/%d###emplacement%zu",
                    ArmoryLookSlotFilterLabel(slot), looks.slot_acquired[rank - 1],
                    looks.slot_total[rank - 1], rank);
    }
    const float width = SkinSmallButtonWidth(label.data(), art);
    if (rank > 0 && next_x + width <= right) {
      ImGui::SameLine();
    }
    const bool active = all ? !looks.slot.has_value() : looks.slot == slot;
    if (SkinSmallToggleButton(label.data(), active, art)) {
      if (all) {
        looks.slot.reset();
      } else {
        looks.slot = slot;
      }
    }
    next_x = ImGui::GetItemRectMax().x + gap;
  }
}

// L'infobulle de la barre : chaque palier, atteint ou non, en trois colonnes
// alignées — son seuil, son nom, ce qu'il rapporte. Elle s'élargit à ses
// lignes jusqu'à sa borne ; au-delà, le nom et la récompense passent à la
// ligne dans leur colonne. Rien n'y est rogné, à aucune échelle, dans aucune
// langue ni aucune taille d'écran.
void DrawTiersTooltip(std::span<const ArmoryLookTierView> tiers, int acquired) {
  std::vector<const ArmoryLookTierView*> sorted;
  sorted.reserve(tiers.size());
  for (const ArmoryLookTierView& tier : tiers) {
    sorted.push_back(&tier);
  }
  std::ranges::stable_sort(sorted, {}, &ArmoryLookTierView::threshold);
  const float bound = std::min(Px(kTierTooltipWidestPixels),
                               ImGui::GetIO().DisplaySize.x * kSkinnedTooltipScreenShare);
  if (!BeginSkinTooltip(bound)) {
    return;
  }
  std::vector<std::string> counts;
  counts.reserve(sorted.size());
  ArmoryTierColumns natural;
  for (const ArmoryLookTierView* tier : sorted) {
    counts.push_back(ArmoryLookTierCountLabel(*tier));
    natural.count = std::max(natural.count, TextWidth(counts.back()));
    natural.name = std::max(natural.name, TextWidth(tier->name));
    natural.reward = std::max(natural.reward, TextWidth(tier->reward));
  }
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const ArmoryTierColumns columns =
      ArmoryTierColumnsWithin(natural, gap, bound - 2.0F * ImGui::GetStyle().WindowPadding.x);
  const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  for (std::size_t rank = 0; rank < sorted.size(); ++rank) {
    const ArmoryLookTierView& tier = *sorted[rank];
    const ImU32 color = tier.threshold <= acquired ? kTierMarkReached : faint;
    const float start = ImGui::GetCursorPosX();
    ColoredText(color, counts[rank]);
    const float name_x = start + columns.count + gap;
    ImGui::SameLine(name_x);
    ImGui::PushTextWrapPos(name_x + columns.name);
    ColoredText(color, tier.name);
    ImGui::PopTextWrapPos();
    if (!tier.reward.empty()) {
      const float reward_x = start + columns.count + columns.name + 2.0F * gap;
      ImGui::SameLine(reward_x);
      ImGui::PushTextWrapPos(reward_x + columns.reward);
      FaintText(tier.reward);
      ImGui::PopTextWrapPos();
    }
  }
  EndSkinTooltip();
}

// LE BILAN ET LES PALIERS : les acquis sur le total, la barre où chaque palier
// a sa marque, et le prochain palier.
void DrawTierBar(const ArmoryLooksState& looks, const ArmoryLooksView& view) {
  const ArmoryLookTally& tally = looks.tally;
  const ArmoryLookTierProgress progress = ArmoryLookTierProgressOf(view.tiers, tally.acquired);
  const float percent = tally.total > 0 ? kPercent * static_cast<float>(tally.acquired) /
                                              static_cast<float>(tally.total)
                                        : 0.0F;
  std::array<char, 128> left = {};
  std::snprintf(left.data(), left.size(), core::Tr("Collection : %d / %d · %.1f %%"),
                tally.acquired, tally.total, static_cast<double>(percent));
  ImGui::TextUnformatted(left.data());
  if (!view.tiers.empty()) {
    std::array<char, 96> right = {};
    std::snprintf(right.data(), right.size(), core::Tr("Paliers : %d / %d"), progress.reached,
                  static_cast<int>(view.tiers.size()));
    const float right_width = ImGui::CalcTextSize(right.data()).x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        std::max(ImGui::GetCursorPosX(),
                 ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - right_width));
    ImGui::TextUnformatted(right.data());
  }

  // L'ÉCHELLE DE LA BARRE : le catalogue, ou le plus haut palier s'il le
  // dépasse — un palier hors d'atteinte reste au bout.
  int scale = tally.total;
  for (const ArmoryLookTierView& tier : view.tiers) {
    scale = std::max(scale, tier.threshold);
  }
  const ImVec2 top = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float bar = Px(kTierBarPixels);
  const float overhang = Px(kTierMarkOverhangPixels);
  ImGui::InvisibleButton("##paliers", ImVec2(width, bar + 2.0F * overhang));
  if (ImGui::IsItemHovered() && !view.tiers.empty()) {
    DrawTiersTooltip(view.tiers, tally.acquired);
  }
  ImDrawList* const into = ImGui::GetWindowDrawList();
  const ImVec2 track_top(top.x, top.y + overhang);
  const ImVec2 track_end(top.x + width, track_top.y + bar);
  into->AddRectFilled(track_top, track_end, kTierBarTrack, Px(kTierBarRoundingPixels));
  const auto x_of = [&](int count) {
    return scale > 0 ? top.x + width * static_cast<float>(count) / static_cast<float>(scale)
                     : top.x;
  };
  if (tally.acquired > 0) {
    into->AddRectFilled(track_top, ImVec2(x_of(tally.acquired), track_end.y), kTierBarFill,
                        Px(kTierBarRoundingPixels));
  }
  const float half = Px(kTierMarkHalfWidthPixels);
  for (const ArmoryLookTierView& tier : view.tiers) {
    const float x = std::clamp(x_of(tier.threshold), top.x + half, top.x + width - half);
    into->AddRectFilled(ImVec2(x - half, top.y), ImVec2(x + half, track_end.y + overhang),
                        tier.threshold <= tally.acquired ? kTierMarkReached : kTierMarkAhead);
  }

  if (view.tiers.empty()) {
    return;
  }
  if (progress.next != nullptr) {
    FaintWrapped(ArmoryLookNextTierLabel(*progress.next, tally.acquired).c_str());
  } else {
    FaintText(core::Tr("Tous les paliers sont atteints."));
  }
}

// OÙ EST LA PIÈCE D'UN LOOK, avec les mots de la légende.
[[nodiscard]] std::string LookPieceLine(const ArmoryLookView& look) {
  switch (look.piece_where) {
    case ArmoryLookPieceWhere::kStored:
      return core::Tr("Sa pièce est rangée dans l'armurerie.");
    case ArmoryLookPieceWhere::kOnMe:
      return core::Tr("Sa pièce est sur moi.");
    case ArmoryLookPieceWhere::kElsewhere: {
      if (look.piece_holder.empty()) {
        return core::Tr("Sa pièce est sur un autre perso.");
      }
      const std::string holder(look.piece_holder);
      std::array<char, 160> text = {};
      std::snprintf(text.data(), text.size(), core::Tr("Sa pièce est sur %s, un autre perso."),
                    holder.c_str());
      return text.data();
    }
    case ArmoryLookPieceWhere::kNone:
      return core::Tr("Aucune de ses pièces n'est dans l'armurerie.");
  }
  return {};
}

// L'infobulle d'un look : son nom, son emplacement, et ce qu'il faut savoir de
// son acquisition — acquis, où est sa pièce.
void DrawLookTooltip(const ArmoryLooksView& view, const ArmoryLookView& look) {
  if (!BeginSkinTooltip()) {
    return;
  }
  // REPLIÉE À LA LARGEUR DE LA BULLE, marges ôtées : la bulle ne s'élargit pas
  // au-delà de sa borne, et une ligne plus longue y serait rognée.
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kSkinnedTooltipWidest -
                         2.0F * ImGui::GetStyle().WindowPadding.x);
  Unformatted(look.name);
  FaintText(ArmoryLookSlotLabel(look.slot));
  if (look.acquired) {
    ColoredText(kTileEdgeAcquired, core::Tr("Acquis par le compte."));
    Unformatted(LookPieceLine(look));
    FaintText(core::Tr("Il reste dans la collection, que le costume soit rangé ou non."));
  } else if (!view.wardrobe) {
    FaintText(
        core::Tr("Pas encore acquis : ranger son costume ne l'ouvre plus, un déblocage viendra."));
  } else {
    FaintText(core::Tr("Pas encore acquis."));
  }
  if (view.wardrobe) {
    DrawArmoryWardrobeTooltip(view, look);
  }
  ImGui::PopTextWrapPos();
  EndSkinTooltip();
}

// L'ICÔNE D'UN LOOK SANS SPRITE, au milieu de la boîte, agrandie d'un nombre
// entier de fois pour rester nette.
void DrawIcon(ImDrawList* into, const ArmoryLookView& look, ImVec2 top_left, ImVec2 size,
              ImU32 tint) {
  const float fit = std::min(size.x / look.icon.width, size.y / look.icon.height);
  const float zoom = std::clamp(std::floor(fit), 1.0F, kIconMostZoom);
  const float width = look.icon.width * zoom;
  const float height = look.icon.height * zoom;
  const ImVec2 center(top_left.x + size.x * 0.5F, top_left.y + size.y * 0.5F);
  into->AddImage(look.icon.id, ImVec2(center.x - width * 0.5F, center.y - height * 0.5F),
                 ImVec2(center.x + width * 0.5F, center.y + height * 0.5F), ImVec2(0.0F, 0.0F),
                 ImVec2(1.0F, 1.0F), tint);
}

}  // namespace

void DrawArmoryDoll(ImDrawList* into, const SkinImage& image, const DollOverlay& effect,
                    bool has_effect, ImVec2 top_left, ImVec2 size, ImU32 tint) {
  const ImVec2 far(top_left.x + size.x, top_left.y + size.y);
  const float middle = top_left.x + size.x * 0.5F;
  const float fit = std::min(size.x / image.width, size.y / image.height);
  const float shrink = has_effect ? kArmoryLookEffectDollScale : 1.0F;
  const float width = std::floor(image.width * fit * shrink);
  const float height = std::floor(image.height * fit * shrink);
  const float feet_y =
      far.y - (has_effect ? std::floor(image.height * fit * kArmoryLookEffectDollLift) : 0.0F);
  // Le rappel suit la boîte de l'image, et la boîte le coupe.
  DollOverlayCall call{.painter = effect.painter,
                       .min = ImVec2(middle - width * 0.5F, feet_y - height),
                       .max = ImVec2(middle + width * 0.5F, feet_y),
                       .pass = DollOverlayPass::kBehind};
  into->PushClipRect(top_left, far, true);
  PaintDollOverlay(into, effect, call);
  into->AddImage(image.id, call.min, call.max, ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F), tint);
  call.pass = DollOverlayPass::kFront;
  PaintDollOverlay(into, effect, call);
  into->PopClipRect();
}

void DrawArmoryLookVignette(ImDrawList* into, const ArmoryLookView& look, ImVec2 top_left,
                            ImVec2 size, ImU32 tint) {
  if (!look.has_sprite && !look.has_effect) {
    if (look.icon.usable()) {
      DrawIcon(into, look, top_left, size, tint);
    }
    return;
  }
  if (look.vignette.usable()) {
    DrawArmoryDoll(into, look.vignette, look.effect, look.has_effect, top_left, size, tint);
    return;
  }
  const float middle = top_left.x + size.x * 0.5F;
  const float unit = std::min(size.x, size.y);
  into->AddCircleFilled(ImVec2(middle, top_left.y + size.y * kHeadCenterY), unit * kHeadRadius,
                        kWaitingShape);
  into->AddRectFilled(ImVec2(middle - unit * kBodyHalfWidth, top_left.y + size.y * kBodyTop),
                      ImVec2(middle + unit * kBodyHalfWidth, top_left.y + size.y * kBodyBottom),
                      kWaitingShape, unit * kBodyHalfWidth * 0.5F);
}

namespace {

// LA VIGNETTE D'UNE TUILE : en couleur, ou en silhouette quand le look manque.
void DrawVignette(ImDrawList* into, const ArmoryLookView& look, ImVec2 top_left, ImVec2 size) {
  DrawArmoryLookVignette(into, look, top_left, size,
                         look.acquired ? kVignetteUntinted : kArmoryLookSilhouetteTint);
}

// UNE VIGNETTE DE LA GRILLE : le personnage coiffé du look, son nom dessous.
// Seuls la survoler et son menu répondent ; les gestes de la garde-robe y sont
// des intentions.
void DrawTile(ArmoryLooksState& looks, const ArmoryLooksView& view, const ArmoryLookView& look,
              ImVec2 size, bool gestures_open, std::string_view& show_piece,
              ArmoryWindowAction& action) {
  ImGui::PushID(static_cast<int>(look.item_id));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##look", size);
  if (ImGui::IsItemHovered()) {
    action.hovered_look = look.item_id;
    DrawLookTooltip(view, look);
  }
  if (BeginSkinPopupContextItem("menu")) {
    ImGui::TextDisabled("%s", std::string(look.name).c_str());
    ImGui::Separator();
    if (ImGui::MenuItem(core::Tr("Décrire"))) {
      action.describe_id = look.item_id;
    }
    // « VOIR LA PIÈCE » : l'onglet Pièces, cherchant son nom.
    if (ImGui::MenuItem(core::Tr("Voir la pièce"), nullptr, false,
                        look.piece_where != ArmoryLookPieceWhere::kNone)) {
      show_piece = look.piece_name;
    }
    DrawArmoryWardrobeMenu(looks, view, look, gestures_open, action);
    EndSkinPopup();
  }
  if (ImGui::IsPopupOpen("menu")) {
    looks.held_look = look.item_id;
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const ImVec2 far(at.x + size.x, at.y + size.y);
  into->AddRectFilled(at, far, kTileFill, Px(kTileRoundingPixels));
  into->AddRect(at, far, look.acquired ? kTileEdgeAcquired : kTileEdge, Px(kTileRoundingPixels));
  const float padding = Px(kTilePaddingPixels);
  const ImVec2 vignette = VignetteSize();
  DrawVignette(into, look, ImVec2(at.x + padding, at.y + padding), vignette);
  if (look.has_sprite || look.has_effect) {
    looks.vignettes_drawn.push_back(look.item_id);
  }
  const float name_y = at.y + padding + vignette.y + ImGui::GetStyle().ItemSpacing.y;
  DrawArmoryClippedText(into, ImVec2(at.x + padding, name_y), size.x - 2.0F * padding,
                        ImGui::GetColorU32(look.acquired ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                        look.name);
  ImGui::PopID();
}

// LA GRILLE : seules les rangées visibles se posent — le catalogue compte des
// centaines de looks, et chaque vignette posée se peint.
void DrawGrid(ArmoryLooksState& looks, const ArmoryLooksView& view, const SkinArt& art,
              float bottom_room, bool gestures_open, std::string_view& show_piece,
              ArmoryWindowAction& action) {
  const float height = -(bottom_room + ImGui::GetStyle().ItemSpacing.y);
  if (!ImGui::BeginChild("##grille_looks", ImVec2(0.0F, height))) {
    ImGui::EndChild();
    return;
  }
  const ImVec2 tile = TileSize();
  const float gap = Px(kTileGapPixels);
  const int columns =
      std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (tile.x + gap)));
  const int count = static_cast<int>(looks.order.size());
  const int rows = (count + columns - 1) / columns;
  const float left = ImGui::GetCursorScreenPos().x;

  const std::optional<std::uint32_t> held = looks.held_look;
  looks.held_look.reset();
  ImGuiListClipper clipper;
  clipper.Begin(rows, tile.y + gap);
  if (held.has_value()) {
    for (int rank = 0; rank < count; ++rank) {
      if (view.looks[static_cast<std::size_t>(looks.order[static_cast<std::size_t>(rank)])]
              .item_id == *held) {
        clipper.IncludeItemByIndex(rank / columns);
        break;
      }
    }
  }
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      const float top = ImGui::GetCursorScreenPos().y;
      for (int column = 0; column < columns; ++column) {
        const int rank = row * columns + column;
        if (rank >= count) {
          break;
        }
        ImGui::SetCursorScreenPos(ImVec2(left + static_cast<float>(column) * (tile.x + gap), top));
        const int look_rank = looks.order[static_cast<std::size_t>(rank)];
        DrawTile(looks, view, view.looks[static_cast<std::size_t>(look_rank)], tile, gestures_open,
                 show_piece, action);
      }
      ImGui::SetCursorScreenPos(ImVec2(left, top));
      ImGui::Dummy(ImVec2(tile.x, tile.y + gap - ImGui::GetStyle().ItemSpacing.y));
    }
  }
  PaintWindowScrollbar(art);
  ImGui::EndChild();
}

}  // namespace

void DrawArmoryLooksTab(ArmoryWindowState& state, const ArmoryView& armory, const SkinArt& art,
                        float bottom_room, ArmoryWindowAction& action) {
  const ArmoryLooksView& view = *armory.looks;
  ArmoryLooksState& looks = state.looks;
  looks.tab_drawn = true;
  if (view.unheld) {
    FaintText(core::Tr("La collection se demande une fois l'armurerie tenue."));
    return;
  }
  RefreshArmoryLookOrder(looks, view, state.search);
  // LA RÈGLE EN SERVICE : sans garde-robe annoncée, le déblocage reste à
  // venir.
  ColoredWrapped(
      ImGui::GetColorU32(ImGuiCol_TextDisabled),
      view.wardrobe
          ? core::Tr("Cet onglet est la collection du compte : les looks acquis y restent, et se "
                     "portent sans l'item sur tous les personnages (clic droit sur une vignette). "
                     "Pour débloquer un look, clic droit sur sa vignette quand un de ses costumes "
                     "est rangé : ce costume se lie alors au compte, définitivement. Ranger un "
                     "costume ne le lie pas. Les costumes eux-mêmes se rangent avec les pièces "
                     "(onglet Pièces). Les paliers donnent des points de succès et des titres.")
          : core::Tr("Cet onglet est la collection du compte : les looks acquis y restent. Ranger "
                     "un costume n'en ouvre plus ; un déblocage viendra, pour porter un look sans "
                     "l'item sur tous les personnages. Les costumes eux-mêmes se rangent avec les "
                     "pièces (onglet Pièces). Les paliers donnent des points de succès et des "
                     "titres."));
  DrawArmoryWardrobeBand(view, art, action);
  DrawOwnershipLine(looks, armory, art, action);
  DrawSlotFilters(looks, art);
  DrawTierBar(looks, view);
  if (view.looks.empty() && view.failed) {
    FaintWrapped(
        core::Tr("La collection n'est pas arrivée : refermez puis rouvrez l'armurerie "
                 "pour la redemander."));
  } else if (view.looks.empty()) {
    FaintText(view.loading ? core::Tr("Réception de la collection...")
                           : core::Tr("Le catalogue des costumes est vide."));
  } else if (looks.order.empty()) {
    FaintText(core::Tr("Aucun costume ne répond."));
  }
  std::string_view show_piece;
  DrawGrid(looks, view, art, bottom_room, !ArmoryGesturesShut(armory), show_piece, action);
  if (show_piece.empty()) {
    return;
  }
  // « VOIR LA PIÈCE » : l'onglet Pièces, sa recherche sur le nom de la pièce,
  // et aucun filtre qui la cacherait.
  state.tab_request = ArmoryTab::kPieces;
  const std::size_t length = std::min(show_piece.size(), sizeof(state.search) - 1);
  std::copy_n(show_piece.data(), length, state.search);
  state.search[length] = '\0';
  state.family.reset();
  state.equipment_only = false;
  state.wearable_only = false;
  state.outside_sets_only = false;
}

}  // namespace ro::ui
