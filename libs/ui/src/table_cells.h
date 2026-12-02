#pragma once

// Les cellules de table qui ne mentent pas sur ce qu'elles coupent : une
// largeur qui tient le plus long libellé TRADUIT, et le texte entier en bulle
// quand la colonne, réglée plus étroite, le coupe. Interne à `ui`.

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ro/ui/map_link_menu.h"

namespace ro::ui {

// La largeur du plus large de ces textes, en pixels d'écran : la largeur
// initiale d'une colonne qui doit les tenir tous. ⚠ TRADUITS PAR L'APPELANT :
// « Récompense MVP » n'a pas la même longueur dans chaque langue.
[[nodiscard]] float WidestText(std::initializer_list<std::string_view> texts);

// La largeur d'un en-tête de colonne TRIABLE : son libellé et la flèche du tri
// qui s'y ajoute.
[[nodiscard]] float SortedHeaderWidth(std::string_view label);

// LA PLUS GRANDE PILE QUE LE SERVEUR ADMET, écrite : une colonne de quantité
// la tient entière, quelle que soit la police.
inline constexpr const char* kWidestStackAmount = "99999";
// LA PLUS GRANDE PILE DU COFFRE DE COMPTE (`MAX_STORAGE_AMOUNT` du serveur),
// écrite : plus large que celle du sac.
inline constexpr const char* kWidestStorageStackAmount = "9999999";

// La largeur d'une colonne de quantité : son en-tête traduit ou la plus grande
// pile.
[[nodiscard]] float AmountColumnWidth(std::string_view header);
// La même, pour une colonne TRIABLE : l'en-tête y porte aussi sa flèche.
[[nodiscard]] float SortedAmountColumnWidth(std::string_view header);
// La même, pour une pile plus large que celle du sac (`widest`, écrite).
[[nodiscard]] float SortedAmountColumnWidth(std::string_view header, std::string_view widest);

// UN TEXTE QUE SA COLONNE COUPE : plus large que la place qui reste dans la
// cellule. À juger AVANT de l'écrire.
[[nodiscard]] bool OverflowsCell(std::string_view text);

// L'entier d'un texte coupé, en bulle. ⚠ Ne teste pas le survol.
void TooltipWhole(std::string_view text);

// Le texte d'une cellule, dans cette couleur — nulle : celle du texte ; coupé,
// il se lit entier au survol.
void CellText(std::string_view text, ImU32 color = 0);

// UN NOM DE CARTE, avec les gestes de tout lien de lieu : l'appelant guide au
// relâchement, pose son lien sous Maj, ouvre le menu de lieu au clic droit, et
// demande l'infobulle au survol.
struct MapLinkGesture {
  bool hovered = false;
  bool released = false;
  bool menu = false;
};
[[nodiscard]] MapLinkGesture MapLinkCell(std::string_view label);

// LA MÊME CELLULE, ses gestes rendus dans `asked` et son clic droit armant
// `menu`. `map_name` est le nom interne, `label` le nom qu'on lit.
void MapLinkCell(const std::string& map_name, const std::string& label, MapLinkMenu& menu,
                 MapLinkAsk& asked);

// Le menu d'un lieu de `menu`, quand une cellule l'a armé : celui de tout lien
// de lieu, `@warp` compris pour le staff (`staff_warp`). À dessiner HORS de la
// table, une fois par image.
void DrawMapLinkMenu(const char* popup_id, MapLinkMenu& menu, bool staff_warp, MapLinkAsk& asked);

// Le taux d'un map drop, en millièmes de pour cent : trois décimales, sans
// quoi les plus rares s'écriraient 0,01 % ou 0,00 %.
[[nodiscard]] std::string MapDropRateText(std::uint32_t rate_thousandths);
// Le plus large de ces taux.
inline constexpr const char* kWidestMapDropRate = "100.000%";

}  // namespace ro::ui
