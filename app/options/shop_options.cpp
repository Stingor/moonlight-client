#include "options/shop_options.h"

#include "ro/core/i18n.h"

namespace moonclient {
namespace {

using ro::core::Tr;

// Les clés du fichier. GRAVÉES : les changer rend à tous les joueurs le réglage
// d'origine, sans que rien ne le dise.
constexpr const char* kOneClickKey = "shops_open_of_a_click";
constexpr const char* kSignboardsShownKey = "shops_signboards_shown";
constexpr const char* kConfirmSellAllKey = "npc_shop_confirm_sell_all";
constexpr const char* kHideStorageFavoritesKey = "npc_shop_hide_storage_favorites";
constexpr const char* kHideSoldInCartKey = "npc_shop_hide_sold_in_cart";
constexpr const char* kHideQuestItemsKey = "npc_shop_hide_quest_items";

[[nodiscard]] int IdOf(ShopRow row) { return kShopRowBase + static_cast<int>(row); }

}  // namespace

void ShopOptions::Declare(SettingsFile& into) {
  into.Declare(kOneClickKey, &one_click_);
  into.Declare(kConfirmSellAllKey, &confirm_sell_all_);
  into.Declare(kHideStorageFavoritesKey, &hide_storage_favorites_);
  into.Declare(kHideSoldInCartKey, &hide_sold_in_cart_);
  into.Declare(kHideQuestItemsKey, &hide_quest_items_);
}

void ShopOptions::DeclareSignboards(SettingsFile& into) {
  into.Declare(kSignboardsShownKey, &signboards_shown_);
}

void ShopOptions::ComposeInto(std::vector<ro::ui::OptionRowView>& rows) const {
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kOneClick),
      .label = Tr("Ouvrir une échoppe d'un simple clic"),
      .help = Tr("Un clic gauche sur l'enseigne ouvre l'échoppe, un clic droit sur une enseigne "
                 "referme celle qu'on visitait. Sinon il faut un double-clic pour l'ouvrir."),
      .command = "/shopping",
      .kind = ro::ui::OptionKind::kToggle,
      .on = one_click_});
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kConfirmSellAll),
      .label = Tr("Confirmer « Tout ajouter au panier » chez un PNJ"),
      .help = Tr("Avant de vendre tout l'inventory à un PNJ, une boîte rappelle le nombre de "
                 "lignes et le total. Éteint, la vente part d'un clic ; un item raffiné ou serti "
                 "se confirme encore."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = confirm_sell_all_});
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kHideStorageFavorites),
      .label = Tr("Masquer les favoris du storage à la vente chez un PNJ"),
      .help = Tr("Les items étoilés dans le storage disparaissent de la liste de vente d'un PNJ, "
                 "et « Tout ajouter au panier » ne les prend plus. La case de la boutique "
                 "bascule le même réglage."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = hide_storage_favorites_});
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kHideQuestItems),
      .label = Tr("Masquer les items de quête à la vente chez un PNJ"),
      .help = Tr("Les items de quête disparaissent de la liste de vente d'un PNJ, et « Tout "
                 "ajouter au panier » ne les prend plus. La case de la boutique bascule le même "
                 "réglage."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = hide_quest_items_});
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kHideSoldInCart),
      .label = Tr("Retirer de la liste de vente ce qui est déjà au panier"),
      .help = Tr("Éteint, une pile entièrement au panier de vente reste à sa place et pâlit. "
                 "Allumé, elle quitte la liste, et les lignes suivantes remontent."),
      .kind = ro::ui::OptionKind::kToggle,
      .on = hide_sold_in_cart_});
}

void ShopOptions::ComposeSignboardsRow(std::vector<ro::ui::OptionRowView>& rows) const {
  rows.push_back(ro::ui::OptionRowView{
      .id = IdOf(ShopRow::kSignboardsShown),
      .label = Tr("Afficher les enseignes des échoppes"),
      .help = Tr("Éteint, les enseignes des vendeurs et des acheteurs disparaissent ; celles des "
                 "salons de discussion restent."),
      .command = "/showshop",
      .kind = ro::ui::OptionKind::kToggle,
      .on = signboards_shown_});
}

bool ShopOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  if (asked.changed < kShopRowBase ||
      asked.changed >= kShopRowBase + static_cast<int>(ShopRow::kCount)) {
    return false;
  }
  switch (static_cast<ShopRow>(asked.changed - kShopRowBase)) {
    case ShopRow::kOneClick:
      one_click_ = asked.on;
      break;
    case ShopRow::kSignboardsShown:
      signboards_shown_ = asked.on;
      break;
    case ShopRow::kConfirmSellAll:
      confirm_sell_all_ = asked.on;
      break;
    case ShopRow::kHideStorageFavorites:
      hide_storage_favorites_ = asked.on;
      break;
    case ShopRow::kHideSoldInCart:
      hide_sold_in_cart_ = asked.on;
      break;
    case ShopRow::kHideQuestItems:
      hide_quest_items_ = asked.on;
      break;
    case ShopRow::kCount:
      break;
  }
  return true;
}

bool ShopOptions::Toggle(ShopRow row) {
  switch (row) {
    case ShopRow::kOneClick:
      one_click_ = !one_click_;
      return one_click_;
    case ShopRow::kSignboardsShown:
      signboards_shown_ = !signboards_shown_;
      return signboards_shown_;
    case ShopRow::kConfirmSellAll:
      confirm_sell_all_ = !confirm_sell_all_;
      return confirm_sell_all_;
    case ShopRow::kHideStorageFavorites:
      hide_storage_favorites_ = !hide_storage_favorites_;
      return hide_storage_favorites_;
    case ShopRow::kHideSoldInCart:
      hide_sold_in_cart_ = !hide_sold_in_cart_;
      return hide_sold_in_cart_;
    case ShopRow::kHideQuestItems:
      hide_quest_items_ = !hide_quest_items_;
      return hide_quest_items_;
    case ShopRow::kCount:
      break;
  }
  return false;
}

}  // namespace moonclient
