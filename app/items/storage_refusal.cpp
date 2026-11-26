// Le refus d'un dépôt au storage, dit au joueur. Voir l'en-tête.

#include "items/storage_refusal.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ro/core/i18n.h"
#include "ro/core/log.h"
#include "ro/sim/world.h"

#include "game/braces_filled.h"

namespace moonclient {
namespace {

// La couleur des refus dans la conversation.
constexpr std::uint32_t kRefusalColor = 0xFF0000;

}  // namespace

std::optional<std::string> StorageRefusalOf(const ro::vfs::ItemTradeRules* rules,
                                            std::uint8_t group_level, std::string_view item_name) {
  if (rules == nullptr || !rules->no_storage || !rules->no_guild_storage ||
      !rules->Binds(group_level)) {
    return std::nullopt;
  }
  const std::string_view name = item_name.empty() ? ro::core::Tr("Cet item") : item_name;
  if (!rules->BoundToBag()) {
    return BracesFilled(ro::core::Tr("{} ne peut pas être déposé au storage."), {name});
  }
  return BracesFilled(
      rules->no_sell
          ? ro::core::Tr("{} est un item de quête : il ne peut pas être déposé au storage. Il ne "
                         "quitte votre inventory qu'en servant à sa quête. Le storage, l'échange, "
                         "le cart, le courrier et le sol lui sont fermés pour une raison "
                         "technique : garantir le bon déroulement de la quête.")
          : ro::core::Tr("{} est un item de quête : il ne peut pas être déposé au storage. Il ne "
                         "quitte votre inventory qu'en servant à sa quête, ou vendu à un PNJ. Le "
                         "storage, l'échange, le cart, le courrier et le sol lui sont fermés pour "
                         "une raison technique : garantir le bon déroulement de la quête."),
      {name});
}

const ro::vfs::ItemTradeTable& StorageRefusals::Table() {
  if (!table_.has_value()) {
    table_.emplace();
    if (vfs_ != nullptr) {
      if (auto read = ro::vfs::ReadItemTradeRules(*vfs_)) {
        table_ = std::move(*read);
      } else {
        ro::core::LogWarning("interdictions d'objets illisibles — {}",
                             ro::core::Describe(read.error()));
      }
    }
  }
  return *table_;
}

bool StorageRefusals::Refuses(const ro::sim::InventoryItem& item, ro::sim::World& world) {
  const ro::vfs::ItemEntry* const entry = items_ != nullptr ? items_->Find(item.item_id) : nullptr;
  std::optional<std::string> refusal =
      StorageRefusalOf(Table().Find(item.item_id), world.group_level(),
                       entry != nullptr ? std::string_view(entry->name) : std::string_view());
  if (!refusal.has_value()) {
    return false;
  }
  world.RecordChat(ro::sim::ChatKind::kServer, 0, std::move(*refusal), now_ms_, kRefusalColor);
  return true;
}

}  // namespace moonclient
