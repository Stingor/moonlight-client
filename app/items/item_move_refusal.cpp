// Le refus d'un geste sur un objet interdit, dit au joueur. Voir l'en-tête.

#include "items/item_move_refusal.h"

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

[[nodiscard]] bool Forbids(const ro::vfs::ItemTradeRules& rules, ItemMove move) {
  switch (move) {
    case ItemMove::kStorage:
      return rules.no_storage && rules.no_guild_storage;
    case ItemMove::kCart:
      return rules.no_cart;
    case ItemMove::kDrop:
      return rules.no_drop;
    case ItemMove::kTrade:
      return rules.no_trade && !rules.trade_partner;
    case ItemMove::kMail:
      return rules.no_mail;
  }
  return false;
}

[[nodiscard]] const char* RefusalPattern(ItemMove move) {
  switch (move) {
    case ItemMove::kStorage:
      return ro::core::Tr("{} ne peut pas être déposé au storage.");
    case ItemMove::kCart:
      return ro::core::Tr("{} ne peut pas être mis dans le cart.");
    case ItemMove::kDrop:
      return ro::core::Tr("{} ne peut pas être jeté.");
    case ItemMove::kTrade:
      return ro::core::Tr("{} ne peut pas être échangé.");
    case ItemMove::kMail:
      return ro::core::Tr("{} ne peut pas être envoyé par courrier.");
  }
  return "";
}

// Une ligne du détail : le geste, et ce que le serveur en dit.
void AppendGesture(std::string& details, const char* gesture, bool forbidden) {
  if (!details.empty()) {
    details += '\n';
  }
  details += BracesFilled(ro::core::Tr("{} : {}"),
                          {gesture, forbidden ? ro::core::Tr("interdit") : ro::core::Tr("permis")});
}

[[nodiscard]] bool AnyRestriction(const ro::vfs::ItemTradeRules& rules) {
  return rules.no_drop || rules.no_trade || rules.no_sell || rules.no_cart || rules.no_storage ||
         rules.no_guild_storage || rules.no_mail || rules.no_auction;
}

}  // namespace

std::optional<ItemTradeNotice> ItemTradeNoticeOf(const ro::vfs::ItemTradeRules* rules,
                                                 std::uint8_t group_level) {
  if (rules == nullptr || !AnyRestriction(*rules)) {
    return std::nullopt;
  }
  ItemTradeNotice notice;
  if (rules->no_trade) {
    notice.label = rules->trade_partner ? ro::core::Tr("Échangeable avec le conjoint seulement")
                                        : ro::core::Tr("Non échangeable");
  } else {
    notice.label = ro::core::Tr("Usage restreint");
  }
  AppendGesture(
      notice.details,
      rules->trade_partner ? ro::core::Tr("Échanger (hors conjoint)") : ro::core::Tr("Échanger"),
      rules->no_trade);
  AppendGesture(notice.details, ro::core::Tr("Jeter au sol"), rules->no_drop);
  AppendGesture(notice.details, ro::core::Tr("Vendre à un PNJ"), rules->no_sell);
  AppendGesture(notice.details, ro::core::Tr("Mettre dans le cart"), rules->no_cart);
  AppendGesture(notice.details, ro::core::Tr("Déposer au storage"), rules->no_storage);
  AppendGesture(notice.details, ro::core::Tr("Déposer au storage de guilde"),
                rules->no_guild_storage);
  AppendGesture(notice.details, ro::core::Tr("Envoyer par courrier"), rules->no_mail);
  AppendGesture(notice.details, ro::core::Tr("Mettre aux enchères"), rules->no_auction);
  if (rules->BoundToBag()) {
    notice.details += "\n\n";
    notice.details += ro::core::Tr(
        "C'est un item de quête : il ne quitte ton inventory qu'en servant à sa quête.");
  }
  if (!rules->Binds(group_level)) {
    notice.details += "\n\n";
    notice.details += ro::core::Tr("Ton compte passe outre ces interdictions.");
  }
  return notice;
}

std::optional<std::string> ItemMoveRefusalOf(const ro::vfs::ItemTradeRules* rules, ItemMove move,
                                             std::uint8_t group_level, std::string_view item_name) {
  if (rules == nullptr || !Forbids(*rules, move) || !rules->Binds(group_level)) {
    return std::nullopt;
  }
  const std::string_view name = item_name.empty() ? ro::core::Tr("Cet item") : item_name;
  std::string said = BracesFilled(RefusalPattern(move), {name});
  if (!rules->BoundToBag()) {
    return said;
  }
  said += ' ';
  said += rules->no_sell
              ? ro::core::Tr(
                    "C'est un item de quête : il ne quitte votre inventory qu'en servant "
                    "à sa quête. Le storage, l'échange, le cart, le courrier et le sol "
                    "lui sont fermés pour une raison technique : garantir le bon "
                    "déroulement de la quête.")
              : ro::core::Tr(
                    "C'est un item de quête : il ne quitte votre inventory qu'en servant "
                    "à sa quête, ou vendu à un PNJ. Le storage, l'échange, le cart, le "
                    "courrier et le sol lui sont fermés pour une raison technique : "
                    "garantir le bon déroulement de la quête.");
  return said;
}

const ro::vfs::ItemTradeTable& ItemMoveRefusals::Table() {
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

const ro::vfs::ItemTradeRules* ItemMoveRefusals::RulesOf(std::uint32_t item_id) {
  if (vfs_ == nullptr || item_id == 0) {
    return nullptr;
  }
  return Table().Find(item_id);
}

bool ItemMoveRefusals::Refuses(const ro::sim::InventoryItem& item, ItemMove move,
                               ro::sim::World& world) {
  const ro::vfs::ItemEntry* const entry = items_ != nullptr ? items_->Find(item.item_id) : nullptr;
  std::optional<std::string> refusal =
      ItemMoveRefusalOf(Table().Find(item.item_id), move, world.group_level(),
                        entry != nullptr ? std::string_view(entry->name) : std::string_view());
  if (!refusal.has_value()) {
    return false;
  }
  world.RecordChat(ro::sim::ChatKind::kServer, 0, std::move(*refusal), now_ms_, kRefusalColor);
  return true;
}

}  // namespace moonclient
