#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include <imgui.h>

#include "ro/ui/skin_art.h"

namespace ro::ui {

// L'ENCART D'ACCUEIL : le message de bienvenue du serveur et les nouveautés du
// client, en haut de l'écran, hors de la conversation.
//
// ⚠ IL NE S'IMPOSE PAS. Ouvert de lui-même à l'entrée en jeu, il s'efface en
// fondu après un temps de lecture ; la souris posée dessus retient le fondu.
// Rouvert à la demande, il reste jusqu'à ce qu'on le ferme.
//
// `app` décide de ce qu'il montre et retient ce qui a été vu : `ui` ne connaît
// ni le fichier des nouveautés ni la mémoire du joueur.

inline constexpr const char* kMotdWindowId = "##motd";

// Le temps de lecture avant le fondu, puis la durée du fondu.
inline constexpr std::uint32_t kMotdHoldMs = 20000;
inline constexpr std::uint32_t kMotdFadeMs = 1500;

// UNE LIGNE DE L'ACCUEIL. Une couleur nulle laisse celle du texte.
struct MotdLineView {
  std::string_view text;
  ImU32 color = 0;
};

// UNE NOUVEAUTÉ, déjà dans la langue du joueur.
struct MotdNewsView {
  std::string_view title;
  std::string_view text;
  // « AAAA-MM-JJ », telle que le fichier l'écrit.
  std::string_view date;
  // Inutilisable : pas d'icône.
  SkinImage icon;
  // Vide : pas de bouton.
  std::string_view button;
  // Pas encore vue par le joueur : elle porte la marque « Nouveau ».
  bool fresh = false;
};

struct MotdView {
  // Vide : l'accueil n'est pas montré, ni sa case.
  std::span<const MotdLineView> welcome;
  // L'accueil est-il masqué tant qu'il ne change pas ?
  bool welcome_hidden = false;
  std::span<const MotdNewsView> news;
};

struct MotdWindowState {
  bool open = false;
  // Ouvert de lui-même : il s'efface. Rouvert à la demande : il reste.
  bool fades = false;
  // L'instant où le temps de lecture a commencé. ⚠ POSÉ AU PREMIER DESSIN, et
  // reposé tant que la souris est dessus : l'écran de chargement ne mange pas
  // la lecture.
  std::optional<std::uint32_t> reading_since_ms;
};

struct MotdWindowAction {
  // La case de l'accueil vient de changer : sa nouvelle valeur.
  std::optional<bool> welcome_hidden;
  // Le rang, dans `MotdView::news`, de la nouveauté dont le bouton a été cliqué.
  std::optional<std::size_t> button_of;
};

// L'opacité de l'encart à `now_ms` : pleine pendant la lecture, puis
// décroissante jusqu'à zéro au bout du fondu. Pleine quand il ne s'efface pas.
[[nodiscard]] float MotdOpacity(const MotdWindowState& state, std::uint32_t now_ms);

// Dessine l'encart s'il est ouvert. Le fondu achevé, ou la croix cliquée,
// baisse `state.open`.
[[nodiscard]] MotdWindowAction DrawMotdWindow(MotdWindowState& state, const MotdView& view,
                                              const SkinArt& skin, std::uint32_t now_ms);

}  // namespace ro::ui
