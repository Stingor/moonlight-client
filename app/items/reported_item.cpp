#include "items/reported_item.h"

#include <cstddef>
#include <cstdint>

#include "ro/vfs/item_name.h"

namespace moonclient {

using ro::sim::InventoryItem;

std::string ReportedItemName(const InventoryItem& item, const CreatorNames& creators,
                             const ro::vfs::ItemTable& items, const ro::vfs::ItemWords& words) {
  ro::vfs::ItemNameFacts facts = ItemNameFactsOf(item);
  creators.Fill(facts);
  std::string name = ro::vfs::ItemNameText(
      ro::vfs::ComposeItemName(facts, items, words, ro::vfs::ItemNameSlots::kShown));
  if (item.damaged && !words.pickup.damaged_mark.empty()) {
    name += ' ';
    name += words.pickup.damaged_mark;
  }
  return name;
}

std::string ReportedItemTag(const InventoryItem& item, const ro::vfs::ItemTable& items,
                            const ro::vfs::ItemWords& words) {
  // 🔴 UN OBJET NON IDENTIFIÉ NE SE LIE PAS : la balise ne porte pas ce
  // drapeau, la conversation la compose identifiée, et le lien trahirait ce que
  // l'objet est. Son nom reste écrit, celui du sac.
  if (!item.identified) {
    return ReportedItemName(item, CreatorNames{}, items, words);
  }
  const ro::vfs::ItemEntry* entry = items.Find(item.item_id);
  std::string tag =
      ro::vfs::BuildItemLink(ItemLinkOf(item), entry != nullptr ? entry->card_slots : 0);
  if (item.damaged && !words.pickup.damaged_mark.empty()) {
    tag += ' ';
    tag += words.pickup.damaged_mark;
  }
  return tag;
}

ro::vfs::ItemLink ItemLinkOf(const InventoryItem& item) {
  static_assert(ro::sim::kItemOptionSlots == ro::vfs::kItemLinkOptionSlots,
                "le fil porte cinq options des deux côtés de la frontière");

  ro::vfs::ItemLink link;
  link.item_id = item.item_id;
  // ⚠ OÙ ELLE PEUT SE PORTER, jamais où elle est portée : c'est le masque de la
  // base que le serveur écrit dans SA balise, et lire `worn_at` ferait dire à un
  // objet rangé qu'il ne se porte nulle part.
  link.wearable_at = item.wearable_at;
  // 🔴 LE SIXIÈME CARACTÈRE EST CE PRÉDICAT-LÀ, et rien d'autre : la balise ne
  // transporte pas le type.
  link.equipable = ro::vfs::ItemTypeIsDecorated(item.type);
  link.refine_level = item.refine_level;
  link.view_id = item.view_id;
  link.grade = item.grade;
  link.cards = item.cards;
  link.damaged = item.damaged;
  for (std::size_t slot = 0; slot < ro::vfs::kItemLinkOptionSlots; ++slot) {
    if (!item.options[slot].filled()) {
      break;
    }
    link.options[slot] =
        ro::vfs::ItemLinkOption{.id = item.options[slot].id,
                                .param = item.options[slot].param,
                                .value = static_cast<std::uint16_t>(item.options[slot].value)};
    link.option_count = slot + 1;
  }
  return link;
}

}  // namespace moonclient
