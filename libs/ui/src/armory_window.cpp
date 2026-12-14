// Le cadre de l'armurerie : titre, recherche, onglets, pied. Voir l'en-tête.

#include "ro/ui/armory_window.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include "ro/core/ascii.h"
#include "ro/core/i18n.h"
#include "ro/ui/bug_report_window.h"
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

// LES JAUGES : l'épaisseur de leur barre, leur écart, le fond de la barre, et
// la couleur de chaque seuil.
constexpr float kGaugeBarPixels = 3.0F;
constexpr float kGaugeGapPixels = 12.0F;
// La recherche garde au moins cette largeur, quitte à pousser les jauges.
constexpr float kSearchLeastPixels = 160.0F;
constexpr ImU32 kGaugeTrackColor = IM_COL32(0, 0, 0, 40);
constexpr ImU32 kGaugeCalmColor = IM_COL32(86, 168, 92, 255);
constexpr ImU32 kGaugeNearColor = IM_COL32(226, 146, 46, 255);
constexpr ImU32 kGaugeFullColor = IM_COL32(200, 50, 40, 255);

[[nodiscard]] ImU32 GaugeColor(ArmoryGaugeTone tone) noexcept {
  switch (tone) {
    case ArmoryGaugeTone::kCalm:
      return kGaugeCalmColor;
    case ArmoryGaugeTone::kNear:
      return kGaugeNearColor;
    case ArmoryGaugeTone::kFull:
      return kGaugeFullColor;
  }
  return kGaugeCalmColor;
}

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

// LE TEXTE D'UNE JAUGE : « 11/1000 pièces » sous son plafond, « 11 pièces »
// sans lui. ⚠ CHAQUE FORMAT RESTE UN LITTÉRAL, traduit sur place.
void GaugeLabel(ArmoryGaugeKind kind, int count, std::optional<int> capacity,
                std::array<char, 64>& into) {
  switch (kind) {
    case ArmoryGaugeKind::kPieces:
      if (capacity.has_value()) {
        std::snprintf(into.data(), into.size(), core::Tr("%d/%d pièces"), count, *capacity);
      } else {
        std::snprintf(into.data(), into.size(), core::Tr("%d pièces"), count);
      }
      return;
    case ArmoryGaugeKind::kCostumes:
      if (capacity.has_value()) {
        std::snprintf(into.data(), into.size(), core::Tr("%d/%d costumes"), count, *capacity);
      } else {
        std::snprintf(into.data(), into.size(), core::Tr("%d costumes"), count);
      }
      return;
    case ArmoryGaugeKind::kSets:
      if (capacity.has_value()) {
        std::snprintf(into.data(), into.size(), core::Tr("%d/%d sets"), count, *capacity);
      } else {
        std::snprintf(into.data(), into.size(), core::Tr("%d sets"), count);
      }
      return;
  }
}

// UNE JAUGE sous son plafond. `known` : la liste a dit ses plafonds, et un
// plafond nul ferme l'étagère. Un plafond inconnu ne s'écrit pas : « 0 » se
// lirait comme un plafond.
[[nodiscard]] ArmoryGaugeView GaugeOf(ArmoryGaugeKind kind, int count, int capacity, bool known) {
  ArmoryGaugeView gauge{.shown = true};
  std::array<char, 64> label = {};
  if (capacity > 0 || known) {
    GaugeLabel(kind, count, capacity, label);
    gauge.share = capacity > 0
                      ? std::min(1.0F, static_cast<float>(count) / static_cast<float>(capacity))
                      : 1.0F;
    gauge.tone = capacity > 0 ? ArmoryGaugeToneOf(count, capacity) : ArmoryGaugeTone::kFull;
  } else {
    GaugeLabel(kind, count, std::nullopt, label);
  }
  gauge.label = label.data();
  return gauge;
}

// LE TITRE COURT ET LES JAUGES. `###` FIGE L'IDENTITÉ de la fenêtre : sans
// lui, elle perdrait sa place quand la langue change.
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
  std::array<char, 64> shown = {};
  std::snprintf(shown.data(), shown.size(), "%s###%s", core::Tr("Armurerie"), kArmoryWindowId);
  state.title = shown.data();
  state.gauges[static_cast<std::size_t>(ArmoryGaugeKind::kPieces)] =
      GaugeOf(ArmoryGaugeKind::kPieces, pieces, view.piece_capacity, view.shelves_known);
  // TANT QUE LE PLAFOND DES COSTUMES N'EST PAS CONNU, leur jauge ne se montre
  // pas.
  ArmoryGaugeView& costume_gauge =
      state.gauges[static_cast<std::size_t>(ArmoryGaugeKind::kCostumes)];
  costume_gauge =
      view.costume_capacity > 0 || view.shelves_known
          ? GaugeOf(ArmoryGaugeKind::kCostumes, costumes, view.costume_capacity, view.shelves_known)
          : ArmoryGaugeView{};
  // Les sets n'ont pas d'étagère : leur plafond est connu ou non, jamais nul.
  state.gauges[static_cast<std::size_t>(ArmoryGaugeKind::kSets)] =
      GaugeOf(ArmoryGaugeKind::kSets, sets, view.set_capacity, false);
}

// LES JAUGES, à droite de la recherche : le nombre, et dessous une barre fine
// de la couleur du seuil atteint.
void DrawGauges(const ArmoryWindowState& state) {
  const float bar_height = Px(kGaugeBarPixels);
  const float gap = Px(kGaugeGapPixels);
  ImDrawList* const into = ImGui::GetWindowDrawList();
  bool first = true;
  for (const ArmoryGaugeView& gauge : state.gauges) {
    if (!gauge.shown) {
      continue;
    }
    if (!first) {
      ImGui::SameLine(0.0F, gap);
    }
    first = false;
    const ImU32 color = GaugeColor(gauge.tone);
    const ImVec2 text = ImGui::CalcTextSize(gauge.label.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float frame = ImGui::GetFrameHeight();
    ImGui::Dummy(ImVec2(text.x, frame));
    const float text_top = at.y + (frame - text.y - bar_height) * 0.5F;
    into->AddText(
        ImVec2(at.x, text_top),
        gauge.tone == ArmoryGaugeTone::kCalm ? ImGui::GetColorU32(ImGuiCol_TextDisabled) : color,
        gauge.label.c_str());
    if (gauge.share >= 0.0F) {
      const float bar_top = text_top + text.y;
      into->AddRectFilled(ImVec2(at.x, bar_top), ImVec2(at.x + text.x, bar_top + bar_height),
                          kGaugeTrackColor);
      into->AddRectFilled(ImVec2(at.x, bar_top),
                          ImVec2(at.x + text.x * gauge.share, bar_top + bar_height), color);
    }
  }
}

// La largeur que les jauges prendront, pour laisser le reste à la recherche.
[[nodiscard]] float GaugesWidth(const ArmoryWindowState& state) {
  float width = 0.0F;
  for (const ArmoryGaugeView& gauge : state.gauges) {
    if (gauge.shown) {
      width += ImGui::CalcTextSize(gauge.label.c_str()).x + Px(kGaugeGapPixels);
    }
  }
  return width;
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
  // LE BILAN SE REPLIE au bord de la fenêtre : un refus nommé et son remède
  // dépassent sa largeur.
  if (!view.notice.empty()) {
    const std::string notice(view.notice);
    ImGui::PushTextWrapPos(0.0F);
    if (view.notice_tone == ArmoryTone::kRefusal) {
      ImGui::TextColored(refusal, "%s", notice.c_str());
    } else {
      ImGui::TextUnformatted(notice.c_str());
    }
    ImGui::PopTextWrapPos();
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
    DrawArmoryLooksTab(state, view, art, bottom_room, action);
    ImGui::EndTabItem();
  }
  std::snprintf(label.data(), label.size(), "%s###journal", core::Tr("Journal"));
  if (view.journal != nullptr &&
      ImGui::BeginTabItem(label.data(), nullptr, flags_for(ArmoryTab::kJournal))) {
    state.tab = ArmoryTab::kJournal;
    DrawArmoryJournalTab(state, view, art, bottom_room, action);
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

void NoteArmoryLeastWidth(ArmoryWindowState& state, float line_right) {
  // CE QUI DÉPASSE LE BORD DE LA FENÊTRE COURANTE s'ajoute à la largeur de
  // l'armurerie, et ce qui y tient s'en retranche : la mesure vaut aussi dans
  // une fenêtre-enfant, sa barre de défilement comprise. ImGui tronque la
  // taille d'une fenêtre à l'entier : l'arrondi se fait vers le haut.
  const ImGuiWindow* here = ImGui::GetCurrentWindow();
  const float needed = here->RootWindow->Size.x + (line_right - here->WorkRect.Max.x);
  state.least_width = std::max(state.least_width, std::ceil(needed));
}

float ArmoryTableMargins(int columns) {
  const ImGuiStyle& style = ImGui::GetStyle();
  // Le cadre : un trait de chaque côté.
  constexpr float kOuterBorders = 2.0F;
  return static_cast<float>(columns) * 2.0F * style.CellPadding.x + kOuterBorders +
         style.ScrollbarSize;
}

void DrawArmoryMark(ImDrawList* into, ImVec2 center, float radius, ArmoryMark mark) {
  into->AddCircleFilled(center, radius, ArmoryMarkColor(mark));
  into->AddCircle(center, radius, kMarkEdgeColor);
}

ArmoryGaugeTone ArmoryGaugeToneOf(int count, int capacity) noexcept {
  if (capacity <= 0) {
    return ArmoryGaugeTone::kCalm;
  }
  const float share = static_cast<float>(count) / static_cast<float>(capacity);
  if (share >= kArmoryGaugeFullShare) {
    return ArmoryGaugeTone::kFull;
  }
  return share >= kArmoryGaugeNearShare ? ArmoryGaugeTone::kNear : ArmoryGaugeTone::kCalm;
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
  for (const std::string_view enchant : piece.enchants) {
    if (core::AsciiContainsFolded(enchant, needle)) {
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
  // La ligne groupée tirée l'image d'avant a été lâchée ou abandonnée.
  if (ImGui::GetDragDropPayload() == nullptr) {
    state.group_drag.clear();
  }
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
      ImVec2(std::max(Px(kArmoryLeastWidthPixels), state.least_width),
             std::max(Px(kArmoryLeastHeightPixels), state.least_height)),
      ImVec2(FLT_MAX, FLT_MAX));
  state.least_height = 0.0F;
  state.least_width = 0.0F;
  SetNextWindowBulletClickable(core::Tr("Menu de l'armurerie"));
  PoseBugReportButton(state.bug_report);
  state.shown = true;
  const bool body_shown = BeginSkinnedWindow(state.title.c_str(), &state.open, art);
  // LA PUCE SE LIT MÊME REPLIÉE : la barre de titre répond sans le corps.
  if (TitleBulletClicked()) {
    action.settings_asked = true;
  }
  // Le seul bouton de la barre de titre : le premier posé.
  action.report_bug = state.bug_report && TitleActionClicked(0);
  if (body_shown) {
    const float footer_height = SkinFooterHeight(art);
    ImGui::SetNextItemWidth(
        std::max(Px(kSearchLeastPixels), ImGui::GetContentRegionAvail().x - GaugesWidth(state)));
    ImGui::InputTextWithHint("##recherche",
                             state.tab == ArmoryTab::kLooks
                                 ? core::Tr("Nom d'un costume")
                                 : core::Tr("Set, pièce, card, enchantement, option"),
                             state.search, sizeof(state.search));
    ImGui::SameLine(0.0F, Px(kGaugeGapPixels));
    DrawGauges(state);
    DrawStatusLines(view, art, action);
    DrawTabs(state, view, art, footer_height, action);
    DrawDeleteBox(state, view, art, action);
    DrawArmoryUnlockBox(state, view, art, action);
    DrawArmoryUnlockAllBox(state, view, art, action);
    DrawArmoryGroupPrompt(state, view, art, action);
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
