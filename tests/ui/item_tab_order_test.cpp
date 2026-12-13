// L'ORDRE DES ONGLETS DES FENÊTRES D'OBJETS : il trie la liste de la fenêtre
// sans rien y ajouter ni en retirer, se déplace d'un rang à l'autre, et passe par
// le fichier en noms lisibles qui survivent à une faute de frappe.

#include "ro/ui/item_tab_order.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/cart_window.h"
#include "ro/ui/storage_window.h"

using ro::ui::ArrangeItemTabs;
using ro::ui::ItemTab;
using ro::ui::ItemTabHost;
using ro::ui::ItemTabOrder;
using ro::ui::ItemTabOrderText;
using ro::ui::MoveItemTab;
using ro::ui::OrderableItemTabs;
using ro::ui::ParseItemTabOrder;

namespace {

[[nodiscard]] ItemTabOrder OrderOf(std::initializer_list<ItemTab> tabs) {
  ItemTabOrder order;
  for (const ItemTab tab : tabs) {
    order.tabs[order.count] = tab;
    ++order.count;
  }
  return order;
}

[[nodiscard]] std::vector<ItemTab> ListOf(const ItemTabOrder& order) {
  return {order.view().begin(), order.view().end()};
}

}  // namespace

TEST_CASE("Ordre des onglets : vide, c'est l'ordre du client", "[ui][onglets]") {
  const auto shown = ro::ui::CartTabs();
  const ItemTabOrder arranged = ArrangeItemTabs(shown, ItemTabOrder{});
  CHECK(std::ranges::equal(arranged.view(), shown));
}

TEST_CASE("Ordre des onglets : il trie, et ce qu'il ne nomme pas suit", "[ui][onglets]") {
  const auto shown = ro::ui::CartTabs();
  const ItemTabOrder arranged = ArrangeItemTabs(shown, OrderOf({ItemTab::kCard, ItemTab::kAll}));
  CHECK(ListOf(arranged) == std::vector{ItemTab::kCard, ItemTab::kAll, ItemTab::kConsumable,
                                        ItemTab::kEquipment, ItemTab::kAmmo, ItemTab::kEtc});
}

TEST_CASE("Ordre des onglets : il ne fait paraître aucun onglet", "[ui][onglets]") {
  // 🔴 LA CHARRETTE N'A NI FAVORIS NI QUÊTE : un ordre qui les nomme — celui du
  // sac recopié à la main — ne doit pas les lui donner.
  const ItemTabOrder arranged = ArrangeItemTabs(
      ro::ui::CartTabs(), OrderOf({ItemTab::kQuest, ItemTab::kFavorite, ItemTab::kEtc}));
  CHECK(arranged.count == ro::ui::CartTabs().size());
  CHECK(arranged.tabs[0] == ItemTab::kEtc);
  CHECK(std::ranges::find(arranged.view(), ItemTab::kFavorite) == arranged.view().end());
  CHECK(std::ranges::find(arranged.view(), ItemTab::kQuest) == arranged.view().end());
}

TEST_CASE("Ordre des onglets : la quête garde sa place quand elle paraît", "[ui][onglets]") {
  // ⚠ RANGÉE EN TÊTE PENDANT QU'ELLE ÉTAIT ABSENTE, elle y paraît le jour où le
  // serveur en a une — et son absence ne décale pas les autres.
  const ItemTabOrder order = OrderOf({ItemTab::kQuest, ItemTab::kFavorite});
  const ItemTabOrder without = ArrangeItemTabs(ro::ui::StorageTabs(false), order);
  const ItemTabOrder with = ArrangeItemTabs(ro::ui::StorageTabs(true), order);
  CHECK(without.tabs[0] == ItemTab::kFavorite);
  CHECK(with.tabs[0] == ItemTab::kQuest);
  CHECK(with.tabs[1] == ItemTab::kFavorite);
  CHECK(with.count == without.count + 1);
}

TEST_CASE("Ordre des onglets : chaque fenêtre range aussi sa quête", "[ui][onglets]") {
  for (const ItemTabHost host : {ItemTabHost::kInventory, ItemTabHost::kStorage}) {
    const auto offered = OrderableItemTabs(host);
    CHECK(std::ranges::count(offered, ItemTab::kQuest) == 1);
  }
  CHECK(std::ranges::equal(OrderableItemTabs(ItemTabHost::kCart), ro::ui::CartTabs()));
}

TEST_CASE("Ordre des onglets : un déplacement fait glisser ceux d'entre", "[ui][onglets]") {
  ItemTabOrder order =
      OrderOf({ItemTab::kAll, ItemTab::kConsumable, ItemTab::kEquipment, ItemTab::kAmmo});
  MoveItemTab(order, 0, 2);
  CHECK(ListOf(order) ==
        std::vector{ItemTab::kConsumable, ItemTab::kEquipment, ItemTab::kAll, ItemTab::kAmmo});
  MoveItemTab(order, 3, 0);
  CHECK(ListOf(order) ==
        std::vector{ItemTab::kAmmo, ItemTab::kConsumable, ItemTab::kEquipment, ItemTab::kAll});
  // Hors de la liste : rien.
  const std::vector before = ListOf(order);
  MoveItemTab(order, 0, order.count);
  MoveItemTab(order, order.count, 0);
  CHECK(ListOf(order) == before);
}

TEST_CASE("Ordre des onglets : il passe par le fichier en noms", "[ui][onglets]") {
  const ItemTabOrder order = OrderOf({ItemTab::kPetEgg, ItemTab::kAll, ItemTab::kQuest});
  CHECK(ItemTabOrderText(order) == "pet_egg,all,quest");
  CHECK(ListOf(ParseItemTabOrder(ItemTabOrderText(order))) == ListOf(order));
  CHECK(ItemTabOrderText(ItemTabOrder{}).empty());
}

TEST_CASE("Ordre des onglets : chaque nom a son onglet, et un seul", "[ui][onglets]") {
  // 🔴 UN NOM OUBLIÉ DANS L'AIGUILLAGE ne se relirait jamais : l'onglet
  // reviendrait en queue à chaque démarrage, sans que rien ne le dise.
  ItemTabOrder every;
  for (std::size_t rank = 0; rank < ro::ui::kItemTabCount; ++rank) {
    every.tabs[rank] = static_cast<ItemTab>(rank);
  }
  every.count = ro::ui::kItemTabCount;
  CHECK(ListOf(ParseItemTabOrder(ItemTabOrderText(every))) == ListOf(every));
}

TEST_CASE("Ordre des onglets : une faute de frappe ne perd pas le reste", "[ui][onglets]") {
  CHECK(ListOf(ParseItemTabOrder(" card , armour,all,card,, quest ")) ==
        std::vector{ItemTab::kCard, ItemTab::kAll, ItemTab::kQuest});
  CHECK(ParseItemTabOrder("").count == 0);
  CHECK(ParseItemTabOrder(",,,").count == 0);
}
