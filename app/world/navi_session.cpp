#include "world/navi_session.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>

#include "ro/core/error.h"
#include "ro/core/log.h"
#include "ro/sim/navi_route.h"
#include "ro/vfs/navi_library.h"
#include "ro/vfs/vfs.h"

namespace moonclient {
namespace {

using ro::sim::NaviGoalKind;
using ro::sim::NaviGuideRequest;

// Adopter les tables ne doit rien attendre : on regarde si c'est prêt, c'est tout.
constexpr std::chrono::milliseconds kNoWait{0};

}  // namespace

NaviSession::~NaviSession() {
  // Le fil de lecture ne tient que sa propre archive : l'attendre ici suffit à
  // ne rien laisser tourner derrière la partie.
  if (pending_.valid()) pending_.wait();
}

void NaviSession::Open(const std::filesystem::path& client_root,
                       const ro::vfs::MountOptions& mount) {
  if (pending_.valid() || data_ != nullptr) return;
  client_root_ = client_root;
  LoadNaviPrefs(client_root_, prefs);
  pending_ = std::async(std::launch::async, [mount]() -> Loaded {
    Loaded loaded;
    auto vfs = ro::vfs::Vfs::Mount(mount);
    if (!vfs) {
      ro::core::LogWarning("navigation : archive illisible ({}) — pas de guidage cette partie",
                           ro::core::Describe(vfs.error()));
      return loaded;
    }
    ro::vfs::NaviLoadReport report;
    auto data = ro::vfs::LoadNaviData(*vfs, report);
    if (!data) {
      ro::core::LogWarning("navigation : table illisible ({}) — pas de guidage cette partie",
                           ro::core::Describe(data.error()));
    } else {
      ro::core::LogInfo(
          "navigation : {} cartes, {} PNJ, {} apparitions, {} liaisons — {} octets lus en {} ms, "
          "analysés en {} ms",
          data->maps.size(), data->npcs.size(), data->spawns.size(), data->links.size(),
          report.bytes, report.read_ms, report.parse_ms);
      if (!data->exact_steps)
        ro::core::LogWarning(
            "navigation : distances entre liaisons d'un ancien générateur (longueurs modulo 256, "
            "redressées) — à régénérer");
      loaded.data = std::make_shared<const ro::formats::NaviData>(std::move(*data));
    }
    if (auto towns = ro::vfs::TownInfo::Load(*vfs)) {
      loaded.towns = std::move(*towns);
    } else {
      ro::core::LogInfo("navigation : pas de table des commodités ({})",
                        ro::core::Describe(towns.error()));
    }
    return loaded;
  });
}

void NaviSession::UseArchive(ro::vfs::Vfs* vfs) {
  goal_terrain_.Attach(vfs);
  guide.SetGoalTerrain(vfs != nullptr ? &goal_terrain_ : nullptr);
}

void NaviSession::Poll(std::string_view here_map) {
  if (!pending_.valid() || pending_.wait_for(kNoWait) != std::future_status::ready) return;
  Loaded loaded = pending_.get();
  towns_ = std::move(loaded.towns);
  Adopt(std::move(loaded.data), here_map);
}

void NaviSession::Adopt(std::shared_ptr<const ro::formats::NaviData> data,
                        std::string_view here_map) {
  data_ = std::move(data);
  guide.SetData(data_);
  if (const std::optional<WaitingSearch> waiting = std::exchange(waiting_search_, std::nullopt);
      waiting.has_value() && data_ != nullptr) {
    Search(waiting->term, waiting->only_map, here_map);
  }
}

void NaviSession::Search(std::string_view term, std::string_view only_map,
                         std::string_view here_map) {
  if (data_ == nullptr) {
    waiting_search_ = WaitingSearch{.term = std::string(term), .only_map = std::string(only_map)};
    return;
  }
  navigation_view.Search(*data_, term,
                         only_map.empty() ? ro::formats::kNoNaviMap : data_->FindMap(only_map),
                         data_->FindMap(here_map));
}

void NaviSession::GuideToPlace(std::string_view map_name, int cell_x, int cell_y) {
  NaviGuideRequest request;
  request.map_name = std::string(map_name);
  // Une coordonnée nulle n'est pas une case : c'est un lien vers la carte.
  const bool precise = cell_x > 0 && cell_y > 0;
  request.kind = precise ? NaviGoalKind::kCell : NaviGoalKind::kMap;
  request.cell_x = cell_x;
  request.cell_y = cell_y;
  request.options = PlayerOptions();
  guide.Request(std::move(request));
}

void NaviSession::GuideToNpc(std::uint32_t npc_id) {
  NaviGuideRequest request;
  request.kind = NaviGoalKind::kNpc;
  request.npc_id = npc_id;
  request.options = PlayerOptions();
  guide.Request(std::move(request));
}

void NaviSession::GuideToMonster(std::string_view map_name, std::uint32_t sprite_class) {
  NaviGuideRequest request;
  request.map_name = std::string(map_name);
  request.monster_class = sprite_class;
  request.options = PlayerOptions();
  guide.Request(std::move(request));
}

ro::sim::NaviRouteOptions NaviSession::PlayerOptions() const {
  ro::sim::NaviRouteOptions options;
  options.allow_transport_services = prefs.route_permissions.transport_services;
  options.allow_airport = prefs.route_permissions.airport;
  options.allow_scrolls = prefs.route_permissions.scrolls;
  return options;
}

void NaviSession::GuideToLink(const ro::ui::RichPlace& place) {
  NaviGuideRequest request;
  request.map_name = place.map;
  request.options.allow_transport_services = place.allow_transport_services;
  request.options.allow_airport = place.allow_airport;
  request.options.allow_scrolls = place.allow_scrolls;
  const ro::formats::NaviMapIndex map =
      data_ != nullptr ? data_->FindMap(place.map) : ro::formats::kNoNaviMap;
  bool to_cell = place.target == ro::ui::RichPlaceTarget::kCell;
  if (place.target == ro::ui::RichPlaceTarget::kNpc) {
    if (const std::optional<std::uint32_t> npc_rank = NpcRankAt(map, place.x, place.y)) {
      request.kind = NaviGoalKind::kNpc;
      request.npc_id = data_->npcs[*npc_rank].npc_id;
    } else {
      ro::core::LogInfo("navigation : aucun PNJ en {} ({}, {}) — guidage vers la case", place.map,
                        place.x, place.y);
      to_cell = true;
    }
  }
  // Une coordonnée nulle n'est pas une case : la carte entière.
  if (to_cell && place.x > 0 && place.y > 0) {
    request.kind = NaviGoalKind::kCell;
    request.cell_x = place.x;
    request.cell_y = place.y;
  }
  // UN MONSTRE SE CHASSE s'il apparaît sur la carte — ou si les tables, encore
  // en lecture, ne peuvent pas dire le contraire.
  if (place.target == ro::ui::RichPlaceTarget::kMonster && place.monster_class != 0) {
    if (map != ro::formats::kNoNaviMap &&
        std::ranges::none_of(data_->SpawnsOn(map), [&](std::uint32_t rank) {
          return data_->spawns[rank].sprite_class == place.monster_class;
        })) {
      ro::core::LogInfo("navigation : la classe {} n'apparaît pas en {} — guidage vers la carte",
                        place.monster_class, place.map);
    } else {
      request.monster_class = place.monster_class;
    }
  }
  guide.Request(std::move(request));
}

std::optional<NaviSession::LinkSheet> NaviSession::SheetOfLink(
    const ro::ui::RichPlace& place) const {
  if (data_ == nullptr || place.search) return std::nullopt;
  const ro::formats::NaviMapIndex map = data_->FindMap(place.map);
  if (map == ro::formats::kNoNaviMap) return std::nullopt;
  if (place.target == ro::ui::RichPlaceTarget::kNpc) {
    if (const std::optional<std::uint32_t> rank = NpcRankAt(map, place.x, place.y)) {
      return LinkSheet{.term = data_->npcs[*rank].name,
                       .bound_map = place.map,
                       .filter = ro::ui::NavigationFilter::kNpcs,
                       .hit = {.kind = ro::sim::NaviHitKind::kNpc, .rank = *rank}};
    }
  }
  if (place.target == ro::ui::RichPlaceTarget::kMonster) {
    for (const std::uint32_t rank : data_->SpawnsOn(map)) {
      if (data_->spawns[rank].sprite_class != place.monster_class) continue;
      return LinkSheet{.term = data_->spawns[rank].name,
                       .bound_map = place.map,
                       .filter = ro::ui::NavigationFilter::kMonsters,
                       .hit = {.kind = ro::sim::NaviHitKind::kSpawn, .rank = rank}};
    }
  }
  // Une case, une carte, ou une cible que les tables ignorent : la carte.
  return LinkSheet{.term = place.map,
                   .filter = ro::ui::NavigationFilter::kMaps,
                   .hit = {.kind = ro::sim::NaviHitKind::kMap, .rank = map}};
}

std::optional<std::uint32_t> NaviSession::NpcRankAt(ro::formats::NaviMapIndex map, int cell_x,
                                                    int cell_y) const {
  if (data_ == nullptr || map == ro::formats::kNoNaviMap) return std::nullopt;
  for (const std::uint32_t rank : data_->NpcsOn(map)) {
    const ro::formats::NaviNpc& npc = data_->npcs[rank];
    if (npc.cell_x == cell_x && npc.cell_y == cell_y) return rank;
  }
  return std::nullopt;
}

void NaviSession::GuideFromServer(const ro::sim::NavigationRequest& asked) {
  NaviGuideRequest request;
  request.map_name = asked.map;
  // Les options viennent du SCRIPT : c'est lui qui sait si son lieu ne
  // s'atteint qu'en passant par un service.
  request.options.allow_transport_services = asked.services.transport;
  request.options.allow_airport = asked.services.airship;
  request.options.allow_scrolls = asked.services.scrolls;
  switch (asked.target) {
    case ro::sim::NavigationTarget::kCell:
    case ro::sim::NavigationTarget::kNpc:
      if (asked.cell_x > 0 && asked.cell_y > 0) {
        request.kind = NaviGoalKind::kCell;
        request.cell_x = asked.cell_x;
        request.cell_y = asked.cell_y;
      }
      break;
    case ro::sim::NavigationTarget::kMap:
      break;
    case ro::sim::NavigationTarget::kMonster:
      // Un monstre se chasse sur sa carte, ou à défaut la première où il
      // apparaît.
      request.monster_class = asked.monster_id;
      if (request.map_name.empty() && data_ != nullptr) {
        for (const ro::formats::NaviSpawn& spawn : data_->spawns) {
          if (spawn.sprite_class != asked.monster_id || spawn.map >= data_->maps.size()) continue;
          request.map_name = data_->maps[spawn.map].name;
          break;
        }
      }
      break;
  }
  guide.Request(std::move(request));
}

std::span<const NaviMemo> NaviSession::MemosOn(std::string_view map_name) const {
  const auto found = prefs.memos.find(map_name);
  if (found == prefs.memos.end()) return {};
  return found->second;
}

void NaviSession::AddMemo(std::string_view map_name, NaviMemo memo) {
  if (map_name.empty()) return;
  auto& memos = prefs.memos[std::string(map_name)];
  if (memos.size() >= static_cast<std::size_t>(ro::ui::kMinimapMemoCap)) return;
  memos.push_back(std::move(memo));
  SavePrefs();
}

void NaviSession::RemoveMemo(std::string_view map_name, std::size_t rank) {
  const auto found = prefs.memos.find(map_name);
  if (found == prefs.memos.end() || rank >= found->second.size()) return;
  found->second.erase(found->second.begin() + static_cast<std::ptrdiff_t>(rank));
  // Une carte vidée de ses marqueurs ne laisse pas d'entrée derrière elle.
  if (found->second.empty()) prefs.memos.erase(found);
  SavePrefs();
}

void NaviSession::SavePrefs() const { static_cast<void>(SaveNaviPrefs(client_root_, prefs)); }

}  // namespace moonclient
