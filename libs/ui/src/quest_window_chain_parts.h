#pragma once

// CE QUE LE PLAN D'UN PARCOURS (`quest_window_chain.cpp`) ET LA FICHE D'UNE
// ÉTAPE (`quest_window_step.cpp`) SE PARTAGENT. Voir `quest_window_parts.h`.

#include <cstdint>

#include <imgui.h>

#include "ro/ui/quest_window.h"
#include "ro/ui/skin_art.h"

#include "quest_window_parts.h"

namespace ro::ui::quest_window {

// LA GOUTTIÈRE D'UNE LIGNE, en pixels d'art : le rail et ses stations y
// tiennent ; le titre d'une étape et sa fiche dépliée commencent après.
inline constexpr float kGutter = 38.0F;
// La petite station de la légende et d'une liste d'étapes nommées : son rayon,
// et son écart au texte.
inline constexpr float kLegendDotRadius = 4.5F;
inline constexpr float kLegendDotGap = 4.0F;
// La carte « à faire maintenant », la légende, et une étape sans ligne.
inline constexpr ImU32 kSuggestInk = IM_COL32(0x2F, 0x5F, 0xB8, 0xFF);

// La couleur opaque d'un 0xRRGGBB.
[[nodiscard]] ImU32 RgbColor(std::uint32_t rgb);

// LA STATION, à la couleur de sa ligne : pleine et cochée, achevée ; un anneau
// qui bat autour d'un cœur plein, en cours ; un anneau, disponible ; un anneau
// gris, pas encore.
void PaintStation(ImDrawList* into, ImVec2 center, float radius, QuestStepLook look, ImU32 color);

// LES PNJ DE L'ÉTAPE : le premier, puis les autres qui la font aussi avancer ;
// ou le fait qu'aucun n'est nommé à ce point.
void DrawStepNpcs(const QuestChainStepView& step, bool staff_tools, const SkinArt& skin,
                  QuestWindowAction& action);
// OÙ L'ON EN EST dans une étape en cours : son rang, puis la quête elle-même.
void DrawStepProgress(const QuestChainStepView& step);
// LA FICHE D'UNE ÉTAPE DÉPLIÉE, sous sa station : ce qu'on y fait, ce qu'elle
// demande, où l'on en est, ses PNJ et ses boutons. `color` est celle de sa
// ligne.
void DrawStepCard(QuestWindowState& state, std::uint32_t entry_id, const QuestChainView& chain,
                  const QuestChainStepView& step, ImU32 color, bool staff_tools,
                  const SkinArt& skin, QuestWindowAction& action, PaneRequests& requests);

}  // namespace ro::ui::quest_window
