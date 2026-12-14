#pragma once

// Ce que les fichiers de l'armurerie partagent. Voir `ro/ui/armory_window.h`.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "ro/ui/armory_set_model.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/skin_art.h"

namespace ro::ui {

// Les colonnes de la table des pièces, dans l'ordre de déclaration.
enum class ArmoryColumn : int { kFavorite, kPiece, kSets, kPlace, kGesture };
inline constexpr int kArmoryColumnCount = static_cast<int>(ArmoryColumn::kGesture) + 1;

[[nodiscard]] constexpr int ArmoryColumnRank(ArmoryColumn column) noexcept {
  return static_cast<int>(column);
}

// L'icône d'une ligne, en pixels d'art.
inline constexpr float kArmoryRowIconPixels = 24.0F;
// Les étages de texte d'une ligne de la table : le nom et ce qu'il porte, en
// deux, ou en trois quand les enchants et les options ont le leur.
inline constexpr float kArmoryCompactRowLines = 2.0F;
inline constexpr float kArmoryDetailedRowLines = 3.0F;
// Le rayon d'une pastille d'état, en pixels d'art.
inline constexpr float kArmoryMarkRadiusPixels = 4.0F;
// Le séparateur des listes courtes : cards, comptes d'un résumé.
inline constexpr std::string_view kArmoryListSeparator = " · ";
// Le liseré d'une cible qu'on peut viser avec la pièce traînée, en pixels d'art.
// Un arrondi et un trait d'emphase suivent l'échelle ; un filet d'un pixel, non,
// comme les bordures d'ImGui.
inline constexpr ImU32 kArmoryDropLitColor = IM_COL32(74, 136, 220, 255);
inline constexpr float kArmoryDropLitPixels = 2.0F;
// Une zone de dépôt au repos : son cadre, en pixels d'art.
inline constexpr float kArmoryDropZoneRoundingPixels = 4.0F;
inline constexpr ImU32 kArmoryDropZoneFill = IM_COL32(0, 0, 0, 18);
inline constexpr ImU32 kArmoryDropZoneEdge = IM_COL32(0, 0, 0, 90);

// L'onglet Pièces, sous la barre d'onglets. `bottom_room` : ce que le pied de
// la fenêtre réserve sous lui.
void DrawArmoryPiecesTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         float bottom_room, ArmoryWindowAction& action);

// L'onglet Sur moi : les pièces que le personnage connecté tient.
// L'ONGLET JOURNAL (armory_journal.cpp) : `view.journal` non nul.
void DrawArmoryJournalTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                          float bottom_room, ArmoryWindowAction& action);

void DrawArmoryOnMeTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                       float bottom_room, ArmoryWindowAction& action);

// Refait les lignes et les comptes de l'onglet Sur moi, si la révision ou la
// recherche a changé depuis la dernière fois.
void RefreshArmoryOnMeOrder(ArmoryWindowState& state, const ArmoryView& view);

// UNE TABLE DE PIÈCES, celle de l'onglet Pièces comme celle de l'onglet Sur
// moi : les mêmes colonnes, les mêmes lignes, et seules les visibles se
// posent.
struct ArmoryPieceTable {
  // Le tri que ses en-têtes montrent et que leurs clics changent.
  ArmoryHeaderSort* sort = nullptr;
  // L'identité de la table, qui garde la largeur de ses colonnes.
  const char* id = "";
  // Des rangs de lignes (`ArmoryRowPiece`), dans leur ordre.
  std::span<const int> order;
  // Le nombre de pièces de chaque ligne, au même rang ; vide : une chacune.
  std::span<const int> counts;
  // Les rangs de ces pièces, au même rang ; vide sans groupement.
  std::span<const std::vector<int>> members;
  // Ce que dit une table sans ligne quand l'armurerie, elle, a des pièces.
  const char* empty_text = "";
  // La hauteur passée à ImGui : négative, ce qu'elle laisse sous elle.
  float height = 0.0F;
};
void DrawArmoryPieceTable(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                          const ArmoryPieceTable& table, ArmoryWindowAction& action);

// LA MÊME TABLE EN GRILLE D'ICÔNES, comme l'Inventory : une case par ligne de
// `table` — même ordre, même groupement —, son icône, son badge, l'étoile
// d'une favorite et la pastille de son endroit, et les gestes de la ligne.
// Pas d'en-tête : le tri se choisit au combo.
void DrawArmoryPieceGrid(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         const ArmoryPieceTable& table, ArmoryWindowAction& action);

// CE QUE DIT UNE TABLE OU UNE GRILLE SANS LIGNE, ou nul quand elle en a, ou
// que la ligne d'état dit déjà pourquoi rien ne se montre.
[[nodiscard]] const char* ArmoryEmptyPiecesText(const ArmoryView& view,
                                                const ArmoryPieceTable& table);

// TOUTE UNE LISTE PREND CE QUE L'INVENTORY Y LÂCHE, comme la zone de dépôt :
// la même règle, le même DEPOSIT. `least`, `most` : la zone, déjà posée ;
// `paint_into` : la liste de dessin de la fenêtre-enfant qui la remplit, où
// son éclairage passe par-dessus les lignes ; `id` : propre à la zone.
// L'éclairage ne couvre la zone qu'au survol, et seulement quand c'est elle
// qui recevrait l'objet — une cible plus petite qu'elle reste prioritaire.
void AcceptArmoryDepositOver(const ArmoryView& view, ImVec2 least, ImVec2 most,
                             ImDrawList* paint_into, const char* id, ArmoryWindowAction& action);

// LES LIGNES IDENTIQUES EN UNE : `order`, déjà trié, ne garde que la première
// de chaque groupe, à sa place, `counts` reçoit le nombre de ses pièces et
// `members` leurs rangs, la première en tête.
// Se groupent les lignes de même sorte (`ArmoryPieceView::alike`), au même
// endroit, portées ou non de même, pièces ou objets du sac de même. Restent
// seules une favorite, une pièce qu'un set cite — sa colonne « Sets » la
// distingue —, et ce qui attend un verdict ou que l'Inventory n'a plus.
void FoldArmoryAlike(const ArmoryView& view, std::vector<int>& order, std::vector<int>& counts,
                     std::vector<std::vector<int>>& members);

// LA QUESTION « COMBIEN » d'un geste groupé, quand elle est posée ; elle se
// retire si les gestes se ferment.
void DrawArmoryGroupPrompt(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                           ArmoryWindowAction& action);

// « Grouper » ou « Dégrouper », à droite de ce qui est déjà posé sur la ligne.
void DrawArmoryGroupButton(ArmoryWindowState& state, const SkinArt& art);

// « Compact » ou « Détaillé », à droite de ce qui est déjà posé sur la ligne :
// les lignes des tables de pièces en deux ou en trois étages.
void DrawArmoryDetailButton(ArmoryWindowState& state, const SkinArt& art);

// « Ranger l'équipement non porté », avec son compte, calé à droite de la
// ligne en cours ; la fenêtre ne se rétrécit pas sous la ligne entière.
void DrawArmoryStoreUnwornButton(ArmoryWindowState& state, const ArmoryView& view,
                                 const SkinArt& art, ArmoryWindowAction& action);

// L'onglet Sets : la grille, ou la fiche du set ouvert.
void DrawArmorySetsTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                       float bottom_room, ArmoryWindowAction& action);

// LE PANNEAU DE RÉVÉLATION, par-dessus l'onglet montré, en bas à droite de la
// fenêtre et au-dessus de son pied (`footer_height`). Rien sans look à
// révéler. Un clic dessus le ferme.
void DrawArmoryLookReveal(const ArmoryRevealView& reveal, float footer_height,
                          ArmoryWindowAction& action);

// L'onglet Looks : la collection des costumes. Voir `ro/ui/armory_look_model.h`.
void DrawArmoryLooksTab(ArmoryWindowState& state, const ArmoryView& armory, const SkinArt& art,
                        float bottom_room, ArmoryWindowAction& action);

// ── LA GARDE-ROBE (armory_wardrobe.cpp) ─────────────────────────────────────
// Ce que tient chaque place, au-dessus de la grille ; rien sans garde-robe.
void DrawArmoryWardrobeBand(const ArmoryLooksView& view, const SkinArt& art,
                            ArmoryWindowAction& action);
// Les gestes du menu d'une vignette, sous ceux de consultation.
void DrawArmoryWardrobeMenu(ArmoryLooksState& looks, const ArmoryLooksView& view,
                            const ArmoryLookView& look, bool gestures_open,
                            ArmoryWindowAction& action);
// Ce que l'infobulle d'un look dit de la garde-robe.
void DrawArmoryWardrobeTooltip(const ArmoryLooksView& view, const ArmoryLookView& look);
// LA CONFIRMATION DU DÉBLOCAGE, au niveau de la fenêtre : une boîte ouverte
// sous l'onglet ne paraîtrait jamais.
void DrawArmoryUnlockBox(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         ArmoryWindowAction& action);
// Celle de « Débloquer les looks rangés », au même niveau.
void DrawArmoryUnlockAllBox(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                            ArmoryWindowAction& action);

// ── LES MARQUES DE SET (armory_set_marks.cpp) ─────────────────────────────
// La pastille d'une marque, `side` de côté ; vide, un filet.
void DrawArmorySetSwatch(ImDrawList* into, ImVec2 at, float side, std::uint8_t color);
// Le bandeau du haut d'une carte, à son arrondi ; rien sans marque.
void DrawArmorySetBand(ImDrawList* into, ImVec2 at, float width, float rounding,
                       std::uint8_t color);
// LE CHOIX DE LA MARQUE, dans un menu ouvert : chaque teinte et sa pastille,
// celle du set cochée. Une autre choisie rend `kStyleSet`, le verrou tel
// qu'il est.
void DrawArmorySetHueChoices(const ArmorySetView& set, bool gestures_open,
                             ArmoryWindowAction& action);
// LE CADENAS d'un set verrouillé, `side` de côté.
void DrawArmorySetLock(ImDrawList* into, ImVec2 at, float side, ImU32 color);
// LE VERROU SE POSE OU SE LÈVE dans un menu ouvert : `kStyleSet`, la marque
// telle qu'elle est.
void DrawArmorySetLockChoice(const ArmorySetView& set, bool gestures_open,
                             ArmoryWindowAction& action);
// POURQUOI un geste est gris sur un set verrouillé.
[[nodiscard]] const char* ArmorySetLockedReason();

// LA LIGNE DU HAUT DE LA FICHE (armory_set_header.cpp) : le retour, le nom
// et son renommage, la copie, le job, les comptes.
void DrawArmorySetHeader(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                         const ArmorySetTally& tally, const SkinArt& art,
                         ArmoryWindowAction& action);

// La fiche du set ouvert, sous la barre d'onglets.
void DrawArmorySetSheet(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                        const SkinArt& art, float bottom_room, ArmoryWindowAction& action);

// Refait l'ordre des lignes et les comptes des filtres, si l'un de ce qui les
// a produits a changé depuis la dernière fois.
void RefreshArmoryOrder(ArmoryWindowState& state, const ArmoryView& view);

// LA CASE « PORTABLES PAR <personnage> », sous l'identifiant `id` : le même
// texte aux onglets Pièces et Sets, chacun sur son filtre.
bool DrawArmoryWearableBox(const char* id, bool* value, const ArmoryView& view, const SkinArt& art);

// Refait l'ordre des cartes de set, si la révision, la recherche ou la case
// des sets portables a changé.
void RefreshArmorySetOrder(ArmoryWindowState& state, const ArmoryView& view);

// L'ORDRE ENTIER DES SETS, celui que le serveur tient et change : `left`
// vient-il avant `right` ? Par leur rang, puis par leur numéro.
[[nodiscard]] bool ArmorySetComesFirst(const ArmorySetView& left,
                                       const ArmorySetView& right) noexcept;

// LA HAUTEUR D'UNE LIGNE DE LA TABLE : son icône, ou ses étages de texte —
// trois détaillée, deux sinon.
[[nodiscard]] float ArmoryPieceRowHeight(bool detailed);

// « PRENDRE » ET « ÉQUIPER » L'UN SOUS L'AUTRE : une ligne de `row_height`
// tient-elle deux boutons empilés ? Sinon, côte à côte.
[[nodiscard]] bool ArmoryGesturesStacked(float row_height, const SkinArt& art);

// LA LARGEUR DE DÉPART DE LA COLONNE « OÙ » : sa pastille et le plus long des
// endroits ordinaires d'une pièce de ce personnage. Celui d'une pièce sortie
// par un autre porte son nom, et « Plus dans l'Inventory » est rare : la
// colonne les coupe, l'infobulle les dit entiers.
[[nodiscard]] float ArmoryPlaceColumnWidth();

// LA COLONNE DE L'ÉTOILE : la case d'un bouton, plus la place qu'ImGui garde
// au bout droit de l'en-tête pour sa flèche de tri. L'étoile se centre à
// gauche de cette place, sur l'en-tête comme sur les lignes.
[[nodiscard]] float ArmoryStarSortRoom();
[[nodiscard]] float ArmoryStarColumnWidth();
[[nodiscard]] float ArmoryStarCenterX(float cell_min_x, float cell_max_x);

// LA PLACE QU'UNE TABLE DES PIÈCES GARDE AU MOINS : son en-tête et deux
// lignes. Sans elle, ImGui la réduirait à quatre pixels, et ce qui la suit
// sortirait de la fenêtre par le bas.
[[nodiscard]] float ArmoryPieceTableLeastHeight(bool detailed);

// L'ONGLET DIT LA HAUTEUR SOUS LAQUELLE IL NE TIENT PLUS : ce qui est déjà
// posé au-dessus du curseur, `table` pour la table, `below` pour ce qui la
// suit, pied de la fenêtre compris, et la marge du bas. Voir
// `ArmoryWindowState::least_height`.
void NoteArmoryLeastHeight(ArmoryWindowState& state, float table, float below);

// UNE LIGNE DE LA FENÊTRE COURANTE DIT OÙ ELLE FINIT, en x d'écran, posée à
// sa largeur naturelle : l'armurerie ne se rétrécit pas sous ce qui la
// laisse entière. Voir `ArmoryWindowState::least_width`.
void NoteArmoryLeastWidth(ArmoryWindowState& state, float line_right);

// CE QU'UNE TABLE DE `columns` COLONNES AJOUTE À LEURS LARGEURS : les marges
// de chaque cellule, le cadre et la barre de défilement.
[[nodiscard]] float ArmoryTableMargins(int columns);

// LA VUE D'UN RANG DE LIGNE : dans `ArmoryView::pieces`, puis, au-delà de
// leur nombre, dans `ArmoryView::bag_items`.
[[nodiscard]] const ArmoryPieceView& ArmoryRowPiece(const ArmoryView& view, int rank);

// LA CLÉ D'UNE LIGNE, unique dans la table : le numéro d'une pièce, ou la
// place d'un objet du sac marquée du bit haut, qu'aucun numéro ne porte.
inline constexpr std::uint32_t kArmoryBagRowKeyBit = 1U << 31U;
[[nodiscard]] constexpr std::uint32_t ArmoryRowKey(const ArmoryPieceView& piece) noexcept {
  return piece.bag_item ? (kArmoryBagRowKeyBit | piece.bag_slot) : piece.piece_no;
}

// Une ligne de la table, haute de `row_height`. Un objet du sac s'y range,
// change son étoile par le geste de l'Inventory, et ne se tire pas.
// `members` : les rangs des pièces que la ligne groupe, que son nom compte
// au-delà d'une ; vide, la ligne seule. Ses gestes visent la première, ou le
// groupe par la question « combien » quand le serveur sert l'organisation.
void DrawArmoryPieceRow(const ArmoryPieceView& piece, ArmoryWindowState& state,
                        const ArmoryView& view, const SkinArt& art, float row_height,
                        std::span<const int> members, ArmoryWindowAction& action);

// LES GESTES D'UNE PIÈCE SUR L'ÉLÉMENT QUI VIENT D'ÊTRE POSÉ — sa ligne ou sa
// case —, `clicked` au clic : Ctrl + clic et Maj + clic droit pour l'étoile,
// le double-clic qui reprend une pièce rangée, le glisser, l'infobulle et le
// menu. Une ligne et une case ne diffèrent que par leur dessin.
void HandleArmoryPieceGestures(const ArmoryPieceView& piece, std::span<const int> members,
                               ArmoryWindowState& state, const ArmoryView& view, bool clicked,
                               ArmoryWindowAction& action);

// LA PIÈCE TIRÉE, attachée au dernier élément posé : vers une place de set,
// quel que soit son endroit, ou hors de l'armurerie si elle y est rangée.
// `carried` dit d'où elle vient ; son numéro, son objet et son état se
// remplissent ici. Vrai pendant qu'elle est tirée.
bool DragArmoryPiece(const ArmoryPieceView& piece, ArmoryPieceDrag carried = {});

// LA ZONE « ÔTER DU SET », sous les places de la fiche : elle n'apparaît que
// pendant le glisser d'une pièce tirée d'une place de CE set, et la lâcher
// dessus ôte la pièce de sa place. Rien d'autre ne s'y lâche.
void DrawArmoryClearPlaceZone(const ArmoryView& view, const ArmorySetView& set,
                              ArmoryWindowAction& action);

// La ligne qui dit les raccourcis d'une place occupée, sous son infobulle.
[[nodiscard]] const char* ArmoryPlaceShortcutsText();

// L'infobulle d'une pièce : tout ce que sa ligne abrège, à côté de la pièce
// portée au même emplacement si `state` le veut, puis `note`.
void DrawArmoryPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view,
                            const ArmoryWindowState& state, std::string_view note = {});

// La ligne sous le nom d'une pièce : ses cards serties, ses places libres,
// puis ses enchants.
[[nodiscard]] std::string ArmoryPieceCardsLine(const ArmoryPieceView& piece);

// LE NOM D'UNE CARD DANS UNE LIGNE : sans « Card » ni l'emplacement entre
// crochets qui le suivent — « Mutant Coelacanth Card [Head] » devient
// « Mutant Coelacanth ». L'infobulle garde le nom entier.
[[nodiscard]] std::string_view ArmoryShortCardName(std::string_view card);

// Où se trouve la pièce, en mots : « Rangée », « Équipée », « Chez Lyra »…
[[nodiscard]] std::string ArmoryPiecePlaceText(const ArmoryPieceView& piece);

// Le set de ce numéro, nul s'il n'est pas dans la vue.
[[nodiscard]] const ArmorySetView* FindArmorySet(std::span<const ArmorySetView> sets,
                                                 std::uint16_t set_no) noexcept;

// Une pastille d'état.
void DrawArmoryMark(ImDrawList* into, ImVec2 center, float radius, ArmoryMark mark);

// UN PANTIN DANS SA BOÎTE, teint de `tint` : l'image garde ses proportions,
// ses pieds au bas de la boîte. 🔴 AVEC UN EFFET DE CHAPEAU, il se réduit et
// se lève — `kArmoryLookEffectDollScale` —, et l'effet l'encadre : ce qui
// passe derrière lui, puis lui, puis le reste, coupés au bord de la boîte. Le
// même tracé pour le look de l'album et le mannequin d'un set.
void DrawArmoryDoll(ImDrawList* into, const SkinImage& image, const DollOverlay& effect,
                    bool has_effect, ImVec2 top_left, ImVec2 size, ImU32 tint);

// LE MANNEQUIN dans sa boîte : l'image que `app` a composée et ses effets de
// chapeau — voir `DrawArmoryDoll` —, ou une silhouette d'attente. Note le set
// au relevé.
void DrawArmoryMannequin(ArmoryWindowState& state, const ArmorySetView& set, ImVec2 top_left,
                         ImVec2 size);

// Pose un texte à `at`, rogné à `width` avec des points de suite.
void DrawArmoryClippedText(ImDrawList* into, ImVec2 at, float width, ImU32 color,
                           std::string_view text);

}  // namespace ro::ui
