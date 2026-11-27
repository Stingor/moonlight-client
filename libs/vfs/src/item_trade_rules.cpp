// Les interdictions de l'item_db. Voir l'en-tête.

#include "ro/vfs/item_trade_rules.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <expected>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

#include "ro/core/ascii.h"
#include "ro/formats/rathena_db_text.h"
#include "ro/vfs/server_db.h"

namespace ro::vfs {
namespace {

constexpr std::string_view kItemDbType = "ITEM_DB";
constexpr std::string_view kTrueText = "true";

[[nodiscard]] std::uint32_t NumberIn(std::string_view text, std::uint32_t fallback) {
  std::uint32_t value = 0;
  const auto [end, failure] = std::from_chars(text.data(), text.data() + text.size(), value);
  return failure == std::errc() && end == text.data() + text.size() ? value : fallback;
}

// Les règles d'une entrée ; `item_id` nul quand elle n'en porte aucune.
[[nodiscard]] ItemTradeRules RulesOf(const formats::RathenaEntry& entry) {
  ItemTradeRules rules;
  std::uint32_t item_id = 0;
  bool restricted = false;
  for (const formats::RathenaField& field : entry) {
    if (field.key == "Id" && field.shape == formats::RathenaShape::kText) {
      item_id = NumberIn(field.text, 0);
    } else if (field.key == "Trade" && field.shape == formats::RathenaShape::kMap) {
      for (const formats::RathenaPair& pair : field.map) {
        if (pair.key == "Override") {
          rules.override_group_level = static_cast<std::uint16_t>(
              std::min<std::uint32_t>(NumberIn(pair.value, kTradeOverrideDefault),
                                      std::numeric_limits<std::uint16_t>::max()));
          continue;
        }
        const bool raised = core::AsciiEqualsFolded(pair.value, kTrueText);
        bool* const flag = pair.key == "NoDrop"           ? &rules.no_drop
                           : pair.key == "NoTrade"        ? &rules.no_trade
                           : pair.key == "TradePartner"   ? &rules.trade_partner
                           : pair.key == "NoSell"         ? &rules.no_sell
                           : pair.key == "NoCart"         ? &rules.no_cart
                           : pair.key == "NoStorage"      ? &rules.no_storage
                           : pair.key == "NoGuildStorage" ? &rules.no_guild_storage
                           : pair.key == "NoMail"         ? &rules.no_mail
                           : pair.key == "NoAuction"      ? &rules.no_auction
                                                          : nullptr;
        if (flag != nullptr) {
          *flag = raised;
          restricted = restricted || raised;
        }
      }
    }
  }
  rules.item_id = restricted ? item_id : 0;
  return rules;
}

}  // namespace

ItemTradeTable::ItemTradeTable(std::vector<ItemTradeRules> rules) : rules_(std::move(rules)) {
  std::ranges::sort(rules_, {}, &ItemTradeRules::item_id);
}

const ItemTradeRules* ItemTradeTable::Find(std::uint32_t item_id) const {
  const auto found = std::ranges::lower_bound(rules_, item_id, {}, &ItemTradeRules::item_id);
  return found != rules_.end() && found->item_id == item_id ? &*found : nullptr;
}

core::Result<ItemTradeTable> ParseItemTradeRules(std::string_view item_db_text) {
  if (item_db_text.empty()) {
    return ItemTradeTable{};
  }
  std::vector<ItemTradeRules> rules;
  if (auto read = formats::ReadRathenaDb(item_db_text, kItemDbType, kServerItemDbPath,
                                         [&](const formats::RathenaEntry& entry) {
                                           ItemTradeRules found = RulesOf(entry);
                                           if (found.item_id != 0) {
                                             rules.push_back(found);
                                           }
                                         });
      !read) {
    return std::unexpected(read.error());
  }
  return ItemTradeTable(std::move(rules));
}

core::Result<ItemTradeTable> ReadItemTradeRules(Vfs& vfs) {
  auto bytes = vfs.Read(kServerItemDbPath);
  if (!bytes) {
    if (bytes.error().code == core::ErrorCode::kNotFound) {
      return ItemTradeTable{};
    }
    return std::unexpected(core::Error{
        bytes.error().code, std::string(kServerItemDbPath) + " : " + bytes.error().detail});
  }
  return ParseItemTradeRules(
      std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
}

}  // namespace ro::vfs
