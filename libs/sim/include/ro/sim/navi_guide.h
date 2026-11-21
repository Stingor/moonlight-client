#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/formats/navi_tables.h"
#include "ro/sim/navi_route.h"
#include "ro/sim/packed_position.h"
#include "ro/sim/walk_field.h"
#include "ro/sim/walk_map.h"
#include "ro/sim/walk_path.h"

namespace ro::sim {

// LE GUIDAGE EN COURS : un itinéraire, et où en est le joueur.
//
// Ce que le client d'origine fait mal, et que ce module corrige :
//
//   · il calcule le chemin DANS la carte une fois, puis ne le refait que quand
//     le joueur s'en est tant écarté qu'aucune trace ne se voit plus. Ici le
//     champ part de la CIBLE : le chemin se relit depuis la case du joueur à
//     chaque pas, détours compris, sans rien recalculer ;
//   · il suit une suite de cartes figée. Ici, entrer sur une carte qui n'est pas
//     la suivante relance le calcul depuis là — le joueur a pris un autre
//     portail, l'itinéraire le suit ;
//   · il ne dit pas qu'on est ARRIVÉ. Ici l'arrivée se constate, et le guidage
//     s'arrête de lui-même ;
//   · il ne distingue pas « aucun chemin » de « déjà sur place ». Ici si.

enum class NaviGuideStatus : std::uint8_t {
  kIdle,
  // Une demande attend les données, la grille ou la position du joueur.
  kPending,
  kGuiding,
  kNoRoute,
  // La demande visait la carte où l'on se trouve déjà.
  kAlreadyHere,
  kArrived,
};

// Ce qu'on demande : une carte par son nom interne, éventuellement une case ou un
// PNJ dessus.
struct NaviGuideRequest {
  std::string map_name;
  NaviGoalKind kind = NaviGoalKind::kMap;
  std::int32_t cell_x = 0;
  std::int32_t cell_y = 0;
  std::uint32_t npc_id = 0;
  // UN MONSTRE de cette classe de sprite, sur `map_name` ; zéro : aucun. La
  // chasse mène à ses zones fixes s'il en a, puis au plus proche en vue
  // (`SeeQuarry`), et ne s'arrive qu'auprès de lui.
  std::uint32_t monster_class = 0;
  NaviRouteOptions options;
};

// CE QUE LE GUIDAGE SAIT DE LA CARTE VISÉE quand ce n'est pas celle du joueur.
// L'application le fournit : lire une grille demande l'archive.
//
// La marche jusqu'à une case ou un PNJ se mesure sur la GRILLE de la carte
// visée : une inondation depuis la destination donne d'un coup la marche depuis
// chaque arrivée de liaison. Sans grille lisible, la destination n'a pas
// d'itinéraire.
class NaviGoalTerrain {
 public:
  virtual ~NaviGoalTerrain() = default;
  // La grille de marche d'une carte, nulle si elle ne se lit pas. Le pointeur
  // vaut jusqu'à l'appel suivant.
  [[nodiscard]] virtual const WalkMap* GridOf(std::string_view map_name) = 0;
};

// Une étape : une liaison à franchir.
struct NaviGuideStep {
  std::uint32_t link_id = 0;
  formats::NaviMapIndex from_map = formats::kNoNaviMap;
  formats::NaviMapIndex to_map = formats::kNoNaviMap;
  std::int32_t exit_x = 0;
  std::int32_t exit_y = 0;
  std::uint16_t link_kind = 0;
  // Où la liaison dépose le joueur, sur `to_map`.
  std::int32_t arrival_x = 0;
  std::int32_t arrival_y = 0;
  // L'objet à employer, pour une étape `navi_link_kind::kScroll` — qui n'a ni
  // liaison (`link_id` nul) ni sortie où marcher : elle se franchit sur place.
  std::uint32_t scroll_item_id = 0;
};

// OÙ EN EST LA CHASSE D'UN MONSTRE.
enum class NaviHuntPhase : std::uint8_t {
  // Aucune chasse en cours.
  kNone,
  // En route vers la carte du monstre.
  kTravelling,
  // Sur sa carte, aucun en vue : cap sur ses zones fixes.
  kToAreas,
  // Sur sa carte, aucun en vue et aucune zone : il se trouve en la parcourant.
  kSearching,
  // Un monstre de la classe est en vue, et le guidage le vise.
  kInSight,
};

// L'objet est-il dans le sac ? C'est ce qui décide des parchemins permis.
using NaviBagHolds = std::function<bool(std::uint32_t item_id)>;

// À moins de cette marche de la destination, on y est.
inline constexpr std::uint32_t kNaviArrivalCost = 3 * kMoveCost;
// Rayon de recherche d'une case praticable autour d'une cible posée sur un
// décor.
inline constexpr std::int32_t kNaviTargetRing = 4;
// D'une image à l'autre, la marche avance d'une case ; au-delà de cet écart, le
// joueur a été DÉPLACÉ (portail, téléportation), pas marché.
inline constexpr std::int32_t kNaviJumpCells = 2;

class NaviGuide {
 public:
  void SetData(std::shared_ptr<const formats::NaviData> data);
  // Nul : une case ou un PNJ d'une autre carte que celle du joueur n'a pas
  // d'itinéraire.
  void SetGoalTerrain(NaviGoalTerrain* terrain) noexcept { goal_terrain_ = terrain; }
  // Vide : aucun parchemin. Consulté à chaque calcul d'itinéraire, pas à la
  // demande : le sac change pendant qu'on attend les tables.
  void SetBag(NaviBagHolds holds) { bag_holds_ = std::move(holds); }
  // LE MONSTRE CHASSÉ le plus proche que le joueur voit, à chaque image avant
  // `Update` ; rien quand aucun n'est en vue. Sans effet hors d'une chasse.
  void SeeQuarry(std::optional<CellPosition> nearest) noexcept { quarry_ = nearest; }
  [[nodiscard]] NaviHuntPhase hunt_phase() const noexcept;
  [[nodiscard]] const formats::NaviData* data() const noexcept { return data_.get(); }

  void Request(NaviGuideRequest request);
  void Stop();

  // À appeler à chaque image : la carte courante, sa grille (nulle tant qu'elle
  // n'est pas chargée) et la case du joueur.
  void Update(std::string_view map_name, const WalkMap* walk, CellPosition player);

  [[nodiscard]] NaviGuideStatus status() const noexcept { return status_; }
  [[nodiscard]] bool active() const noexcept {
    return status_ == NaviGuideStatus::kGuiding || status_ == NaviGuideStatus::kPending;
  }
  [[nodiscard]] const std::vector<NaviGuideStep>& steps() const noexcept { return steps_; }
  // L'étape à franchir depuis la carte courante ; `steps().size()` sur la carte
  // d'arrivée.
  [[nodiscard]] std::size_t current_step() const noexcept { return current_step_; }
  [[nodiscard]] const NaviGuideRequest& request() const noexcept { return request_; }
  [[nodiscard]] formats::NaviMapIndex goal_map() const noexcept { return goal_map_; }
  [[nodiscard]] std::uint32_t estimated_cost() const noexcept { return estimated_cost_; }

  // Sur la carte courante : la cible locale (la sortie à prendre, ou la
  // destination), et le chemin du joueur jusqu'à elle réduit à ses coins.
  [[nodiscard]] std::optional<CellPosition> local_target() const noexcept { return local_target_; }
  [[nodiscard]] const std::vector<CellPosition>& path_corners() const noexcept {
    return path_corners_;
  }
  // Le chemin complet, case par case, pour la trace au sol.
  [[nodiscard]] const std::vector<CellPosition>& path_cells() const noexcept { return path_cells_; }

 private:
  void Plan(formats::NaviMapIndex here, const WalkMap* walk, CellPosition player);
  void AimLocally(formats::NaviMapIndex here, const WalkMap* walk);
  void Trace(CellPosition player);
  // Le joueur a sauté sur la même carte : vrai si l'itinéraire a été repris
  // depuis là, auquel cas il n'y a plus rien à faire pour cette image.
  bool FollowJump(formats::NaviMapIndex here, const WalkMap* walk, CellPosition player);
  // Les centres des zones fixes du monstre chassé sur une carte, la plus
  // peuplée d'abord ; vide hors d'une chasse ou sans zone.
  [[nodiscard]] std::vector<CellPosition> MonsterAreas(formats::NaviMapIndex map) const;
  [[nodiscard]] bool QuarryMoved() const noexcept;

  std::shared_ptr<const formats::NaviData> data_;
  NaviGoalTerrain* goal_terrain_ = nullptr;
  NaviBagHolds bag_holds_;
  NaviGuideRequest request_;
  NaviGuideStatus status_ = NaviGuideStatus::kIdle;
  formats::NaviMapIndex goal_map_ = formats::kNoNaviMap;
  std::vector<NaviGuideStep> steps_;
  std::size_t current_step_ = 0;
  std::uint32_t estimated_cost_ = 0;

  // La carte sur laquelle `field_` a été calculé, et la grille qui l'a servi.
  formats::NaviMapIndex field_map_ = formats::kNoNaviMap;
  const WalkMap* field_walk_ = nullptr;
  WalkField field_;
  std::optional<CellPosition> local_target_;
  // Le monstre vu, et celui que `field_` vise — rien quand il vise les zones.
  std::optional<CellPosition> quarry_;
  std::optional<CellPosition> aimed_quarry_;
  std::optional<CellPosition> traced_from_;
  // La case du joueur à l'image précédente, sur `field_map_`.
  std::optional<CellPosition> last_player_;
  std::vector<CellPosition> path_cells_;
  std::vector<CellPosition> path_corners_;
};

}  // namespace ro::sim
