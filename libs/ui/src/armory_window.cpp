// Le cadre de l'armurerie : titre, recherche, onglets, pied. Voir l'en-tête.

#include "ro/ui/armory_window.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdio>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/ui/modal_box.h"
#include "ro/ui/skin_tooltip.h"
#include "ro/ui/skin_widgets.h"
#include "ro/ui/skinned_window.h"

#include "armory_parts.h"
#include "item_grid.h"
#include "ui_scale.h"

namespace ro::ui {
namespace {

// Les couleurs des pastilles : vert rangée, bleu sur moi, orange sur un autre perso, gris
// pour une place libre.
constexpr ImU32 kStoredColor = IM_COL32(86, 168, 92, 255);
constexpr ImU32 kOnMeColor = IM_COL32(74, 136, 220, 255);
constexpr ImU32 kElsewhereColor = IM_COL32(226, 146, 46, 255);
constexpr ImU32 kFreeSlotColor = IM_COL32(150, 150, 150, 255);
// Le liseré sombre qui détache une pastille d'un fond clair.
constexpr ImU32 kMarkEdgeColor = IM_COL32(0, 0, 0, 120);

// La boîte qui confirme la suppression d'un set.
constexpr const char* kDeleteSetModal = "##armurerie_supprimer_set";

// Le texte d'un verdict refusé.
constexpr ImU32 kRefusalColor = IM_COL32(200, 50, 40, 255);

// L'écart entre deux entrées de la légende, et entre une pastille et son mot.
constexpr float kLegendGapPixels = 14.0F;
constexpr float kLegendDotGapPixels = 4.0F;
// Le libellé du bouton qui replie la légende, identifiant compris.
constexpr std::size_t kFoldLabelBytes = 64;

// LE PIED : les quatre états d'une place, chacun avec sa pastille, puis le
// bouton qui les replie. Repliée, seul ce bouton reste, pour la rouvrir.
void DrawLegend(ArmoryWindowState& state, const SkinArt& art, float footer_height) {
  const ImVec2 window_at = ImGui::GetWindowPos();
  const ImVec2 window_size = ImGui::GetWindowSize();
  const float top = window_at.y + window_size.y - footer_height;
  ImDrawList* const into = ImGui::GetWindowDrawList();
  DrawFooterBar(into, art, ImVec2(window_at.x, top),
                ImVec2(window_at.x + window_size.x, window_at.y + window_size.y));
  const float middle = top + footer_height * 0.5F;
  const float radius = Px(kArmoryMarkRadiusPixels);
  float x = window_at.x + Px(kFooterInsetPixels);
  for (std::size_t rank = 0; state.legend_shown && rank < kArmoryMarkCount; ++rank) {
    const auto mark = static_cast<ArmoryMark>(rank);
    DrawArmoryMark(into, ImVec2(x + radius, middle), radius, mark);
    x += 2.0F * radius + Px(kLegendDotGapPixels);
    const char* const label = ArmoryMarkLabel(mark);
    into->AddText(ImVec2(x, middle - ImGui::GetTextLineHeight() * 0.5F), art.look().text, label);
    x += ImGui::CalcTextSize(label).x + Px(kLegendGapPixels);
  }
  std::array<char, kFoldLabelBytes> fold = {};
  std::snprintf(fold.data(), fold.size(), "%s###legende",
                state.legend_shown ? "«" : core::Tr("Légende"));
  if (FooterButton(fold.data(), art, ImVec2(x, middle), SkinSmallButtonWidth(fold.data(), art))) {
    state.legend_shown = !state.legend_shown;
  }
  if (ImGui::IsItemHovered()) {
    SkinTooltipFormat("%s", state.legend_shown ? core::Tr("Replier la légende")
                                               : core::Tr("Montrer la légende des pastilles"));
  }
}

// Le titre porte les comptes de chaque étagère, chacune par le drapeau de ses
// lignes. `###` FIGE L'IDENTITÉ : sans lui, la fenêtre perdrait sa place à
// chaque pièce rangée.
void ComposeTitle(ArmoryWindowState& state, const ArmoryView& view) {
  const auto costumes =
      static_cast<int>(std::ranges::count_if(view.pieces, &ArmoryPieceView::costume));
  const int pieces = static_cast<int>(view.pieces.size()) - costumes;
  const int sets = static_cast<int>(view.sets.size());
  const std::size_t language = core::LanguageSerial();
  if (!state.title.empty() && state.title_pieces == pieces && state.title_costumes == costumes &&
      state.title_sets == sets && state.title_piece_capacity == view.piece_capacity &&
      state.title_costume_capacity == view.costume_capacity &&
      state.title_shelves_known == view.shelves_known &&
      state.title_set_capacity == view.set_capacity && state.title_language == language) {
    return;
  }
  state.title_pieces = pieces;
  state.title_costumes = costumes;
  state.title_sets = sets;
  state.title_piece_capacity = view.piece_capacity;
  state.title_costume_capacity = view.costume_capacity;
  state.title_shelves_known = view.shelves_known;
  state.title_set_capacity = view.set_capacity;
  state.title_language = language;
  std::array<char, 64> piece_count = {};
  std::array<char, 64> costume_count = {};
  std::array<char, 64> set_count = {};
  // Un plafond inconnu ne s'écrit pas : « 0 » se lirait comme un plafond. Un
  // plafond nul que la liste a dit, si.
  if (view.piece_capacity > 0 || view.shelves_known) {
    std::snprintf(piece_count.data(), piece_count.size(), core::Tr("%d/%d pièces"), pieces,
                  view.piece_capacity);
  } else {
    std::snprintf(piece_count.data(), piece_count.size(), core::Tr("%d pièces"), pieces);
  }
  // TANT QUE LE PLAFOND DES COSTUMES N'EST PAS CONNU, la partie costumes ne se
  // montre pas.
  if (view.costume_capacity > 0 || view.shelves_known) {
    std::snprintf(costume_count.data(), costume_count.size(), core::Tr("%d/%d costumes"), costumes,
                  view.costume_capacity);
  }
  if (view.set_capacity > 0) {
    std::snprintf(set_count.data(), set_count.size(), core::Tr("%d/%d sets"), sets,
                  view.set_capacity);
  } else {
    std::snprintf(set_count.data(), set_count.size(), core::Tr("%d sets"), sets);
  }
  std::array<char, 256> shown = {};
  if (costume_count[0] != '\0') {
    std::snprintf(shown.data(), shown.size(), "%s  %s · %s · %s###%s", core::Tr("Armurerie"),
                  piece_count.data(), costume_count.data(), set_count.data(), kArmoryWindowId);
  } else {
    std::snprintf(shown.data(), shown.size(), "%s  %s · %s###%s", core::Tr("Armurerie"),
                  piece_count.data(), set_count.data(), kArmoryWindowId);
  }
  state.title = shown.data();
}

// CE QUI DIT POURQUOI RIEN NE RÉPOND : un autre compte de jeu tient
// l'armurerie, la session ne la tient pas, sa liste est incomplète ou arrive
// encore, le dernier verdict. « Réessayer » suit ce qui se répare.
void DrawStatusLines(const ArmoryView& view, const SkinArt& art, ArmoryWindowAction& action) {
  const ImVec4 refusal = ImGui::ColorConvertU32ToFloat4(kRefusalColor);
  const char* why = nullptr;
  if (view.blocked) {
    why = core::Tr("Un autre compte de jeu tient l'armurerie.");
  } else if (view.unheld) {
    why = core::Tr("L'armurerie ne s'est pas ouverte : rien ne s'y fait pour l'instant.");
  } else if (view.incomplete) {
    why = core::Tr("La liste est arrivée incomplète : les gestes attendent une liste entière.");
  }
  if (why != nullptr) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(refusal, "%s", why);
  }
  if (view.retry_offered) {
    if (why != nullptr) {
      ImGui::SameLine();
    }
    if (SkinSmallButton(core::Tr("Réessayer"), art)) {
      action.verb = ArmoryVerb::kRetry;
    }
  }
  if (view.loading) {
    ImGui::TextDisabled("%s", core::Tr("Réception de la liste..."));
  }
  if (!view.notice.empty()) {
    const std::string notice(view.notice);
    if (view.notice_tone == ArmoryTone::kRefusal) {
      ImGui::TextColored(refusal, "%s", notice.c_str());
    } else {
      ImGui::TextUnformatted(notice.c_str());
    }
  }
}

// LA BARRE D'ONGLETS. Chaque onglet a son identité derrière `###` : le libellé
// se traduit, l'onglet choisi ne doit pas changer pour autant. Une pièce
// traînée qui s'attarde sur un onglet l'ouvre : c'est ainsi qu'elle passe de
// l'onglet Pièces à une place de la fiche.
void DrawTabs(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
              float bottom_room, ArmoryWindowAction& action) {
  if (!BeginSkinTabBar("##armurerie_onglets", art)) {
    return;
  }
  const std::optional<ArmoryTab> request = state.tab_request;
  state.tab_request.reset();
  const auto flags_for = [&request](ArmoryTab tab) {
    return request == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
  };
  std::array<char, 64> label = {};
  std::snprintf(label.data(), label.size(), "%s###sets", core::Tr("Sets"));
  if (ImGui::BeginTabItem(label.data(), nullptr, flags_for(ArmoryTab::kSets))) {
    state.tab = ArmoryTab::kSets;
    DrawArmorySetsTab(state, view, art, bottom_room, action);
    ImGui::EndTabItem();
  }
  std::snprintf(label.data(), label.size(), "%s###pieces", core::Tr("Pièces"));
  if (ImGui::BeginTabItem(label.data(), nullptr, flags_for(ArmoryTab::kPieces))) {
    state.tab = ArmoryTab::kPieces;
    DrawArmoryPiecesTab(state, view, art, bottom_room, action);
    ImGui::EndTabItem();
  }
  std::snprintf(label.data(), label.size(), "%s###sur_moi", core::Tr("Sur moi"));
  if (ImGui::BeginTabItem(label.data(), nullptr, flags_for(ArmoryTab::kOnMe))) {
    state.tab = ArmoryTab::kOnMe;
    DrawArmoryOnMeTab(state, view, art, bottom_room, action);
    ImGui::EndTabItem();
  }
  std::snprintf(label.data(), label.size(), "%s###looks", core::Tr("Costumes"));
  if (view.looks != nullptr &&
      ImGui::BeginTabItem(label.data(), nullptr, flags_for(ArmoryTab::kLooks))) {
    state.tab = ArmoryTab::kLooks;
    DrawArmoryLooksTab(state, *view.looks, art, bottom_room, action);
    ImGui::EndTabItem();
  }
  EndSkinTabBar();
}

// LA CONFIRMATION DE LA SUPPRESSION D'UN SET, au niveau de la fenêtre : une
// boîte ouverte sous l'onglet ne paraîtrait jamais.
void DrawDeleteBox(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                   ArmoryWindowAction& action) {
  if (state.delete_asked) {
    state.delete_asked = false;
    AskModal(kDeleteSetModal);
  }
  const ArmorySetView* set =
      state.open_set.has_value() ? FindArmorySet(view.sets, *state.open_set) : nullptr;
  const std::string name = set != nullptr ? std::string(set->name) : std::string();
  std::array<char, 192> question = {};
  std::snprintf(question.data(), question.size(),
                core::Tr("Supprimer le set « %s » ? Ses pièces restent dans l'armurerie."),
                name.c_str());
  const ModalAnswer answer = DrawModalBox(kDeleteSetModal, question.data(), core::Tr("Supprimer"),
                                          core::Tr("Annuler"), art);
  if (answer == ModalAnswer::kYes && set != nullptr && !ArmoryGesturesShut(view)) {
    action.verb = ArmoryVerb::kDeleteSet;
    action.set_no = set->set_no;
  }
}

}  // namespace

ArmoryMark ArmoryMarkOf(ArmoryPlace place) noexcept {
  switch (place) {
    case ArmoryPlace::kStored:
      return ArmoryMark::kStored;
    case ArmoryPlace::kOnMe:
      return ArmoryMark::kOnMe;
    case ArmoryPlace::kElsewhere:
      return ArmoryMark::kElsewhere;
  }
  return ArmoryMark::kStored;
}

ImU32 ArmoryMarkColor(ArmoryMark mark) noexcept {
  switch (mark) {
    case ArmoryMark::kStored:
      return kStoredColor;
    case ArmoryMark::kOnMe:
      return kOnMeColor;
    case ArmoryMark::kElsewhere:
      return kElsewhereColor;
    case ArmoryMark::kFreeSlot:
      return kFreeSlotColor;
  }
  return kFreeSlotColor;
}

const char* ArmoryMarkLabel(ArmoryMark mark) {
  switch (mark) {
    case ArmoryMark::kStored:
      return core::Tr("Rangée");
    case ArmoryMark::kOnMe:
      return core::Tr("Sur moi");
    case ArmoryMark::kElsewhere:
      return core::Tr("Autre perso");
    case ArmoryMark::kFreeSlot:
      return core::Tr("Place libre");
  }
  return "";
}

const char* ArmoryFamilyLabel(ArmoryFamily family) {
  switch (family) {
    case ArmoryFamily::kHead:
      return core::Tr("Headgears");
    case ArmoryFamily::kWeapon:
      return core::Tr("Armes");
    case ArmoryFamily::kArmor:
      return core::Tr("Armures");
    case ArmoryFamily::kShield:
      return core::Tr("Boucliers");
    case ArmoryFamily::kGarment:
      return core::Tr("Capes");
    case ArmoryFamily::kShoes:
      return core::Tr("Chaussures");
    case ArmoryFamily::kAccessory:
      return core::Tr("Accessoires");
    case ArmoryFamily::kCostume:
      return core::Tr("Costumes");
  }
  return "";
}

void DrawArmoryMark(ImDrawList* into, ImVec2 center, float radius, ArmoryMark mark) {
  into->AddCircleFilled(center, radius, ArmoryMarkColor(mark));
  into->AddCircle(center, radius, kMarkEdgeColor);
}

const ArmorySetView* FindArmorySet(std::span<const ArmorySetView> sets,
                                   std::uint16_t set_no) noexcept {
  for (const ArmorySetView& set : sets) {
    if (set.set_no == set_no) {
      return &set;
    }
  }
  return nullptr;
}

bool ArmoryPieceMatches(const ArmoryPieceView& piece, std::span<const ArmorySetView> sets,
                        std::string_view needle) {
  if (needle.empty() || core::AsciiContainsFolded(piece.name, needle)) {
    return true;
  }
  for (const std::string_view card : piece.cards) {
    if (core::AsciiContainsFolded(card, needle)) {
      return true;
    }
  }
  for (const std::string_view option : piece.options) {
    if (core::AsciiContainsFolded(option, needle)) {
      return true;
    }
  }
  for (const std::uint16_t set_no : piece.set_nos) {
    if (const ArmorySetView* set = FindArmorySet(sets, set_no);
        set != nullptr && core::AsciiContainsFolded(set->name, needle)) {
      return true;
    }
  }
  return false;
}

std::optional<std::uint32_t> AcceptArmoryPieceDrop() {
  std::optional<std::uint32_t> dropped_piece;
  if (!ImGui::BeginDragDropTarget()) {
    return dropped_piece;
  }
  // UNE PIÈCE QUI N'EST PAS RANGÉE NE S'Y LÂCHE PAS : elle est déjà hors de
  // l'armurerie.
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  const bool stored = carried != nullptr && carried->IsDataType(kArmoryPieceDragPayload) &&
                      carried->DataSize == static_cast<int>(sizeof(ArmoryPieceDrag)) &&
                      static_cast<const ArmoryPieceDrag*>(carried->Data)->stored;
  if (const ImGuiPayload* dropped =
          stored ? ImGui::AcceptDragDropPayload(kArmoryPieceDragPayload) : nullptr;
      dropped != nullptr) {
    dropped_piece = static_cast<const ArmoryPieceDrag*>(dropped->Data)->piece_no;
  }
  ImGui::EndDragDropTarget();
  return dropped_piece;
}

std::optional<std::uint16_t> CarriedArmoryPieceToWearFromBag() {
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  if (carried == nullptr || !carried->IsDataType(kArmoryPieceDragPayload) ||
      carried->DataSize != static_cast<int>(sizeof(ArmoryPieceDrag))) {
    return std::nullopt;
  }
  const auto& dragged = *static_cast<const ArmoryPieceDrag*>(carried->Data);
  if (dragged.unworn_bag_slot == 0 || !dragged.wearable_here) {
    return std::nullopt;
  }
  return dragged.unworn_bag_slot;
}

namespace {

// La pièce rangée qu'on tire, si ce personnage peut la porter ; nulle sinon.
[[nodiscard]] const ArmoryPieceDrag* CarriedStoredToWear() {
  const ImGuiPayload* const carried = ImGui::GetDragDropPayload();
  if (carried == nullptr || !carried->IsDataType(kArmoryPieceDragPayload) ||
      carried->DataSize != static_cast<int>(sizeof(ArmoryPieceDrag))) {
    return nullptr;
  }
  const auto* const dragged = static_cast<const ArmoryPieceDrag*>(carried->Data);
  return dragged->stored && dragged->wearable_here ? dragged : nullptr;
}

}  // namespace

std::optional<std::uint32_t> AcceptArmoryPieceToWear(ImGuiDragDropFlags flags) {
  const ImGuiPayload* const dropped =
      CarriedStoredToWear() != nullptr
          ? ImGui::AcceptDragDropPayload(kArmoryPieceDragPayload, flags)
          : nullptr;
  if (dropped == nullptr || !dropped->IsDelivery()) {
    return std::nullopt;
  }
  return static_cast<const ArmoryPieceDrag*>(dropped->Data)->piece_no;
}

std::optional<std::uint16_t> CarriedArmoryPieceToWearPlaces() {
  const ArmoryPieceDrag* const dragged = CarriedStoredToWear();
  if (dragged == nullptr) {
    return std::nullopt;
  }
  return dragged->wear_places;
}

ArmoryWindowAction DrawArmoryWindow(ArmoryWindowState& state, const ArmoryView& view,
                                    const SkinArt& art) {
  ArmoryWindowAction action;
  state.mannequins_drawn.clear();
  state.pieces_drawn.clear();
  state.looks.tab_drawn = false;
  state.looks.vignettes_drawn.clear();
  if (!state.open) {
    state.held_piece.reset();
    state.looks.held_look.reset();
    // FERMÉE D'AILLEURS — Échap, un raccourci —, elle rend aussi le verrou :
    // tant qu'on le tient, aucun autre compte de jeu n'ouvre l'armurerie.
    if (state.shown) {
      state.shown = false;
      action.verb = ArmoryVerb::kClose;
    }
    return action;
  }
  ComposeTitle(state, view);
  if (state.raise) {
    ImGui::SetNextWindowFocus();
    state.raise = false;
  }
  ImGui::SetNextWindowSize(ImVec2(Px(kArmoryFirstWidthPixels), Px(kArmoryFirstHeightPixels)),
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(Px(kArmoryLeastWidthPixels),
             std::max(Px(kArmoryLeastHeightPixels), state.least_height)),
      ImVec2(FLT_MAX, FLT_MAX));
  state.least_height = 0.0F;
  SetNextWindowBulletClickable(core::Tr("Menu de l'armurerie"));
  state.shown = true;
  const bool body_shown = BeginSkinnedWindow(state.title.c_str(), &state.open, art);
  // LA PUCE SE LIT MÊME REPLIÉE : la barre de titre répond sans le corps.
  if (TitleBulletClicked()) {
    action.settings_asked = true;
  }
  if (body_shown) {
    const float footer_height = SkinFooterHeight(art);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##recherche",
                             state.tab == ArmoryTab::kLooks
                                 ? core::Tr("Nom d'un costume")
                                 : core::Tr("Set, pièce, card, enchantement, option"),
                             state.search, sizeof(state.search));
    DrawStatusLines(view, art, action);
    DrawTabs(state, view, art, footer_height, action);
    DrawDeleteBox(state, view, art, action);
    DrawLegend(state, art, footer_height);
    DrawArmoryLookReveal(view.reveal, footer_height, action);
    // TOUTE LA FENÊTRE PREND CE QUE L'INVENTORY Y LÂCHE, quel que soit
    // l'onglet : même règle et même DEPOSIT que ses listes. Une cible plus
    // petite — une liste, la zone de dépôt, une place de fiche — passe devant,
    // ImGui donnant l'objet à la plus petite qui le prend.
    const ImRect whole = ImGui::GetCurrentWindow()->RootWindow->Rect();
    AcceptArmoryDepositOver(view, whole.Min, whole.Max, ImGui::GetWindowDrawList(),
                            "##fenetre_depot", action);
  }
  EndSkinnedWindow();
  // La croix : rendre le verrou au serveur.
  if (!state.open) {
    state.shown = false;
    state.held_piece.reset();
    action.verb = ArmoryVerb::kClose;
  }
  return action;
}

}  // namespace ro::ui
