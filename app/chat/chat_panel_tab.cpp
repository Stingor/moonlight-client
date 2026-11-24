#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ro/core/i18n.h"

#include "chat/chat_tab_view.h"

namespace moonclient {

const char* ChatPanelName(ChatTabContent panel) {
  switch (panel) {
    case ChatTabContent::kDamageMeter:
      return ro::core::Tr("DPS");
    case ChatTabContent::kClipboard:
      return ro::core::Tr("Presse-papiers");
    case ChatTabContent::kLog:
      break;
  }
  return "";
}

bool ChatTabsView::Drawn(const ChatTab& tab) const {
  return !(meter_hidden_ && tab.content == ChatTabContent::kDamageMeter);
}

std::optional<ChatTabContent> ChatTabsView::PanelAt(std::uint32_t group, int local) const {
  const auto found = shown_.find(group);
  if (found == shown_.end() || local < 0 ||
      static_cast<std::size_t>(local) >= found->second.ranks.size()) {
    return std::nullopt;
  }
  const ChatTabContent content =
      tabs_.tabs()[found->second.ranks[static_cast<std::size_t>(local)]].content;
  if (!IsChatPanel(content)) {
    return std::nullopt;
  }
  return content;
}

int ChatTabsView::LocalRankOf(std::uint32_t group, std::size_t rank) const {
  const std::span<const ChatTab> tabs = tabs_.tabs();
  int local = 0;
  for (std::size_t before = 0; before < rank && before < tabs.size(); ++before) {
    if (tabs[before].group == group && Drawn(tabs[before])) {
      ++local;
    }
  }
  return local;
}

std::optional<ChatTabsView::PanelPlace> ChatTabsView::PanelPlaceNow(ChatTabContent panel) const {
  const std::optional<std::size_t> rank = tabs_.PanelRank(panel);
  if (!rank.has_value() || !Drawn(tabs_.tabs()[*rank])) {
    return std::nullopt;
  }
  const std::uint32_t group = tabs_.tabs()[*rank].group;
  return PanelPlace{.group = group, .local = LocalRankOf(group, *rank)};
}

void ChatTabsView::KeepShownAfterPanelMove(ChatTabContent panel, std::optional<PanelPlace> before,
                                           ro::ui::ChatWindows& windows) const {
  const std::optional<PanelPlace> after = PanelPlaceNow(panel);
  // ⚠ DANS LA MÊME BANDE, C'EST UN DÉPLACEMENT : montré, il reste montré.
  if (before.has_value() && after.has_value() && before->group == after->group) {
    ro::ui::ChatWindowState& state = windows.For(before->group);
    const int ahead_of = after->local > before->local ? after->local + 1 : after->local;
    state.tab = ShownAfterMove(state.tab, before->local, ahead_of);
    return;
  }
  if (before.has_value()) {
    ro::ui::ChatWindowState& state = windows.For(before->group);
    state.tab = ShownAfterLeaving(state.tab, before->local);
  }
  if (after.has_value()) {
    ro::ui::ChatWindowState& state = windows.For(after->group);
    state.tab = ShownAfterArrival(state.tab, after->local);
  }
}

void ChatTabsView::HideMeter(bool hidden, ro::ui::ChatWindows& windows) {
  const bool first = !std::exchange(meter_hidden_told_, true);
  if (first || hidden == meter_hidden_) {
    meter_hidden_ = hidden;
    return;
  }
  const std::optional<PanelPlace> before = PanelPlaceNow(ChatTabContent::kDamageMeter);
  meter_hidden_ = hidden;
  KeepShownAfterPanelMove(ChatTabContent::kDamageMeter, before, windows);
}

void ChatTabsView::DockPanel(ChatTabContent panel, std::uint32_t group, int local,
                             ro::ui::ChatWindows& windows) {
  // ⚠ LE RANG SE TRADUIT DANS LA BANDE TELLE QUE LE JOUEUR LA VOYAIT : celui de
  // la languette qui occupait la place visée, ou juste après la dernière.
  std::size_t before = tabs_.count();
  if (const auto found = shown_.find(group); found != shown_.end()) {
    const std::vector<std::size_t>& ranks = found->second.ranks;
    if (local >= 0 && static_cast<std::size_t>(local) < ranks.size()) {
      before = ranks[static_cast<std::size_t>(local)];
    } else if (!ranks.empty()) {
      before = ranks.back() + 1;
    }
  }
  const std::optional<PanelPlace> was = PanelPlaceNow(panel);
  tabs_.DockPanel(panel, ChatPanelName(panel), group, before);
  KeepShownAfterPanelMove(panel, was, windows);
  SaveIfNeeded();
}

void ChatTabsView::UndockPanel(ChatTabContent panel, ro::ui::ChatWindows& windows) {
  const std::optional<PanelPlace> was = PanelPlaceNow(panel);
  tabs_.UndockPanel(panel);
  KeepShownAfterPanelMove(panel, was, windows);
  SaveIfNeeded();
}

void ChatTabsView::ShowPanel(ChatTabContent panel, ro::ui::ChatWindows& windows) const {
  if (const std::optional<PanelPlace> place = PanelPlaceNow(panel); place.has_value()) {
    windows.For(place->group).tab = place->local;
  }
}

void ChatTabsView::FollowPanelDock(ChatTabContent panel, bool& wanted,
                                   ro::ui::ChatWindows& windows) {
  const std::optional<PanelPlace> was = PanelPlaceNow(panel);
  bool& seen = panel_dock_seen_[panel];
  wanted = tabs_.FollowPanelDock(panel, wanted, seen, ChatPanelName(panel));
  seen = wanted;
  KeepShownAfterPanelMove(panel, was, windows);
  SaveIfNeeded();
}

}  // namespace moonclient
