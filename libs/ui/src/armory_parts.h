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
enum class ArmoryColumn : int { kPiece, kSets, kPlace, kGesture };
inline constexpr int kArmoryColumnCount = static_cast<int>(ArmoryColumn::kGesture) + 1;

[[nodiscard]] constexpr int ArmoryColumnRank(ArmoryColumn column) noexcept {
  return static_cast<int>(column);
}

// L'icône d'une ligne, en pixels d'art.
inline constexpr float kArmoryRowIconPixels = 24.0F;
// Le rayon d'une pastille d'état, en pixels d'art.
inline constexpr float kArmoryMarkRadiusPixels = 4.0F;
// Le séparateur des listes courtes : cards, comptes d'un résumé.
inline constexpr std::string_view kArmoryListSeparator = " · ";
// Le liseré d'une cible qu'on peut viser avec la pièce traînée.
inline constexpr ImU32 kArmoryDropLitColor = IM_COL32(74, 136, 220, 255);
inline constexpr float kArmoryDropLitThickness = 2.0F;

// L'onglet Pièces, sous la barre d'onglets. `bottom_room` : ce que le pied de
// la fenêtre réserve sous lui.
void DrawArmoryPiecesTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         float bottom_room, ArmoryWindowAction& action);

// L'onglet Sets : la grille, ou la fiche du set ouvert.
void DrawArmorySetsTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                       float bottom_room, ArmoryWindowAction& action);

// La fiche du set ouvert, sous la barre d'onglets.
void DrawArmorySetSheet(ArmoryWindowState& state, const ArmoryView& view, const ArmorySetView& set,
                        const SkinArt& art, float bottom_room, ArmoryWindowAction& action);

// Refait l'ordre des lignes et les comptes des filtres, si l'un de ce qui les
// a produits a changé depuis la dernière fois.
void RefreshArmoryOrder(ArmoryWindowState& state, const ArmoryView& view);

// Refait l'ordre des cartes de set, si la révision ou la recherche a changé.
void RefreshArmorySetOrder(ArmoryWindowState& state, const ArmoryView& view);

// Une ligne de la table, haute de `row_height`.
void DrawArmoryPieceRow(const ArmoryPieceView& piece, ArmoryWindowState& state,
                        const ArmoryView& view, const SkinArt& art, float row_height,
                        ArmoryWindowAction& action);

// L'infobulle d'une pièce : tout ce que sa ligne abrège.
void DrawArmoryPieceTooltip(const ArmoryPieceView& piece, const ArmoryView& view);

// Le set de ce numéro, nul s'il n'est pas dans la vue.
[[nodiscard]] const ArmorySetView* FindArmorySet(std::span<const ArmorySetView> sets,
                                                 std::uint16_t set_no) noexcept;

// Une pastille d'état.
void DrawArmoryMark(ImDrawList* into, ImVec2 center, float radius, ArmoryMark mark);

// LE MANNEQUIN dans sa boîte : l'image que `app` a composée, ses pieds au bas
// de la boîte, ou une silhouette d'attente. Note le set au relevé.
void DrawArmoryMannequin(ArmoryWindowState& state, const ArmorySetView& set, ImVec2 top_left,
                         ImVec2 size);

// Pose un texte à `at`, rogné à `width` avec des points de suite.
void DrawArmoryClippedText(ImDrawList* into, ImVec2 at, float width, ImU32 color,
                           std::string_view text);

}  // namespace ro::ui
