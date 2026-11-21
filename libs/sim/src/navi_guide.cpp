#include "ro/sim/navi_guide.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ro::sim {

namespace {

[[nodiscard]] bool SameCell(const CellPosition& left, const CellPosition& right) noexcept {
  return left.x == right.x && left.y == right.y;
}

[[nodiscard]] CellPosition Cell(std::int32_t x, std::int32_t y) noexcept {
  return {static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y), 0};
}

// L'écart en cases, diagonales comprises, entre deux positions.
[[nodiscard]] std::int32_t CellsApart(const CellPosition& from, std::int32_t x,
                                      std::int32_t y) noexcept {
  return std::max(std::abs(static_cast<std::int32_t>(from.x) - x),
                  std::abs(static_cast<std::int32_t>(from.y) - y));
}

// La case que la marche vise vraiment : la cible elle-même si elle se franchit,
// sinon la plus proche qui se franchit.
[[nodiscard]] std::optional<CellPosition> Reachable(const WalkMap& walk, std::int32_t x,
                                                    std::int32_t y) {
  if (walk.Passable(x, y)) return Cell(x, y);
  return NearestPassable(walk, x, y, kNaviTargetRing);
}

}  // namespace

void NaviGuide::SetData(std::shared_ptr<const formats::NaviData> data) { data_ = std::move(data); }

std::vector<CellPosition> NaviGuide::MonsterAreas(formats::NaviMapIndex map) const {
  std::vector<const formats::NaviSpawnArea*> found;
  if (request_.monster_class != 0) {
    for (const formats::NaviSpawnArea& area : data_->spawn_areas)
      if (area.map == map && area.sprite_class == request_.monster_class) found.push_back(&area);
  }
  // La plus peuplée d'abord : c'est elle que le planificateur vise.
  std::ranges::stable_sort(found, std::greater<>{}, &formats::NaviSpawnArea::amount);
  std::vector<CellPosition> cells;
  cells.reserve(found.size());
  for (const formats::NaviSpawnArea* area : found)
    cells.push_back(Cell(area->cell_x, area->cell_y));
  return cells;
}

NaviHuntPhase NaviGuide::hunt_phase() const noexcept {
  if (request_.monster_class == 0 || !active()) return NaviHuntPhase::kNone;
  // ⚠ SUR SA CARTE, C'EST LA CIBLE POSÉE QUI LE DIT : la chasse ne vise ses
  // zones ou le monstre qu'une fois les étapes franchies.
  if (status_ == NaviGuideStatus::kPending || current_step_ < steps_.size() ||
      field_map_ != goal_map_)
    return NaviHuntPhase::kTravelling;
  if (aimed_quarry_.has_value()) return NaviHuntPhase::kInSight;
  return local_target_.has_value() ? NaviHuntPhase::kToAreas : NaviHuntPhase::kSearching;
}

bool NaviGuide::QuarryMoved() const noexcept {
  if (quarry_.has_value() != aimed_quarry_.has_value()) return true;
  return quarry_.has_value() && CellsApart(*aimed_quarry_, quarry_->x, quarry_->y) > kNaviJumpCells;
}

void NaviGuide::Request(NaviGuideRequest request) {
  Stop();
  request_ = std::move(request);
  status_ = NaviGuideStatus::kPending;
}

void NaviGuide::Stop() {
  status_ = NaviGuideStatus::kIdle;
  goal_map_ = formats::kNoNaviMap;
  steps_.clear();
  current_step_ = 0;
  estimated_cost_ = 0;
  field_map_ = formats::kNoNaviMap;
  field_walk_ = nullptr;
  field_ = WalkField{};
  local_target_.reset();
  traced_from_.reset();
  last_player_.reset();
  path_cells_.clear();
  path_corners_.clear();
}

void NaviGuide::Update(std::string_view map_name, const WalkMap* walk, CellPosition player) {
  if (!data_ || !active()) return;
  const formats::NaviMapIndex here = data_->FindMap(map_name);
  if (status_ == NaviGuideStatus::kPending) {
    // La carte doit être connue du graphe ; tant qu'elle ne l'est pas — un écran
    // de chargement, une carte d'instance hors génération —, on attend.
    if (here != formats::kNoNaviMap) Plan(here, walk, player);
    return;
  }

  if (here == formats::kNoNaviMap) {
    // Une carte que le graphe ne connaît pas — une instance, un décor : rien à
    // tracer ici, mais l'itinéraire reprend dès qu'on en sort.
    path_cells_.clear();
    path_corners_.clear();
    local_target_.reset();
    last_player_.reset();
    field_map_ = here;
    return;
  }

  if (here != field_map_) {
    if (current_step_ < steps_.size() && steps_[current_step_].to_map == here) {
      ++current_step_;
      AimLocally(here, walk);
    } else if (current_step_ < steps_.size() && steps_[current_step_].from_map == here) {
      AimLocally(here, walk);
    } else if (here == goal_map_ && current_step_ >= steps_.size()) {
      AimLocally(here, walk);
    } else {
      // Le joueur n'est pas là où l'itinéraire l'attendait : on repart d'ici.
      Plan(here, walk, player);
      return;
    }
  } else if (walk != field_walk_) {
    // La grille arrive après le nom de la carte.
    AimLocally(here, walk);
  } else if (FollowJump(here, walk, player)) {
    return;
  }
  // La proie a paru, disparu, ou s'est assez éloignée de là où on la visait.
  if (request_.monster_class != 0 && current_step_ >= steps_.size() && QuarryMoved())
    AimLocally(here, walk);
  last_player_ = player;
  Trace(player);

  if (current_step_ < steps_.size()) return;
  if (request_.monster_class != 0) {
    // ARRIVÉ, C'EST ÊTRE AUPRÈS D'UN MONSTRE EN VUE : une zone fixe atteinte
    // ne dit pas qu'il y en a un.
    if (!aimed_quarry_) return;
    if (const auto left = field_.CostFrom(player.x, player.y); left && *left <= kNaviArrivalCost)
      status_ = NaviGuideStatus::kArrived;
    return;
  }
  if (request_.kind == NaviGoalKind::kMap) {
    status_ = NaviGuideStatus::kArrived;
    return;
  }
  if (const auto left = field_.CostFrom(player.x, player.y); left && *left <= kNaviArrivalCost)
    status_ = NaviGuideStatus::kArrived;
}

void NaviGuide::Plan(formats::NaviMapIndex here, const WalkMap* walk, CellPosition player) {
  NaviGoal goal;
  goal.kind = request_.kind;
  goal.cell_x = request_.cell_x;
  goal.cell_y = request_.cell_y;
  goal.npc_id = request_.npc_id;
  if (goal.kind == NaviGoalKind::kNpc) {
    const formats::NaviNpc* npc = data_->FindNpc(request_.npc_id);
    goal.map = npc != nullptr ? npc->map : formats::kNoNaviMap;
  } else {
    goal.map = data_->FindMap(request_.map_name);
  }
  goal_map_ = goal.map;
  if (goal.map == formats::kNoNaviMap) {
    status_ = NaviGuideStatus::kNoRoute;
    return;
  }
  // UN MONSTRE se cherche jusque sur sa carte : y être ne suffit pas. Ses zones
  // fixes, s'il en a, deviennent la destination — la plus peuplée pour le
  // planificateur, toutes pour la marche jusqu'à elles.
  const std::vector<CellPosition> areas = MonsterAreas(goal.map);
  const bool hunting = request_.monster_class != 0;
  if (hunting && !areas.empty()) {
    goal.kind = NaviGoalKind::kCell;
    goal.cell_x = areas.front().x;
    goal.cell_y = areas.front().y;
  }
  if (goal.kind == NaviGoalKind::kMap && goal.map == here && !hunting) {
    status_ = NaviGuideStatus::kAlreadyHere;
    return;
  }

  // Le départ se mesure sur la grille du joueur : une seule inondation depuis
  // sa case répond pour toutes les sorties de la carte.
  WalkField from_player;
  NaviStartCost start_cost;
  if (walk != nullptr) {
    const std::array<CellPosition, 1> origin{player};
    from_player = WalkField::Flood(*walk, origin);
    start_cost = [&](std::int32_t x, std::int32_t y) -> std::optional<std::uint32_t> {
      const auto target = Reachable(*walk, x, y);
      if (!target) return std::nullopt;
      return from_player.CostFrom(target->x, target->y);
    };
  }
  // LES PARCHEMINS DU SAC, et la marche depuis l'arrivée de chacun jusqu'aux
  // liaisons de sa carte, mesurée sur sa grille. ⚠ AVANT LA GRILLE DE LA
  // DESTINATION : chaque grille demandée remplace la précédente.
  NaviRouteOptions options = request_.options;
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> after_scroll;
  std::set<std::uint32_t> measured_scrolls;
  if (options.allow_scrolls && bag_holds_) {
    for (const formats::NaviScroll& scroll : data_->scrolls) {
      if (!bag_holds_(scroll.item_id)) continue;
      options.scroll_items_in_bag.push_back(scroll.item_id);
      const WalkMap* landing_walk = scroll.dest_map == here && walk != nullptr ? walk
                                    : goal_terrain_ != nullptr
                                        ? goal_terrain_->GridOf(data_->maps[scroll.dest_map].name)
                                        : nullptr;
      if (landing_walk == nullptr) continue;
      const auto landing = Reachable(*landing_walk, scroll.dest_cell_x, scroll.dest_cell_y);
      if (!landing) continue;
      measured_scrolls.insert(scroll.item_id);
      const std::array<CellPosition, 1> origin{*landing};
      const WalkField from_landing = WalkField::Flood(*landing_walk, origin);
      for (const std::uint32_t slot : data_->LinksLeaving(scroll.dest_map)) {
        const formats::NaviLink& link = data_->links[slot];
        const auto entry = Reachable(*landing_walk, link.cell_x, link.cell_y);
        if (!entry) continue;
        if (const auto walked = from_landing.CostFrom(entry->x, entry->y))
          after_scroll.emplace(std::pair{scroll.item_id, link.link_id}, *walked);
      }
    }
  }
  // Sans grille, la marche se lit à vol d'oiseau ; avec, une liaison absente du
  // relevé est injoignable.
  const NaviScrollCost scroll_cost =
      [&](const formats::NaviScroll& scroll,
          const formats::NaviLink& link) -> std::optional<std::uint32_t> {
    if (!measured_scrolls.contains(scroll.item_id)) {
      return OctileCost(scroll.dest_cell_x, scroll.dest_cell_y, link.cell_x, link.cell_y);
    }
    const auto found = after_scroll.find({scroll.item_id, link.link_id});
    if (found == after_scroll.end()) return std::nullopt;
    return found->second;
  };

  // L'arrivée se mesure sur la grille de la carte visée : une seule inondation
  // depuis la destination répond pour toutes les liaisons qui y entrent.
  WalkField toward_goal;
  NaviGoalCost goal_cost;
  if (goal.kind != NaviGoalKind::kMap) {
    if (goal.kind == NaviGoalKind::kNpc) {
      const formats::NaviNpc* npc = data_->FindNpc(request_.npc_id);
      goal.cell_x = npc->cell_x;
      goal.cell_y = npc->cell_y;
    }
    const std::string_view goal_name = data_->maps[goal.map].name;
    const WalkMap* goal_walk = goal.map == here && walk != nullptr ? walk
                               : goal_terrain_ != nullptr ? goal_terrain_->GridOf(goal_name)
                                                          : nullptr;
    // Un monstre à zones se rejoint par la plus proche d'entre elles.
    const std::vector<CellPosition> wanted =
        hunting && !areas.empty() ? areas : std::vector{Cell(goal.cell_x, goal.cell_y)};
    std::vector<CellPosition> sources;
    if (goal_walk != nullptr) {
      for (const CellPosition& cell : wanted)
        if (const auto target = Reachable(*goal_walk, cell.x, cell.y)) sources.push_back(*target);
    }
    if (!sources.empty()) {
      toward_goal = WalkField::Flood(*goal_walk, sources);
      goal_cost = [&toward_goal,
                   goal_walk](const formats::NaviLink& link) -> std::optional<std::uint32_t> {
        const auto exit = Reachable(*goal_walk, link.dest_cell_x, link.dest_cell_y);
        if (!exit) return std::nullopt;
        return toward_goal.CostFrom(exit->x, exit->y);
      };
    }
  }

  const NaviStart start{here, player.x, player.y};
  const auto route =
      PlanNaviRoute(*data_, start, goal, options, start_cost, goal_cost, scroll_cost);
  if (!route) {
    status_ = NaviGuideStatus::kNoRoute;
    return;
  }

  steps_.clear();
  // LE PARCHEMIN, D'ABORD ET SUR PLACE : sa « sortie » est la case du joueur.
  if (const formats::NaviScroll* scroll = FindNaviScroll(*data_, route->scroll_item_id)) {
    steps_.push_back({.from_map = here,
                      .to_map = scroll->dest_map,
                      .exit_x = player.x,
                      .exit_y = player.y,
                      .link_kind = formats::navi_link_kind::kScroll,
                      .arrival_x = scroll->dest_cell_x,
                      .arrival_y = scroll->dest_cell_y,
                      .scroll_item_id = scroll->item_id});
  }
  for (const std::uint32_t link_id : route->link_ids) {
    const formats::NaviLink* link = data_->FindLink(link_id);
    if (link == nullptr) continue;
    steps_.push_back({link_id, link->map, link->dest_map, link->cell_x, link->cell_y, link->kind,
                      link->dest_cell_x, link->dest_cell_y, /*scroll_item_id=*/0});
  }
  current_step_ = 0;
  estimated_cost_ = route->total_cost;
  status_ = NaviGuideStatus::kGuiding;
  AimLocally(here, walk);
  last_player_ = player;
  Trace(player);
  if (steps_.empty() && !hunting) {
    if (const auto left = field_.CostFrom(player.x, player.y); left && *left <= kNaviArrivalCost)
      status_ = NaviGuideStatus::kAlreadyHere;
  }
}

void NaviGuide::AimLocally(formats::NaviMapIndex here, const WalkMap* walk) {
  field_map_ = here;
  field_walk_ = walk;
  field_ = WalkField{};
  traced_from_.reset();
  path_cells_.clear();
  path_corners_.clear();
  local_target_.reset();

  aimed_quarry_.reset();

  if (current_step_ < steps_.size()) {
    // Un parchemin s'emploie sur place : il n'y a rien à marcher, rien à tracer.
    if (steps_[current_step_].link_kind == formats::navi_link_kind::kScroll) return;
    local_target_ = Cell(steps_[current_step_].exit_x, steps_[current_step_].exit_y);
  } else if (request_.monster_class != 0) {
    // LA CHASSE : le plus proche en vue, sinon les zones fixes, sinon rien —
    // un monstre qui couvre la carte se trouve en la parcourant.
    aimed_quarry_ = quarry_;
    const std::vector<CellPosition> wanted =
        quarry_.has_value() ? std::vector{*quarry_} : MonsterAreas(here);
    if (wanted.empty()) return;
    local_target_ = wanted.front();
    if (walk == nullptr) return;
    std::vector<CellPosition> sources;
    for (const CellPosition& cell : wanted)
      if (const auto source = Reachable(*walk, cell.x, cell.y)) sources.push_back(*source);
    if (!sources.empty()) field_ = WalkField::Flood(*walk, sources);
    return;
  } else if (request_.kind == NaviGoalKind::kNpc) {
    if (const formats::NaviNpc* npc = data_->FindNpc(request_.npc_id); npc != nullptr)
      local_target_ = Cell(npc->cell_x, npc->cell_y);
  } else if (request_.kind == NaviGoalKind::kCell) {
    local_target_ = Cell(request_.cell_x, request_.cell_y);
  }
  if (!local_target_ || walk == nullptr) return;
  if (const auto source = Reachable(*walk, local_target_->x, local_target_->y)) {
    const std::array<CellPosition, 1> sources{*source};
    field_ = WalkField::Flood(*walk, sources);
  }
}

// Franchir une liaison ne change pas toujours de carte : #ep172_room02_in mène
// d'une pièce de ba_in01 à une autre. Sans changement de nom, rien ne disait
// que l'étape était passée : la cible restait le portail de la pièce quittée,
// qu'aucune marche ne rejoint plus, et la trace se réduisait au segment de
// repli — une flèche sous les pieds du joueur, qui le suivait.
//
// Le franchissement se lit donc au SAUT : le joueur ne marche pas plus d'une
// case par image. Atterri sur l'arrivée de la liaison en cours, il l'a prise.
// Atterri ailleurs hors de portée de la trace (aile de mouche, téléportation),
// il n'est plus sur l'itinéraire : on repart d'ici, comme d'une autre carte.
bool NaviGuide::FollowJump(formats::NaviMapIndex here, const WalkMap* walk, CellPosition player) {
  if (!last_player_ || CellsApart(*last_player_, player.x, player.y) <= kNaviJumpCells)
    return false;
  if (current_step_ < steps_.size()) {
    const NaviGuideStep& step = steps_[current_step_];
    if (step.from_map == here && step.to_map == here &&
        CellsApart(player, step.arrival_x, step.arrival_y) <= kNaviTargetRing) {
      ++current_step_;
      AimLocally(here, walk);
      return false;
    }
  }
  if (walk == nullptr || field_.CostFrom(player.x, player.y)) return false;
  Plan(here, walk, player);
  return true;
}

void NaviGuide::Trace(CellPosition player) {
  if (traced_from_ && SameCell(*traced_from_, player)) return;
  traced_from_ = player;
  path_cells_ = field_.PathFrom(player.x, player.y);
  // Sans grille ni chemin connu, une DIRECTION vaut mieux que rien : le segment
  // droit jusqu'à la cible.
  if (path_cells_.empty() && local_target_) path_cells_ = {player, *local_target_};
  path_corners_ = CornersOf(path_cells_);
}

}  // namespace ro::sim
