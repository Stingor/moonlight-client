#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <imgui.h>

#include "ro/ui/quest_window.h"
#include "ro/ui/skin_art.h"
#include "ro/ui/skin_tooltip.h"

#include "quest_paint.h"
#include "ui_scale.h"
#include "ui_strings.h"

// LES PIÈCES QUE LES TROIS FICHIERS DU JOURNAL DES QUÊTES SE PARTAGENT : sa
// palette, ses mesures communes, et les deux volets.
//
// En-tête PRIVÉ. Les mesures sont en PIXELS D'ART ; l'échelle de l'interface
// s'y applique à l'emploi, comme dans les fenêtres voisines.
namespace ro::ui::quest_window {

using quest_paint::Painter;

// ── LA PALETTE ──────────────────────────────────────────────────────────────
//
// LE JOURNAL SE POSE SUR LE PAPIER de l'habillage, celui des bulles et des
// descriptions : ses deux volets s'y étendent. Ses propres couleurs, choisies
// pour du blanc, s'y traduisent par `OnPaper` ; le texte courant, le texte
// secondaire et les trois états prennent ceux du thème.

// Le titre d'une ligne, et celui du détail.
inline constexpr ImU32 kRowTitleText = IM_COL32(0x22, 0x53, 0x95, 0xFF);
inline constexpr ImU32 kDetailTitleText = IM_COL32(0x1D, 0x32, 0x55, 0xFF);
// Le temps qui reste, au repos.
inline constexpr ImU32 kTimeText = IM_COL32(0x4A, 0x5A, 0x78, 0xFF);
// La pastille « Nouveau ».
inline constexpr ImU32 kFreshFill = IM_COL32(0xE0, 0x5A, 0x2B, 0xFF);
inline constexpr ImU32 kFreshText = IM_COL32(0xFF, 0xFF, 0xFF, 0xFF);
// Les barres d'avancée : en cours, remplie.
inline constexpr quest_paint::BarColors kProgressBar{
    .fill = IM_COL32(0x52, 0x7B, 0xCE, 0xFF), .background = IM_COL32(0xDC, 0xE2, 0xEE, 0xFF)};
inline constexpr quest_paint::BarColors kProgressBarDone{.fill = IM_COL32(0x3A, 0xA6, 0x4A, 0xFF),
                                                         .background = kProgressBar.background};
// Le filet qui sépare deux lignes, deux sections.
inline constexpr ImU32 kRuleColor = IM_COL32(0xD6, 0xDB, 0xE6, 0xFF);

[[nodiscard]] inline ImU32 Paper() { return PaintingLook().paper; }
// Une couleur de la palette, posée sur le papier.
[[nodiscard]] inline ImU32 PaperColor(ImU32 color) { return OnPaper(color, Paper()); }
// Un texte de la palette, posé sur le papier et gardé lisible.
[[nodiscard]] inline ImU32 PaperInk(ImU32 color) {
  return ReadableOn(OnPaper(color, Paper()), Paper());
}
// Le texte courant : le résumé d'une ligne, le corps du détail.
[[nodiscard]] inline ImU32 BodyInk() { return PaintingLook().paper_text; }
// Ce qui se dit en second : dates, comptes, textes vides.
[[nodiscard]] inline ImU32 FaintInk() { return ReadableOn(PaintingLook().faint_text, Paper()); }
// Un état : un objectif rempli (réussite), un temps qui presse (avertissement),
// une échéance passée (échec).
[[nodiscard]] inline ImU32 ToneInk(SkinTone tone) {
  return ReadableOn(PaintingLook().Tone(tone), Paper());
}
[[nodiscard]] inline quest_paint::BarColors PaperBar(const quest_paint::BarColors& colors) {
  return {.fill = PaperColor(colors.fill), .background = PaperColor(colors.background)};
}

// ── LES MESURES COMMUNES ────────────────────────────────────────────────────

// Le filtre qui laisse tout passer, celui de l'état par défaut.
inline constexpr std::string_view kAllCategory = "all";
// Entre l'étape des recommandées et le titre de la quête qu'elle porte.
inline constexpr std::string_view kChainPathStep = " › ";

// « 18/22 » : le rang d'une quête dans sa suite. Voir `QuestRowView::step_rank`.
[[nodiscard]] inline std::string StepRankText(const QuestRowView& row) {
  return std::to_string(row.step_rank) + "/" + std::to_string(row.step_count);
}
// La colonne de la liste.
inline constexpr float kListWidth = 360.0F;
// Les tailles de texte : le titre d'une ligne, son résumé et ce qui l'entoure,
// la pastille ; le titre du détail et son corps.
inline constexpr float kRowTitleSize = 13.0F;
inline constexpr float kRowTextSize = 12.0F;
inline constexpr float kPillTextSize = 10.0F;
inline constexpr float kDetailTitleSize = 16.0F;
inline constexpr float kDetailBodySize = 13.0F;
// L'icône de catégorie, dans une ligne comme dans un en-tête de groupe.
inline constexpr float kIconWidth = 26.0F;
inline constexpr float kIconHeight = 29.0F;
// UNE LIGNE DE LISTE, au journal, à l'historique comme à l'atlas : où tombent
// son icône et son texte, la marge de sa colonne de droite, et l'écart entre
// deux de ses pièces.
inline constexpr float kRowIconLeft = 6.0F;
inline constexpr float kRowTextLeft = 38.0F;
inline constexpr float kRowRightPad = 8.0F;
inline constexpr float kRowColumnGap = 6.0F;
// Un trait d'un pixel : un filet, un souligné.
inline constexpr float kRulePixels = 1.0F;

// La largeur disponible, en pixels d'art.
[[nodiscard]] inline float ArtWidth() { return ImGui::GetContentRegionAvail().x / Scale(); }

// La souris est-elle sur ce rectangle d'art, dans la fenêtre courante ?
[[nodiscard]] inline bool Pointed(const Painter& paint, float x, float y, float width,
                                  float height) {
  return ImGui::IsWindowHovered() &&
         ImGui::IsMouseHoveringRect(paint.At(x, y), paint.At(x + width, y + height));
}

// Une pastille : la marge autour de son texte, et l'arrondi de ses coins.
inline constexpr float kPillPaddingX = 4.0F;
inline constexpr float kPillPaddingY = 1.0F;
inline constexpr float kPillRounding = 3.0F;

[[nodiscard]] inline float PillWidth(const Painter& paint, std::string_view text, float size) {
  return paint.TextWidth(text, size) + 2.0F * kPillPaddingX;
}
[[nodiscard]] inline float PillHeight(const Painter& paint, float size) {
  return paint.TextHeight(size) + 2.0F * kPillPaddingY;
}

// UNE PASTILLE : un aplat arrondi, son texte dedans. Rend sa largeur.
inline float PaintPill(const Painter& paint, float x, float y, std::string_view text, float size,
                       ImU32 fill, ImU32 ink) {
  const float width = PillWidth(paint, text, size);
  paint.into()->AddRectFilled(paint.At(x, y), paint.At(x + width, y + PillHeight(paint, size)),
                              fill, kPillRounding * paint.scale());
  paint.Text(x + kPillPaddingX, y + kPillPaddingY, text, size, ink);
  return width;
}

// LA PLACE D'UNE IMAGE RAMENÉE DANS UNE BOÎTE, proportions gardées, centrée :
// ses deux coins d'écran.
[[nodiscard]] inline std::pair<ImVec2, ImVec2> FittedCorners(const Painter& paint,
                                                             const SkinImage& image, float x,
                                                             float y, float width, float height) {
  const float ratio = std::min(width / image.width, height / image.height);
  const float shown_width = std::floor(image.width * ratio);
  const float shown_height = std::floor(image.height * ratio);
  const float left = x + std::floor((width - shown_width) * 0.5F);
  const float top = y + std::floor((height - shown_height) * 0.5F);
  return {paint.At(left, top), paint.At(left + shown_width, top + shown_height)};
}

// UNE IMAGE RAMENÉE DANS UNE BOÎTE. Absente, rien.
inline void PaintFitted(const Painter& paint, const SkinImage& image, float x, float y, float width,
                        float height) {
  if (!image.usable() || width <= 0.0F || height <= 0.0F) {
    return;
  }
  const auto [from, to] = FittedCorners(paint, image, x, y, width, height);
  paint.into()->AddImage(image.id, from, to);
}

// La même, peinte sur du blanc, posée sur le papier : voir `PaintOnPaper`.
inline void PaintFittedOnPaper(const Painter& paint, const SkinImage& image, float x, float y,
                               float width, float height) {
  if (!image.usable() || width <= 0.0F || height <= 0.0F) {
    return;
  }
  const auto [from, to] = FittedCorners(paint, image, x, y, width, height);
  PaintOnPaper(paint.into(), image, from, to, Paper());
}

// ── CE QUE LES VOLETS DEMANDENT À LA FENÊTRE ────────────────────────────────
//
// 🔴 UN SURGISSANT S'OUVRE AU NIVEAU DE LA FENÊTRE, jamais dans un volet : son
// identité se hache avec la pile d'ids du moment, et la boîte qui le dessine
// vit au niveau de la fenêtre. Les volets ARMENT, la fenêtre ouvre.
struct PaneRequests {
  // Le menu d'une récompense, que son clic droit arme : celui de la fenêtre.
  ItemLinkMenu& reward_menu;
  // Le menu d'un lieu de la description, que son clic droit arme.
  QuestPlaceMenu& place_menu;
  // « Tout oublier » cliqué : la confirmation s'ouvre.
  bool forget_all_asked = false;
};

// UN CLIC DROIT VIENT DE TOMBER SUR LE DERNIER ÉLÉMENT : son menu est à armer
// (`QuestWindowState::row_menu`).
[[nodiscard]] bool RowMenuAsked();

// LE LIEU D'UN PNJ, ou la case d'un lieu, pour « Y aller » ; rien sans carte.
[[nodiscard]] std::optional<RichPlace> NpcPlace(const std::optional<QuestNpcView>& npc);

// LE TEXTE D'UNE LISTE VIDE, gris, centré sous le haut de la liste.
void DrawEmptyText(const char* text);
// CE QU'UNE LISTE VIDE DIT, selon l'onglet, la recherche et le filtre. ⚠ DÉJÀ
// TRADUIT.
[[nodiscard]] const char* EmptyListText(const QuestWindowState& state, const QuestWindowView& view);

// Le fond d'une ligne : l'art étiré à la largeur, sinon un aplat et son filet ;
// puis le voile du survol. Tous posés sur le papier.
void PaintRowBack(const Painter& paint, const QuestArt& art, float width, float height,
                  bool selected, bool hovered);

// LES ÉTAPES RECOMMANDÉES EN COURS, en tête de l'onglet « En cours »
// (`quest_window_journeys.cpp`) ; rien sans étape.
void DrawJourneyRows(const QuestWindowView& view, QuestWindowAction& action);

// L'HISTORIQUE (`quest_window_history.cpp`) : une ligne par quête sortie du
// journal, ou ce que dit la liste vide.
void DrawHistoryRows(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                     const SkinArt& skin, QuestWindowAction& action);

// L'ATLAS : le filtre d'état sous la recherche, les régions et leurs lignes, et
// le détail de la quête choisie (`quest_window_atlas.cpp`).
void DrawAtlasFilterRow(QuestWindowState& state, const SkinArt& skin);
void DrawAtlasRows(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                   QuestWindowAction& action);
void DrawAtlasDetail(QuestWindowState& state, const QuestAtlasRowView& row, bool staff_tools,
                     const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests);
// LE BOUTON DE LA PAGE D'iRO WIKI, au détail de l'atlas comme du journal ;
// rien sans adresse.
void DrawWikiButton(std::string_view address, bool whole_episode, const SkinArt& skin,
                    QuestWindowAction& action);

// LA COLONNE DE GAUCHE : filtres, groupes, lignes ou historique.
void DrawListColumn(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                    const SkinArt& skin, float height, QuestWindowAction& action,
                    PaneRequests& requests);

// LE DÉTAIL de la quête choisie, ou le filigrane quand rien ne l'est.
void DrawDetail(QuestWindowState& state, const QuestWindowView& view, const QuestArt& art,
                const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests);

// ── LES BRIQUES DU DÉTAIL ───────────────────────────────────────────────────
//
// Partagées par le détail d'une quête et le parcours d'une affiche.

// L'écart sous le titre, entre deux blocs, et autour du filet d'une section.
inline constexpr float kBlockGap = 4.0F;
inline constexpr float kSectionGap = 8.0F;

// UN TEXTE EN GRAS, replié à `wrap` pixels d'écran.
void BoldText(std::string_view text, ImU32 color, float wrap);
// UN PARAGRAPHE COLORÉ, toujours replié au bord du volet.
void ColoredParagraph(ImU32 color, std::string_view text);
// LE FILET qui ouvre une section, puis son titre.
void SectionHeading(const char* title);
// Le PNJ ou le lieu, « Y aller », et pour le staff « S'y téléporter ».
// `lead` remplace l'intitulé « PNJ : » ou « Lieu : » ; nul : celui-là.
void DrawNpc(const std::optional<QuestNpcView>& place, bool staff_tools, const SkinArt& skin,
             QuestWindowAction& action, const char* lead = nullptr);
// LES RÉCOMPENSES d'une quête : expérience, puis les items et leurs gestes.
void DrawRewards(const QuestRowView& row, QuestWindowAction& action, PaneRequests& requests);
// DES LIGNES BALISÉES, aux liens actifs : un lieu guide, une adresse remonte, un
// objet ou un monstre a les gestes de tout lien de son genre — ils s'écrivent
// dans `action.item`. Le clic droit d'un objet, d'un monstre ou d'un lieu arme
// son menu, celui de la fenêtre.
void DrawMarkedLines(const char* id, std::span<const std::string> lines, QuestWindowAction& action,
                     PaneRequests& requests);

// LE PARCOURS D'UNE AFFICHE, en plan de métro : sa progression, l'étape à faire
// maintenant, la légende, puis chaque ligne et ses arrêts.
void DrawChain(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
               bool staff_tools, const SkinArt& skin, QuestWindowAction& action,
               PaneRequests& requests);

}  // namespace ro::ui::quest_window
