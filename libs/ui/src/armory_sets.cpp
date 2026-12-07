// L'onglet Sets de l'armurerie : la grille des cartes, et la carte qui crée
// un set. La fiche est dans `armory_set_sheet.cpp`.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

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

// LA CARTE, en pixels d'art : sa largeur, sa marge, l'écart entre deux
// cartes, la hauteur du mannequin qu'elle montre.
constexpr float kCardWidthPixels = 132.0F;
constexpr float kCardPaddingPixels = 6.0F;
constexpr float kCardGapPixels = 8.0F;
constexpr float kCardMannequinPixels = 84.0F;
constexpr float kCardRoundingPixels = 6.0F;
// L'écart entre deux pastilles d'une carte.
constexpr float kPipGapPixels = 3.0F;
// Le fond d'une carte, son filet, et le filet d'un set porté.
constexpr ImU32 kCardFill = IM_COL32(0, 0, 0, 14);
constexpr ImU32 kCardEdge = IM_COL32(0, 0, 0, 70);
constexpr ImU32 kCardEdgeWorn = IM_COL32(74, 136, 220, 255);
constexpr float kCardEdgeWornPixels = 2.0F;
// La carte qui crée un set : un filet plus pâle, sans fond.
constexpr ImU32 kNewCardEdge = IM_COL32(0, 0, 0, 45);
// LE TRAIT D'INSERTION d'un set tiré, au milieu de l'écart devant la carte
// visée, en pixels d'art.
constexpr float kInsertMarkPixels = 3.0F;

// LE MANNEQUIN D'ATTENTE : un fond discret, et une silhouette plus discrète
// encore — une place réservée, pas une image manquante.
constexpr ImU32 kMannequinFill = IM_COL32(0, 0, 0, 16);
constexpr ImU32 kMannequinShape = IM_COL32(0, 0, 0, 34);
constexpr float kMannequinRoundingPixels = 5.0F;
// La silhouette, en fractions de la boîte : la tête, le buste, l'ombre.
constexpr float kHeadCenterY = 0.30F;
constexpr float kHeadRadius = 0.13F;
constexpr float kBodyTop = 0.46F;
constexpr float kBodyBottom = 0.82F;
constexpr float kBodyHalfWidth = 0.17F;
constexpr float kShadowY = 0.90F;
constexpr float kShadowHalfWidth = 0.22F;
constexpr float kShadowHalfHeight = 0.035F;
constexpr int kShadowSegments = 24;

// La hauteur d'une carte, la même pour toutes.
[[nodiscard]] float CardHeight(const SkinArt& art) {
  const float line = ImGui::GetTextLineHeight();
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  return 2.0F * Px(kCardPaddingPixels) + Px(kCardMannequinPixels) + 3.0F * line +
         SkinSmallButtonHeight(art) + 4.0F * spacing;
}

// LES PASTILLES D'UNE CARTE, une par place déclarée, tant qu'elles tiennent ;
// le reste se compte.
void DrawPips(ImDrawList* into, const ArmoryWindowState& state, const ArmoryView& view,
              const ArmorySetView& set, ImVec2 at, float width) {
  const float radius = Px(kArmoryMarkRadiusPixels) * 0.75F;
  const float pitch = 2.0F * radius + Px(kPipGapPixels);
  const bool shield_held = ArmoryShieldHeld(state, view, set);
  const float middle = at.y + ImGui::GetTextLineHeight() * 0.5F;
  float x = at.x + radius;
  std::size_t drawn = 0;
  std::size_t total = 0;
  for (const ArmorySetPlaceView& place : set.places) {
    if (shield_held && place.layer == ArmoryLayer::kGeneral && place.place == kArmoryShieldPlace) {
      continue;
    }
    ++total;
    if (x + radius > at.x + width) {
      continue;
    }
    DrawArmoryMark(into, ImVec2(x, middle), radius,
                   ArmoryPlaceMark(ArmoryPlacePiece(state, view, place)));
    x += pitch;
    ++drawn;
  }
  if (drawn < total) {
    std::array<char, 16> more = {};
    std::snprintf(more.data(), more.size(), "+%zu", total - drawn);
    into->AddText(ImVec2(x, at.y), ImGui::GetColorU32(ImGuiCol_TextDisabled), more.data());
  }
}

// LES SETS SE DÉPLACENT, le serveur servant l'organisation, tant que les
// gestes sont ouverts.
[[nodiscard]] bool SetsMovable(const ArmoryView& view) noexcept {
  return view.organize && !ArmoryGesturesShut(view);
}

// LE SET QUI PRÉCÈDE `next` DANS L'ORDRE ENTIER, que ni la recherche ni la
// case « Portables par… » ne filtrent : c'est cet ordre que le serveur change,
// et un set caché entre deux cartes en fait partie. `next` nul : le dernier
// set. Zéro quand il n'y en a pas.
[[nodiscard]] std::uint16_t SetJustBefore(const ArmoryView& view, const ArmorySetView* next) {
  const ArmorySetView* found = nullptr;
  for (const ArmorySetView& set : view.sets) {
    if ((next == nullptr || ArmorySetComesFirst(set, *next)) &&
        (found == nullptr || ArmorySetComesFirst(*found, set))) {
      found = &set;
    }
  }
  return found != nullptr ? found->set_no : std::uint16_t{0};
}

// UNE CARTE OÙ LÂCHER UN SET TIRÉ : il passera devant `before_no`, zéro pour la
// fin de la grille. Le trait d'insertion se peint dans l'écart à sa gauche dès
// qu'elle l'accepte. Lâché devant la carte qui le suit déjà (`previous_no` est
// lui), il ne bougerait pas : elle ne l'accepte pas.
void AcceptSetBefore(std::uint16_t before_no, std::uint16_t previous_no, ImVec2 at, ImVec2 size,
                     ArmoryWindowAction& action) {
  const ImRect card(at, ImVec2(at.x + size.x, at.y + size.y));
  if (!ImGui::BeginDragDropTargetCustom(card, ImGui::GetID("##avant"))) {
    return;
  }
  // LA CARTE TIRÉE SE LIT AVANT D'ÊTRE ACCEPTÉE : une cible qui ne la
  // déplacerait pas ne s'allume pas.
  const ImGuiPayload* const peeked = ImGui::GetDragDropPayload();
  std::uint16_t moved = 0;
  if (peeked != nullptr && peeked->IsDataType(kArmorySetDragPayload) &&
      peeked->DataSize == static_cast<int>(sizeof(moved))) {
    std::memcpy(&moved, peeked->Data, sizeof(moved));
  }
  if (moved != 0 && moved != before_no && moved != previous_no) {
    if (const ImGuiPayload* const carried = ImGui::AcceptDragDropPayload(
            kArmorySetDragPayload,
            ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
        carried != nullptr) {
      const float mark_x = at.x - Px(kCardGapPixels) * 0.5F;
      ImGui::GetWindowDrawList()->AddLine(ImVec2(mark_x, at.y), ImVec2(mark_x, at.y + size.y),
                                          kArmoryDropLitColor, Px(kInsertMarkPixels));
      if (carried->IsDelivery()) {
        action.verb = ArmoryVerb::kMoveSet;
        action.set_no = moved;
        action.before_set_no = before_no;
      }
    }
  }
  ImGui::EndDragDropTarget();
}

// UNE CARTE : le mannequin, le nom, les pastilles, le résumé, un bouton. Un
// clic hors du bouton ouvre la fiche ; tirée, elle va devant une autre carte.
// `previous_no` : le set qui la précède dans l'ordre entier (`SetJustBefore`).
void DrawCard(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
              std::uint16_t previous_no, const SkinArt& art, ImVec2 size,
              ArmoryWindowAction& action) {
  ImGui::PushID(static_cast<int>(set.set_no));
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::SetNextItemAllowOverlap();
  const bool opened = ImGui::InvisibleButton("##carte", size);
  // LE MENU DE LA CARTE, le serveur servant l'organisation : sa marque et son
  // verrou.
  if (view.organize && BeginSkinPopupContextItem("menu_set")) {
    const bool gestures_open = !ArmoryGesturesShut(view) && !set.pending;
    DrawArmorySetHueChoices(set, gestures_open, action);
    ImGui::Separator();
    DrawArmorySetLockChoice(set, gestures_open, action);
    EndSkinPopup();
  }
  const bool movable = SetsMovable(view);
  // UN SET EN VOL NE SE TIRE PAS : une seconde commande partirait derrière la
  // première. Il reste une cible.
  if (movable && !set.pending && ImGui::BeginDragDropSource()) {
    ImGui::SetDragDropPayload(kArmorySetDragPayload, &set.set_no, sizeof(set.set_no));
    Unformatted(set.name);
    ImGui::EndDragDropSource();
  }
  if (movable) {
    AcceptSetBefore(set.set_no, previous_no, at, size, action);
  }
  const ArmorySetTally tally = TallyArmorySet(state, view, set);
  const std::string summary = ArmorySetSummary(set, tally, view);
  if (ImGui::IsItemHovered()) {
    action.hovered_set = set.set_no;
    if (BeginSkinTooltip()) {
      Unformatted(set.name);
      FaintText(summary);
      EndSkinTooltip();
    }
  }

  ImDrawList* const into = ImGui::GetWindowDrawList();
  const ImVec2 far(at.x + size.x, at.y + size.y);
  into->AddRectFilled(at, far, kCardFill, Px(kCardRoundingPixels));
  const bool worn = tally.WornWhole();
  into->AddRect(at, far, worn ? kCardEdgeWorn : kCardEdge, Px(kCardRoundingPixels), 0,
                worn ? Px(kCardEdgeWornPixels) : 1.0F);
  DrawArmorySetBand(into, at, size.x, Px(kCardRoundingPixels), set.color);

  const float padding = Px(kCardPaddingPixels);
  const float inner = size.x - 2.0F * padding;
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  const float line = ImGui::GetTextLineHeight();
  // LE CADENAS, dans le coin haut droit, au-dessus du mannequin.
  if (set.locked) {
    DrawArmorySetLock(into, ImVec2(far.x - padding - line, at.y + padding), line,
                      ImGui::GetColorU32(ImGuiCol_Text));
  }
  float y = at.y + padding;
  DrawArmoryMannequin(state, set, ImVec2(at.x + padding, y),
                      ImVec2(inner, Px(kCardMannequinPixels)));
  y += Px(kCardMannequinPixels) + spacing;
  DrawArmoryClippedText(into, ImVec2(at.x + padding, y), inner, ImGui::GetColorU32(ImGuiCol_Text),
                        set.name);
  y += line + spacing;
  DrawPips(into, state, view, set, ImVec2(at.x + padding, y), inner);
  y += line + spacing;
  DrawArmoryClippedText(into, ImVec2(at.x + padding, y), inner,
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), summary);
  y += line + spacing;

  const ArmorySetGesture gesture = ArmorySetGestureOf(set, tally);
  const std::string shown = gesture == ArmorySetGesture::kWear
                                ? ArmorySetWearLabel(tally, ArmorySetGestureLabel(gesture))
                                : std::string(ArmorySetGestureLabel(gesture));
  std::array<char, 96> label = {};
  std::snprintf(label.data(), label.size(), "%s###geste", shown.c_str());
  ImGui::SetCursorScreenPos(ImVec2(at.x + padding, y));
  ImGui::BeginDisabled(ArmoryGesturesShut(view) || set.pending ||
                       !ArmorySetGestureUseful(gesture, tally));
  if (SkinSmallButton(label.data(), art, ImVec2(inner, 0.0F))) {
    PerformArmorySetGesture(gesture, set, state, action);
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    action.hovered_set = set.set_no;
    if (gesture == ArmorySetGesture::kWear) {
      if (const std::string detail = ArmorySetReadinessDetail(tally); !detail.empty()) {
        SkinTooltipFormat("%s", detail.c_str());
      }
    }
  }
  if (opened) {
    state.open_set = set.set_no;
    state.sheet_layer = set.kind;
    state.renaming = false;
    state.copying = false;
  }
  ImGui::PopID();
}

// LA CARTE QUI CRÉE UN SET : depuis ce que le personnage porte, sans rien
// déplacer, ou vide. Au plafond, ses boutons se grisent et le disent. Un set
// tiré qu'on y lâche va à la fin de la grille ; `last_no` est le dernier de
// l'ordre entier, caché ou non.
void DrawNewCard(const ArmoryView& view, std::uint16_t last_no, const SkinArt& art, ImVec2 size,
                 ArmoryWindowAction& action) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  if (SetsMovable(view)) {
    AcceptSetBefore(0, last_no, at, size, action);
  }
  ImDrawList* const into = ImGui::GetWindowDrawList();
  into->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), kNewCardEdge, Px(kCardRoundingPixels));
  const float padding = Px(kCardPaddingPixels);
  const float inner = size.x - 2.0F * padding;
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  const float button_height = SkinSmallButtonHeight(art);
  const float line = ImGui::GetTextLineHeight();
  const bool full =
      view.set_capacity > 0 && static_cast<int>(view.sets.size()) >= view.set_capacity;
  // Le titre, les deux boutons et la ligne du plafond, centrés en hauteur.
  const float block = 2.0F * line + 2.0F * button_height + 3.0F * spacing;
  float y = at.y + std::max(padding, (size.y - block) * 0.5F);
  DrawArmoryClippedText(into, ImVec2(at.x + padding, y), inner, ImGui::GetColorU32(ImGuiCol_Text),
                        core::Tr("Nouveau set"));
  y += line + spacing;
  ImGui::BeginDisabled(ArmoryGesturesShut(view) || full);
  ImGui::SetCursorScreenPos(ImVec2(at.x + padding, y));
  if (SkinSmallButton(core::Tr("Depuis ce que je porte"), art, ImVec2(inner, 0.0F))) {
    action.verb = ArmoryVerb::kCreateSet;
    action.from_worn = true;
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SkinTooltipFormat("%s", core::Tr("Crée un set de ce que ce personnage porte, sans rien "
                                     "déplacer."));
  }
  y += button_height + spacing;
  ImGui::SetCursorScreenPos(ImVec2(at.x + padding, y));
  if (SkinSmallButton(core::Tr("Set vide"), art, ImVec2(inner, 0.0F))) {
    action.verb = ArmoryVerb::kCreateSet;
    action.from_worn = false;
  }
  ImGui::EndDisabled();
  y += button_height + spacing;
  if (full) {
    std::array<char, 64> cap = {};
    std::snprintf(cap.data(), cap.size(), core::Tr("%d sets au plus"), view.set_capacity);
    DrawArmoryClippedText(into, ImVec2(at.x + padding, y), inner,
                          ImGui::GetColorU32(ImGuiCol_TextDisabled), cap.data());
  }
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(size);
}

// LA GRILLE : les cartes des sets qui répondent à la recherche, puis celle qui
// crée un set. Seules les rangées visibles se posent.
void DrawGrid(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
              float bottom_room, ArmoryWindowAction& action) {
  static_cast<void>(DrawArmoryWearableBox("sets_portables", &state.sets_wearable_only, view, art));
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", core::Tr("Cache les sets faits pour un autre job. Un set fait pour "
                                     "aucun job se montre toujours."));
  }
  RefreshArmorySetOrder(state, view);
  if (state.set_order.empty() && state.set_order_hidden > 0) {
    std::array<char, 128> hidden = {};
    std::snprintf(hidden.data(), hidden.size(),
                  core::Tr("Aucun set de ce job : la case en cache %d."), state.set_order_hidden);
    FaintText(hidden.data());
  } else if (state.set_order.empty() && !view.sets.empty()) {
    FaintText(core::Tr("Aucun set ne répond à la recherche."));
  } else if (view.sets.empty() && view.loading) {
    FaintText(core::Tr("Réception de la liste..."));
  }
  const float height = -(bottom_room + ImGui::GetStyle().ItemSpacing.y);
  if (!ImGui::BeginChild("##grille", ImVec2(0.0F, height))) {
    ImGui::EndChild();
    return;
  }
  const ImVec2 card(Px(kCardWidthPixels), CardHeight(art));
  const float gap = Px(kCardGapPixels);
  const int columns =
      std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (card.x + gap)));
  const int cards = static_cast<int>(state.set_order.size()) + 1;
  const int rows = (cards + columns - 1) / columns;
  const float left = ImGui::GetCursorScreenPos().x;

  ImGuiListClipper clipper;
  clipper.Begin(rows, card.y + gap);
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      const float top = ImGui::GetCursorScreenPos().y;
      for (int column = 0; column < columns; ++column) {
        const int rank = row * columns + column;
        if (rank >= cards) {
          break;
        }
        ImGui::SetCursorScreenPos(ImVec2(left + static_cast<float>(column) * (card.x + gap), top));
        if (rank < static_cast<int>(state.set_order.size())) {
          const ArmorySetView& set =
              view.sets[static_cast<std::size_t>(state.set_order[static_cast<std::size_t>(rank)])];
          DrawCard(state, view, set, SetJustBefore(view, &set), art, card, action);
        } else {
          DrawNewCard(view, SetJustBefore(view, nullptr), art, card, action);
        }
      }
      ImGui::SetCursorScreenPos(ImVec2(left, top));
      ImGui::Dummy(ImVec2(card.x, card.y + gap - ImGui::GetStyle().ItemSpacing.y));
    }
  }
  PaintWindowScrollbar(art);
  ImDrawList* const cards_paint = ImGui::GetWindowDrawList();
  ImGui::EndChild();
  // Sur la fiche ouverte, chaque place garde son sens : plus petite que la
  // fenêtre, elle passe devant elle.
  AcceptArmoryDepositOver(view, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), cards_paint,
                          "##grille_depot", action);
}

}  // namespace

void DrawArmoryClippedText(ImDrawList* into, ImVec2 at, float width, ImU32 color,
                           std::string_view text) {
  if (text.empty()) {
    return;
  }
  const char* const end = text.data() + text.size();
  const ImVec2 far(at.x + width, at.y + ImGui::GetTextLineHeight());
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::RenderTextEllipsis(into, at, far, far.x, text.data(), end, nullptr);
  ImGui::PopStyleColor();
}

void DrawArmoryMannequin(ArmoryWindowState& state, const ArmorySetView& set, ImVec2 top_left,
                         ImVec2 size) {
  ImDrawList* const into = ImGui::GetWindowDrawList();
  const ImVec2 far(top_left.x + size.x, top_left.y + size.y);
  into->AddRectFilled(top_left, far, kMannequinFill, Px(kMannequinRoundingPixels));
  state.mannequins_drawn.push_back(set.set_no);
  const float middle = top_left.x + size.x * 0.5F;
  if (set.mannequin.usable()) {
    DrawArmoryDoll(into, set.mannequin, set.effect, set.has_effect, top_left, size, IM_COL32_WHITE);
    return;
  }
  const float unit = std::min(size.x, size.y);
  into->AddCircleFilled(ImVec2(middle, top_left.y + size.y * kHeadCenterY), unit * kHeadRadius,
                        kMannequinShape);
  into->AddRectFilled(ImVec2(middle - unit * kBodyHalfWidth, top_left.y + size.y * kBodyTop),
                      ImVec2(middle + unit * kBodyHalfWidth, top_left.y + size.y * kBodyBottom),
                      kMannequinShape, unit * kBodyHalfWidth * 0.5F);
  into->AddEllipseFilled(ImVec2(middle, top_left.y + size.y * kShadowY),
                         ImVec2(unit * kShadowHalfWidth, unit * kShadowHalfHeight), kMannequinShape,
                         0.0F, kShadowSegments);
}

void DrawArmorySetsTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                       float bottom_room, ArmoryWindowAction& action) {
  RefreshArmoryPieceIndex(state, view);
  if (state.open_set.has_value()) {
    if (const ArmorySetView* set = FindArmorySet(view.sets, *state.open_set); set != nullptr) {
      DrawArmorySetSheet(state, view, *set, art, bottom_room, action);
      return;
    }
    // Le set a disparu — supprimé, ici ou ailleurs : retour à la grille.
    state.open_set.reset();
    state.renaming = false;
    state.copying = false;
  }
  DrawGrid(state, view, art, bottom_room, action);
}

}  // namespace ro::ui
