#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "ro/formats/navi_tables.h"

namespace ro::sim {

// L'ITINÉRAIRE D'UNE CARTE À UNE AUTRE, sur le graphe que le serveur a généré.
//
// Les nœuds sont les LIAISONS — un portail, un PNJ qui transporte — et non les
// cartes : on entre dans une liaison en un point précis d'une carte, on en sort
// en un point précis d'une autre, et la table de distances du serveur dit ce que
// coûte la marche de cette sortie à chacune des liaisons suivantes. Une carte n'a
// pas de « coût » à elle ; ce qu'on paie, c'est la traversée entre deux points.
//
// Ce que le planificateur ajoute à ces tables :
//
//   · le DÉPART est mesuré, pas estimé — l'appelant fournit la vraie marche du
//     joueur jusqu'à chaque sortie de sa carte, calculée sur sa grille ;
//   · l'ARRIVÉE aussi : l'appelant fournit la marche de la sortie de chaque
//     liaison jusqu'à la destination, mesurée sur la grille de la carte visée.
//     Sans elle, une case ou un PNJ d'une autre carte n'a pas d'itinéraire ;
//   · chaque passage coûte en plus un forfait — l'écran de chargement d'un
//     portail, le dialogue d'un PNJ — pour que, à marche égale, l'itinéraire qui
//     change moins souvent de carte l'emporte.

// Ce que l'itinéraire s'autorise.
struct NaviRouteOptions {
  // Les services de transport : sur Moonlight, le Warp Agent, gratuit et présent
  // partout — le seul moyen d'atteindre les lieux qu'aucun portail ne relie.
  bool allow_transport_services = true;
  bool allow_airport = true;
  // Les parchemins de la table : seuls ceux dont l'objet est listé ci-dessous —
  // ceux du sac, que le guidage relève à chaque calcul.
  bool allow_scrolls = true;
  std::vector<std::uint32_t> scroll_items_in_bag;
};

// Le forfait d'un parchemin, en unités de pas : un objet CONSOMMÉ ne se dépense
// que pour épargner une vraie marche, une centaine de cases.
inline constexpr std::uint32_t kScrollHopCost = 1000;

// Le forfait d'un passage, en unités de pas (dix par case droite).
//
// Un portail vaut l'écran de chargement qu'il déclenche, soit à peu près deux
// secondes de marche ; un PNJ ajoute son dialogue.
inline constexpr std::uint32_t kPortalHopCost = 150;
inline constexpr std::uint32_t kDialogHopCost = 300;
// UN SERVICE — Kafra, Warp Agent, transport — se paie comme un parchemin : son
// menu peut cacher une destination au fond de quatre sous-menus, et un joueur
// marche jusqu'au portail de la ville plutôt que de les parcourir. Le service
// ne sert donc qu'à épargner une vraie marche.
inline constexpr std::uint32_t kServiceHopCost = 1000;

enum class NaviGoalKind : std::uint8_t {
  // La carte elle-même : y entrer suffit.
  kMap,
  // Une case précise de la carte.
  kCell,
  // Un PNJ de la table : sa carte et sa case sont les siennes.
  kNpc,
};

struct NaviGoal {
  NaviGoalKind kind = NaviGoalKind::kMap;
  formats::NaviMapIndex map = formats::kNoNaviMap;
  std::int32_t cell_x = 0;
  std::int32_t cell_y = 0;
  // Pour `kNpc` seulement.
  std::uint32_t npc_id = 0;
};

// Le joueur : sa carte et sa case.
struct NaviStart {
  formats::NaviMapIndex map = formats::kNoNaviMap;
  std::int32_t cell_x = 0;
  std::int32_t cell_y = 0;
};

// Ce que coûte, en unités de pas, la marche du joueur jusqu'à une case de SA
// carte. Rien si la case est injoignable. Sans elle, le départ est estimé à vol
// d'oiseau.
using NaviStartCost = std::function<std::optional<std::uint32_t>(std::int32_t, std::int32_t)>;

// Ce que coûte, en unités de pas, la marche depuis la SORTIE d'une liaison, sur
// la carte visée, jusqu'à la destination. Rien : cette liaison ne mène pas à la
// destination, elle n'est pas un dernier passage. Sans elle, aucune liaison ne
// l'est : seule la marche directe, sur la carte du joueur, atteint une case ou
// un PNJ. N'est consultée que pour une case ou un PNJ.
using NaviGoalCost = std::function<std::optional<std::uint32_t>(const formats::NaviLink&)>;

// Ce que coûte, en unités de pas, la marche depuis l'ARRIVÉE d'un parchemin
// jusqu'à l'entrée d'une liaison de la carte d'arrivée. Rien : injoignable.
// Sans elle, la marche est estimée à vol d'oiseau.
using NaviScrollCost = std::function<std::optional<std::uint32_t>(const formats::NaviScroll&,
                                                                  const formats::NaviLink&)>;

struct NaviRoute {
  // L'objet à employer d'abord, là où l'on se tient ; zéro : aucun. Un
  // parchemin ne sert qu'au départ — employé plus loin, il aurait servi plus tôt.
  std::uint32_t scroll_item_id = 0;
  // Les liaisons à franchir, dans l'ordre, après le parchemin s'il y en a un.
  // Vide quand la destination est sur la carte du joueur — ou à l'arrivée du
  // parchemin : il n'y a alors qu'à marcher.
  std::vector<std::uint32_t> link_ids;
  // Le coût total estimé, en unités de pas, forfaits compris.
  std::uint32_t total_cost = 0;
};

// Rend rien quand aucun itinéraire autorisé ne relie le départ à la destination.
[[nodiscard]] std::optional<NaviRoute> PlanNaviRoute(const formats::NaviData& data,
                                                     const NaviStart& start, const NaviGoal& goal,
                                                     const NaviRouteOptions& options,
                                                     const NaviStartCost& start_cost = {},
                                                     const NaviGoalCost& goal_cost = {},
                                                     const NaviScrollCost& scroll_cost = {});

// Le parchemin de la table qu'un objet porte ; nul s'il n'en porte aucun.
[[nodiscard]] const formats::NaviScroll* FindNaviScroll(const formats::NaviData& data,
                                                        std::uint32_t item_id) noexcept;

// La liaison est-elle permise par ces options ?
[[nodiscard]] bool NaviLinkAllowed(const formats::NaviLink& link,
                                   const NaviRouteOptions& options) noexcept;

// Le forfait d'une liaison selon sa nature.
[[nodiscard]] std::uint32_t NaviHopCost(const formats::NaviLink& link) noexcept;

}  // namespace ro::sim
