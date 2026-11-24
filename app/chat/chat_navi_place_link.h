#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "ro/ui/chat_link.h"
#include "ro/ui/rich_text.h"
#include "ro/vfs/map_display_names.h"

#include "chat/chat_navi_search_link.h"

namespace moonclient {

// ── LE LIEU DES TEXTES DU JEU : `<NAVI>texte<INFO>carte,x,y,…</INFO></NAVI>` ──
//
// La balise des descriptions, des quêtes et des PNJ, que les joueurs recopient
// dans la conversation. Sa charge est celle de `ro::ui::ReadRichPlace` : une
// case, une carte, le PNJ posé sur la case, une apparition de monstres, ou une
// recherche ; et le sixième champ dit si le guidage ouvre la navigation.
//
// ⚠ LE TEXTE EST CELUI DE L'AUTEUR, et le seul nom que la balise porte : celui
// du PNJ ou du monstre visé, d'ordinaire.
//
// ⚠ `<NAVIL>` N'EST PAS CETTE BALISE : l'ouvrante se compare chevron compris.

inline constexpr std::string_view kNaviPlaceLinkOpen = "<NAVI>";
inline constexpr std::string_view kNaviPlaceLinkClose = "</NAVI>";
inline constexpr std::string_view kNaviPlacePayloadOpen = "<INFO>";
inline constexpr std::string_view kNaviPlacePayloadClose = "</INFO>";

struct NaviPlaceLink {
  // Le texte de l'auteur, entre l'ouvrante et la charge.
  std::string text;
  ro::ui::RichPlace place;
  // LA BALISE TELLE QU'ELLE A VOYAGÉ, de l'ouvrante à la fermante : relayée ou
  // copiée, elle redit exactement ce qu'on a reçu.
  std::string wire;
};

// Où commence la prochaine balise à partir de `from`, ou `npos`.
[[nodiscard]] std::size_t FindNaviPlaceLink(std::string_view text, std::size_t from);

// Relit une balise qui COMMENCE à `text[0]`. Faux si ce n'en est pas une, ou
// que sa charge ne se lit pas : `after` reçoit alors la longueur de l'ouvrante,
// qui reste du texte.
//
// ⚠ `after` REÇOIT CE QUI SUIT LA FERMANTE quand la lecture réussit.
[[nodiscard]] bool ParseNaviPlaceLink(std::string_view text, NaviPlaceLink* out,
                                      std::size_t* after);

// LE NOM QUE LE LIEN DONNE : le texte de l'auteur, ou le nom interne de la
// carte quand il est vide.
[[nodiscard]] std::string NaviPlaceName(const NaviPlaceLink& link);

// LE LIBELLÉ CLIQUABLE, dans la langue du lecteur :
// - un PNJ, « [PNJ: Defaria (Camp d'expédition)] », comme une recherche ;
// - un monstre, « [Monstre: Poring (Prontera)] » ;
// - une carte, « [Carte: Prontera] » ;
// - une case, « [Defaria (Prontera 150,180)] », ou celui d'un lieu partagé sans
//   texte ;
// - une recherche, le terme entre crochets.
[[nodiscard]] std::string NaviPlaceLinkLabel(const NaviPlaceLink& link,
                                             const ro::vfs::MapDisplayNames* names);

// LA RECHERCHE QU'UN LIEN-RECHERCHE POSE, telle qu'un `<NAVS>` la poserait :
// son terme, sans contexte, dans la famille que la charge montre — un PNJ pour
// « tout », ce qu'une description cherche d'ordinaire.
[[nodiscard]] NaviSearchLink NaviPlaceSearchOf(const NaviPlaceLink& link);

// Ce que le menu du lien sait d'avance : voir `ro::ui::NaviSearchMenuFacts`.
[[nodiscard]] ro::ui::NaviSearchMenuFacts NaviPlaceFactsOf(const NaviPlaceLink& link);

}  // namespace moonclient
