#pragma once

#include <cstdint>

#include "ro/ui/anchor_side.h"

namespace ro::ui {

// ── CE QUE LE JOUEUR A RÉGLÉ DE LA MINIMAP ──────────────────────────────────
//
// Des scalaires nus, pour que l'appelant les écrive sans rien savoir de la
// fenêtre. ⚠ AUCUN TYPE D'IMGUI DANS CET EN-TÊTE : le profil de disposition le
// porte, et `app` lit ce profil sans inclure ImGui.

// Bornes et pas du zoom, ceux des boutons + et − du radar du jeu : le joueur
// retrouve l'amplitude qu'il connaît.
inline constexpr float kMinimapZoomLeast = 1.0F;
inline constexpr float kMinimapZoomMost = 4.0F;
inline constexpr float kMinimapZoomStep = 4.0F / 3.0F;

// L'écart d'une minimap que le joueur n'a jamais glissée, sur les deux axes,
// ancrée au départ.
inline constexpr float kMinimapUnplaced = -1.0F;

// La teinte qui laisse l'art de la flèche tel quel : blanc opaque, ses quatre
// canaux à 255 — la même valeur dans tout ordre d'octets.
inline constexpr std::uint32_t kMinimapArrowUntinted = 0xFFFF'FFFFU;

struct MinimapSettings {
  // La place de la fenêtre. Elle n'a pas de réglage numérique : on la glisse,
  // et le glissement se retient ici.
  //
  // 🔴 ANCRÉE AU BORD LE PLUS PROCHE, par la règle de `WindowPlace` : le bord
  // de l'écran sur chaque axe, puis l'écart de la fenêtre à ce bord, en pixels.
  // Posée contre le bord droit ou le bas, elle y reste quand sa taille change —
  // le nom de la carte qui se replie sur une ligne de plus — et quand l'écran
  // change.
  //
  // ⚠ `kMinimapUnplaced` TANT QUE LE JOUEUR NE L'A PAS GLISSÉE : elle se tient alors
  // au coin haut-droit, calculé à chaque image contre l'écran du moment — le coin
  // haut-gauche est celui des icônes de menu. Une place qui ne tient plus dans
  // l'écran s'y montre ramenée, sans être réécrite.
  AnchorSide across = AnchorSide::kStart;
  AnchorSide down = AnchorSide::kStart;
  float offset_x_px = kMinimapUnplaced;
  float offset_y_px = kMinimapUnplaced;
  // Le côté de la ZONE DE CARTE, en pixels — pas la taille de la fenêtre.
  // Réglé à la poignée, jamais par un curseur. Un écran trop petit le montre
  // rabattu, sans le réécrire.
  int side_px = 220;
  // La souris traverse la fenêtre ; elle cesse alors aussi d'être déplaçable et
  // redimensionnable — trois faces du même choix.
  bool click_through = false;
  // La molette zoome-t-elle ? Faux : la carte entière, immobile, quel que
  // soit `zoom` — qui reste retenu pour le jour où la case se recoche.
  bool wheel_zoom = false;
  // 1 = la carte entière ; au-delà on ne voit que 1/zoom, centré sur le joueur.
  float zoom = kMinimapZoomLeast;
  int backdrop_percent = 70;
  int map_percent = 100;
  // Filtrage LINÉAIRE de l'image de carte, qui est très agrandie.
  bool smooth = true;
  // LA CARTE RENDUE VUE DU ZÉNITH plutôt que le bitmap de l'installation : voir
  // `ro/render/map_preview.h`. Le bitmap revient quand l'aperçu manque.
  bool rendered_map = true;
  // La demi-étendue de la flèche du joueur, en pixels, et sa teinte, une
  // couleur d'ImGui — blanc laisse l'art tel quel.
  int arrow_half_px = 9;
  std::uint32_t arrow_tint = kMinimapArrowUntinted;
  bool show_coords = true;
  // Le nom LISIBLE du lieu, replié sur la largeur de la carte.
  bool show_map_name = true;
  // L'HEURE QU'IL FAIT SUR LE SERVEUR, « HH:MM », sous la carte. Éteinte par
  // défaut : le client d'origine n'en montre pas.
  bool show_server_clock = false;
  bool show_party = true;
  bool show_guild = true;
  bool show_quests = true;
  bool show_town = true;
  // Les sorties de la carte, à part des PNJ : on ne cherche pas l'une comme
  // on cherche l'autre.
  bool show_portals = true;
  bool show_viewpoints = true;
  bool show_boss = true;
  bool show_route = true;

  [[nodiscard]] friend bool operator==(const MinimapSettings&, const MinimapSettings&) = default;
};

// Le joueur n'a jamais glissé la minimap. Voir `MinimapSettings::across`.
[[nodiscard]] constexpr bool MinimapUnplaced(const MinimapSettings& settings) {
  return settings.across == AnchorSide::kStart && settings.down == AnchorSide::kStart &&
         settings.offset_x_px == kMinimapUnplaced && settings.offset_y_px == kMinimapUnplaced;
}

// LA PRÉSENTATION DE LA MINIMAP, telle qu'un profil de disposition la range :
// ses réglages, et si elle est affichée — un raccourci la masque et la rend.
//
// ⚠ PAS SES DONNÉES : les marqueurs du joueur sont ceux de la carte, communs à
// tous les profils.
struct MinimapLayout {
  MinimapSettings settings;
  bool shown = true;

  [[nodiscard]] friend bool operator==(const MinimapLayout&, const MinimapLayout&) = default;
};

}  // namespace ro::ui
