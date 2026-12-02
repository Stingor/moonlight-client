#include "chat/staff_item_command.h"

#include <algorithm>
#include <utility>

namespace moonclient {

std::string StaffItemCommand(const ro::ui::StaffItemGrant& grant, int most_amount) {
  if (grant.item_id == 0 || grant.amount <= 0) {
    return {};
  }
  std::string line = "@item ";
  line += std::to_string(grant.item_id);
  line += ' ';
  line += std::to_string(std::min(grant.amount, most_amount));
  return line;
}

std::vector<std::string> StaffItemCommands(std::span<const ro::ui::StaffItemGrant> grants,
                                           ro::ui::SessionRights rights, int most_amount) {
  std::vector<std::string> lines;
  if (!rights.staff_tools) {
    return lines;
  }
  for (const ro::ui::StaffItemGrant& grant : grants) {
    std::string line = StaffItemCommand(grant, most_amount);
    if (!line.empty()) {
      lines.push_back(std::move(line));
    }
  }
  return lines;
}

std::string StaffItemResetCommand(ro::ui::SessionRights rights) {
  if (!rights.staff_tools) {
    return {};
  }
  return "@itemreset";
}

std::string StaffStoreAllCommand(ro::ui::SessionRights rights) {
  if (!rights.staff_tools) {
    return {};
  }
  return "@storeall";
}

std::string StaffMonsterCommand(std::string_view monster, int amount,
                                ro::ui::SessionRights rights) {
  if (!rights.staff_tools || monster.empty() || amount <= 0) {
    return {};
  }
  std::string line = "@monster ";
  line += monster;
  line += ' ';
  line += std::to_string(amount);
  return line;
}

}  // namespace moonclient
