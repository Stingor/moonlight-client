#include "options/item_tab_order_options.h"

#include "ro/core/i18n.h"

#include "options/storage_shelf_options.h"

namespace moonclient {

static_assert(kStorageShelfRowBase + static_cast<int>(StorageShelfRow::kCount) <=
                  kItemTabOrderRowBase,
              "la plage de l'ordre des onglets chevauche celle des onglets de storage");

namespace {

using ro::core::Tr;
using ro::ui::ItemTabHost;
using ro::ui::OptionKind;
using ro::ui::OptionRowView;

// Les clés du fichier. GRAVÉES : en changer une rend à tous les joueurs l'ordre
// du client, sans que rien ne le dise.
[[nodiscard]] const char* KeyOf(ItemTabHost host) {
  switch (host) {
    case ItemTabHost::kInventory:
      return "bag_tab_order";
    case ItemTabHost::kCart:
      return "cart_tab_order";
    case ItemTabHost::kStorage:
      return "storage_tab_order";
  }
  return "";
}

[[nodiscard]] std::size_t RankOf(ItemTabHost host) { return static_cast<std::size_t>(host); }

}  // namespace

void ItemTabOrderOptions::Declare(SettingsFile& into, ItemTabHost host) {
  into.Declare(KeyOf(host), &saved_[RankOf(host)]);
}

ro::ui::ItemTabOrder ItemTabOrderOptions::order(ItemTabHost host) const {
  return ro::ui::ParseItemTabOrder(saved_[RankOf(host)]);
}

void ItemTabOrderOptions::ComposeInto(std::vector<OptionRowView>& rows, ItemTabHost host,
                                      bool shown) {
  // ⚠ LE LIBELLÉ NE SE DESSINE PAS — le panneau prend toute la rangée —, mais
  // c'est lui que le filtre de la navigation lit.
  rows.push_back(OptionRowView{.id = ItemTabOrderRowId(host, ItemTabOrderRow::kList),
                               .label = Tr("Ordre des onglets"),
                               .kind = OptionKind::kPanel,
                               .heading = Tr("Ordre des onglets"),
                               .disabled = !shown});
  rows.back().panel = [this, host](const ro::ui::SkinArt& art) {
    ro::ui::ItemTabOrder edited = order(host);
    if (!ro::ui::DrawItemTabOrder(ro::ui::OrderableItemTabs(host), edited, art)) {
      return false;
    }
    saved_[RankOf(host)] = ro::ui::ItemTabOrderText(edited);
    return true;
  };
  rows.push_back(OptionRowView{
      .id = ItemTabOrderRowId(host, ItemTabOrderRow::kReset),
      .label = Tr("Ordre du client"),
      .help = Tr("Rend aux onglets l'ordre d'origine de la fenêtre.\n\nPour en déplacer un, "
                 "tire sa ligne sur une autre, ou clique ses flèches. L'onglet de quête "
                 "garde la place qu'on lui donne, même quand le serveur ne le montre pas."),
      .kind = OptionKind::kAction,
      .small_button = true,
      .disabled = !shown || saved_[RankOf(host)].empty()});
}

bool ItemTabOrderOptions::Change(const ro::ui::OptionsWindowAction& asked) {
  constexpr int kRowsPerHost = static_cast<int>(ItemTabOrderRow::kCount);
  const int offset = asked.changed - kItemTabOrderRowBase;
  if (offset < 0 || offset >= static_cast<int>(kItemTabHostCount) * kRowsPerHost) {
    return false;
  }
  // ⚠ LA LISTE A DÉJÀ ÉCRIT SON ORDRE en se dessinant : il ne reste ici que le
  // bouton de retour.
  if (static_cast<ItemTabOrderRow>(offset % kRowsPerHost) == ItemTabOrderRow::kReset) {
    saved_[static_cast<std::size_t>(offset / kRowsPerHost)].clear();
  }
  return true;
}

}  // namespace moonclient
