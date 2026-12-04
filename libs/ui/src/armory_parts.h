#pragma once

// Ce que les fichiers de l'armurerie partagent. Voir `ro/ui/armory_window.h`.

#include <cstdint>
#include <span>

#include <imgui.h>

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

// L'onglet Pièces, sous la barre d'onglets. `bottom_room` : ce que le pied de
// la fenêtre réserve sous lui.
void DrawArmoryPiecesTab(ArmoryWindowState& state, const ArmoryView& view, const SkinArt& art,
                         float bottom_room, ArmoryWindowAction& action);

// Refait l'ordre des lignes et les comptes des filtres, si l'un de ce qui les
// a produits a changé depuis la dernière fois.
void RefreshArmoryOrder(ArmoryWindowState& state, const ArmoryView& view);

// Une ligne de la table, haute de `row_height`.
void DrawArmoryPieceRow(const ArmoryPieceView& piece, ArmoryWindowState& state,
                        const ArmoryView& view, const SkinArt& art, float row_height,
                        ArmoryWindowAction& action);

// Le set de ce numéro, nul s'il n'est pas dans la vue.
[[nodiscard]] const ArmorySetView* FindArmorySet(std::span<const ArmorySetView> sets,
                                                 std::uint16_t set_no) noexcept;

// Une pastille d'état.
void DrawArmoryMark(ImDrawList* into, ImVec2 center, float radius, ArmoryMark mark);

}  // namespace ro::ui
